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

void UE::start_random_access()
{

    // build msg1
    if (ra_state != RaState::IDLE)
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

    ra_state = RaState::IDLE;
    start_random_access();
}

void UE::t3410_expired(std::uint64_t now_ms)
{

    t3410_deadline_ms.reset();
    attach_attempts++;
    c_rnti.reset();
    rrc_state = RrcState::IDLE;
    emm_state = EmmState::DE_REGISTERED; // EMM-DEREGISTERED.ATTEMPTING-TO-ATTACH while T3411 runs
    if (attach_attempts >= ATTACH_ATTEMPT_LIMIT)
    {
        std::cout << "UE: attach failed after " << attach_attempts << " attempts, giving up, EMM DE_REGISTERED\n";
        attach_failed = true;
        return;
    }
    t3411_deadline_ms = now_ms + T3411_MS;
    std::cout << "UE: RRC released locally, starting T3411 (" << T3411_MS / 1000 << " s) before attach attempt " << attach_attempts + 1 << "\n";
}

void UE::t3411_expired()
{
    t3411_deadline_ms.reset();
    start_random_access(); // new RRC connection; Msg4 success sends the Attach Request again
}

void UE::send_attach_req(std::uint64_t now_ms)
{
    Msg rrc_connection_setup_comp = {
        .layer = Layer::RRC,
        .type = MsgType::RRC_CONNECTION_SETUP_COMP,
        .fields = {{"imsi", usim.imsi}},
        .nas = MsgType::ATTACH_REQ,
    };

    std::cout << "UE -> eNB:\n"
              << to_string(rrc_connection_setup_comp) << "\n";
    uplink.push(std::move(rrc_connection_setup_comp));

    emm_state = EmmState::REGISTERED_INITIATED;
    t3410_deadline_ms = now_ms + T3410_MS;
}

void UE::step(std::uint64_t now_ms)
{
    // guard
    if (t3410_deadline_ms && now_ms >= *t3410_deadline_ms)
    {
        std::cout << "UE: T3410 expired at " << now_ms << " ms, no Attach Accept for attach attempt " << attach_attempts + 1 << "\n";
        t3410_expired(now_ms);
        return;
    }
    if (t3411_deadline_ms && now_ms >= *t3411_deadline_ms)
    {
        std::cout << "UE: T3411 expired at " << now_ms << " ms, retrying attach\n";
        t3411_expired();
        return;
    }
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

        auto ue_id_it = msg.fields.find("ue_id");
        if (ue_id_it == msg.fields.end())
        {
            std::cout << "UE: missing ue_id in " << to_string(msg.type) << " while " << to_string(ra_state) << ", dropping\n";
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

        unsigned long recieved_rnti = 0;
        std::uint64_t recieved_ue_id = 0;

        try
        {
            recieved_rnti = std::stoul(c_rnti_it->second, nullptr, 16);
            recieved_ue_id = std::stoull(ue_id_it->second, nullptr, 16);
        }
        catch (const std::exception &e)
        {
            std::cout << "UE: unparseable " << to_string(msg.type) << " (ue_id \"" << ue_id_it->second << "\", temp_c_rnti \"" << c_rnti_it->second << "\": " << e.what() << ") while " << to_string(ra_state) << ", dropping\n";
            ra_atempt_failed();
            break;
        }

        if (recieved_ue_id != ue_id)
        {
            std::cout << "UE: " << to_string(msg.type) << " echoes ue_id " << std::format("{:#012x}", recieved_ue_id) << ", mine is " << std::format("{:#012x}", *ue_id) << ", contention resolution lost, random access attempt " << ra_attempts << " failed\n";
            ra_atempt_failed();
            break;
        }
        if (recieved_rnti != temp_c_rnti)
        {
            std::cout << "UE: " << to_string(msg.type) << " addressed to temp_c_rnti " << std::format("{:#06x}", recieved_rnti) << ", mine is " << std::format("{:#06x}", *temp_c_rnti) << " (meant for another UE), random access attempt " << ra_attempts << " failed\n";
            ra_atempt_failed();
            break;
        }

        c_rnti = temp_c_rnti;
        temp_c_rnti.reset();
        ra_attempts = 0;
        rrc_state = RrcState::CONNECTED;
        ra_state = RaState::IDLE;

        std::cout << "UE: contention resolution won, RRC CONNECTED, C-RNTI " << std::format("{:#06x}", *c_rnti) << "\n";
        send_attach_req(now_ms);

        break;
    }

    default:
        std::cout << "UE: unexpected message type: " << to_string(msg.type) << " while " << to_string(ra_state) << ", dropped\n";
        break;
    }
}
