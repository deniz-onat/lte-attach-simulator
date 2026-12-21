#include "UE.hpp"
#include <utility>
#include <iostream>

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

    Msg msg1 = {Layer::MAC, MsgType::MSG_1, {{"preamble", "42"}}, std::nullopt};

    std::cout << "UE -> eNB:\n"
              << to_string(msg1) << "\n";
    uplink.push(std::move(msg1));
    ra_attempts++;
    ra_state = RaState::WAIT_MSG2;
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

        ue_id = 0x123456789a; // normally it is S-TMSI or a random value but this sim is only for first attachment

        Msg msg_3 = {
            .layer = Layer::RRC,
            .type = MsgType::RRC_CONNECTION_REQ,
            .fields = {{"ue_id", std::format("{:#012x}", *ue_id)}, {"establishmentCause", "mo-Signalling"}},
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
