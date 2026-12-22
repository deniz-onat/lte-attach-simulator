#include "UE.hpp"
#include <utility>
#include <iostream>
#include <exception>

USIM::USIM(std::string k, std::string imsi) : k(std::move(k)), imsi(std::move(imsi)) {}

AuthResult USIM::authenticate(const std::string &rand, const std::string &autn)
{
    return {AuthStatus::MAC_FAILURE, ""};
}

UE::UE(USIM usim, std::queue<Msg> &uplink, std::queue<Msg> &downlink) : usim(std::move(usim)), uplink(uplink), downlink(downlink) {}

void UE::power_on()
{

    // build msg1
    if (ra_state != RaState::NOT_STARTED)
        return;

    preamble = 42;

    Msg msg1 = {Layer::MAC, MsgType::MSG_1, {{"preamble", std::format("{}", preamble)}}, std::nullopt};

    std::cout << "UE -> eNB:\n"
              << to_string(msg1) << "\n";
    uplink.push(std::move(msg1));
    ra_attempts++;
    ra_state = RaState::WAIT_MSG2;
}

void UE::ra_atempt_failed()
{
    temp_c_rnti.reset();

    if (ra_attempts >= RA_ATTEMPT_LIMIT)
    {
        std::cout << "UE: random access failed after " << ra_attempts << " attempts, giving up\n";
        ra_state = RaState::FAILED;
        return;
    }

    ra_state = RaState::NOT_STARTED;
    power_on();
}

void UE::step()
{
    // guard
    if (downlink.empty())
        return;

    // get next msg
    Msg msg = std::move(downlink.front());
    downlink.pop();

    // switch for msg type
    switch (msg.type)
    {
    case MsgType::MSG_2:
    {
        if (ra_state != RaState::WAIT_MSG2)
        {
            std::cout << "UE: unexpected " << to_string(msg.type) << " while " << to_string(ra_state) << ", dropped\n";
            return;
        }

        auto preamble_it = msg.fields.find("preamble");
        if (preamble_it == msg.fields.end())
        {
            std::cout << "UE: missing preamble in " << to_string(msg.type) << " while " << to_string(ra_state) << ", dropping\n";
            ra_atempt_failed();
            break;
        }
        auto c_rnti_it = msg.fields.find("temp_c_rnti");
        if (c_rnti_it == msg.fields.end())
        {
            std::cout << "UE: missing temp_c_rnti in " << to_string(msg.type) << " while " << to_string(ra_state) << ", dropping\n";
            ra_atempt_failed();
            break;
        }

        int recieved_preamble = 0;
        unsigned long rnti = 0;
        try
        {
            recieved_preamble = std::stoul(preamble_it->second);
            rnti = std::stoul(c_rnti_it->second, nullptr, 16);
        }
        catch (const std::exception &e) // std::invalid_argument or std::out_of_range
        {
            std::cout << "UE: unparseable " << to_string(msg.type) << " (preamble \"" << preamble_it->second << "\", temp_c_rnti \"" << c_rnti_it->second << "\": " << e.what() << ") while " << to_string(ra_state) << ", dropping\n";
            ra_atempt_failed();
            break;
        }

        if (recieved_preamble != preamble)
        {
            std::cout << "UE: " << to_string(msg.type) << " answers preamble " << recieved_preamble << ", mine is " << preamble << " (meant for another UE) while " << to_string(ra_state) << ", random access attempt " << ra_attempts << " failed\n";
            ra_atempt_failed();
            break;
        }
        if (rnti > 0xFFFF)
        {
            std::cout << "UE: corrupted temp_c_rnti, larger than 0xFFFF in " << to_string(msg.type) << " while " << to_string(ra_state) << ", dropping\n";
            ra_atempt_failed();
            break;
        }
        temp_c_rnti = static_cast<std::uint16_t>(rnti);
        ue_id = 0x123456789a; // normally it is S-TMSI or a random value but this sim is only for first attachment

        Msg msg_3 = {
            .layer = Layer::RRC,
            .type = MsgType::RRC_CONNECTION_REQ,
            .fields = {
                {"ue_id", std::format("{:#012x}", *ue_id)},
                {"establishmentCause", "mo-Signalling"},
                {"temp_c_rnti", std::format("{:#06x}", *temp_c_rnti)},
            },
            .nas = std::nullopt,
        };
        std::cout << "UE -> eNB:\n"
                  << to_string(msg_3) << "\n";
        uplink.push(std::move(msg_3));
        ra_state = RaState::WAIT_MSG4;
        break;
    }

    case MsgType::RRC_CONNECTION_SETUP:
    {
        if (ra_state != RaState::WAIT_MSG4)
        {
            std::cout << "UE: unexpected " << to_string(msg.type) << " while " << to_string(ra_state) << ", dropped\n";
            return;
        }
        break;
    }

    default:
        std::cout << "UE: unexpected message type: " << to_string(msg.type) << " while " << to_string(ra_state) << ", dropped\n";
        break;
    }
}
