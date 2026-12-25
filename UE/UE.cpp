#include "UE.hpp"
#include <utility>
#include <iostream>
#include <exception>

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
        std::cout << "UE: attach failed after " << attach_attempts << " attempts, giving up, EMM " << to_string(emm_state) << "\n";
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
        .fields = {{"imsi", usim.imsi}, {"ue_caps", UE_CAPS}},
        .nas = MsgType::ATTACH_REQ,
    };

    std::cout << "UE -> eNB:\n"
              << to_string(rrc_connection_setup_comp) << "\n";
    uplink.push(std::move(rrc_connection_setup_comp));

    std::cout << "UE: EMM " << to_string(emm_state) << " -> REGISTERED_INITIATED, T3410 started (" << T3410_MS / 1000 << " s)\n";
    emm_state = EmmState::REGISTERED_INITIATED;
    t3410_deadline_ms = now_ms + T3410_MS;
}

// The network ended the attach (Authentication Reject or Attach Reject): stop the attach
// timers, release the RRC connection locally and give up. No T3411 retry.
void UE::abort_attach()
{
    t3410_deadline_ms.reset();
    t3411_deadline_ms.reset();
    c_rnti.reset();
    kasme.reset();
    nas_sec.reset();
    rrc_state = RrcState::IDLE;
    emm_state = EmmState::DE_REGISTERED;
    attach_failed = true;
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
    case MsgType::AUTH_REQ:
    {

        if (emm_state != EmmState::REGISTERED_INITIATED || rrc_state != RrcState::CONNECTED)
        {
            std::cout << "UE: unexpected " << to_string(msg.type) << " while EMM " << to_string(emm_state) << ", RRC " << to_string(rrc_state) << ", dropped\n";
            break;
        }

        auto rand_it = msg.fields.find("rand");
        auto sqn_it = msg.fields.find("sqn");
        auto mac_it = msg.fields.find("mac");
        if (rand_it == msg.fields.end() || sqn_it == msg.fields.end() || mac_it == msg.fields.end())
        {
            std::cout << "UE: " << to_string(msg.type) << " is missing" << (rand_it == msg.fields.end() ? " rand" : "") << (sqn_it == msg.fields.end() ? " sqn" : "") << (mac_it == msg.fields.end() ? " mac" : "") << ", dropping\n";
            break;
        }

        std::uint64_t rand = 0, sqn = 0;
        std::size_t mac = 0;
        try
        {
            // base 16: the fields are "0x..." hex; stoull because these are 64-bit values
            rand = std::stoull(rand_it->second, nullptr, 16);
            sqn = std::stoull(sqn_it->second, nullptr, 16);
            mac = std::stoull(mac_it->second, nullptr, 16);
        }
        catch (const std::exception &e) // std::invalid_argument or std::out_of_range
        {
            std::cout << "UE: unparseable " << to_string(msg.type) << " (rand \"" << rand_it->second << "\", sqn \"" << sqn_it->second << "\", mac \"" << mac_it->second << "\": " << e.what() << "), dropping\n";
            break;
        }

        AuthResult result;
        if (impostor)
        {
            // no K: the AUTN (MAC) cannot be checked and RES cannot be computed, so guess one
            std::cout << "UE: impostor, no K: skipping the AUTN check and guessing RES\n";
            result = {AuthStatus::OK, static_cast<std::size_t>(rand), std::nullopt, std::nullopt}; // no K, so no CK/IK either
        }
        else
            result = usim.authenticate(rand, sqn, mac);

        Msg response;

        switch (result.state)
        {
        case AuthStatus::SYNC_FAILURE:
        {
            std::cout << "UE: USIM rejects " << to_string(msg.type) << ": SQN " << std::format("{:#014x}", sqn) << " is not fresh (synch failure, cause #21)\n";

            response = {
                .layer = Layer::NAS,
                .type = MsgType::AUTH_FAIL,
                .fields = {
                    {"cause", "21"}},
                .nas = std::nullopt};
            break;
        }
        case AuthStatus::MAC_FAILURE:
        {
            std::cout << "UE: USIM rejects " << to_string(msg.type) << ": MAC does not match, network does not know K (MAC failure, cause #20)\n";

            response = {
                .layer = Layer::NAS,
                .type = MsgType::AUTH_FAIL,
                .fields = {
                    {"cause", "20"}},
                .nas = std::nullopt};
            break;
        }
        case AuthStatus::OK:
        {
            if (result.ck && result.ik) // the impostor has no K, so no CK/IK and no K_ASME
                kasme = toy_kasme(*result.ck, *result.ik, sqn);
            nas_sec.reset(); // a new K_ASME needs a new Security Mode Command
            response = {
                .layer = Layer::NAS,
                .type = MsgType::AUTH_RES,
                .fields = {
                    {"res", std::format("{:#018x}", *result.res)}},
                .nas = std::nullopt};
            break;
        }
        }

        std::cout << "UE -> MME:\n" // really carried in RRC ULInformationTransfer + S1AP Uplink NAS Transport
                  << to_string(response) << "\n";

        uplink.push(std::move(response));
        break;
    }

    case MsgType::NAS_SECURITY_MODE_CMD:
    {
        if (emm_state != EmmState::REGISTERED_INITIATED || rrc_state != RrcState::CONNECTED || !kasme)
        {
            std::cout << "UE: unexpected " << to_string(msg.type) << " while EMM " << to_string(emm_state) << ", RRC " << to_string(rrc_state) << (kasme ? "" : ", no K_ASME") << ", dropped\n";
            break;
        }

        auto eea_it = msg.fields.find("eea");
        auto eia_it = msg.fields.find("eia");
        auto caps_it = msg.fields.find("ue_caps");
        auto count_it = msg.fields.find("count");
        auto mac_it = msg.fields.find("mac");
        if (eea_it == msg.fields.end() || eia_it == msg.fields.end() || caps_it == msg.fields.end() || count_it == msg.fields.end() || mac_it == msg.fields.end())
        {
            std::cout << "UE: " << to_string(msg.type) << " is missing a field (needs eea, eia, ue_caps, count, mac), dropping\n";
            break;
        }

        std::uint32_t count = 0;
        std::size_t mac = 0;
        try
        {
            count = static_cast<std::uint32_t>(std::stoul(count_it->second));
            mac = std::stoull(mac_it->second, nullptr, 16);
        }
        catch (const std::exception &e)
        {
            std::cout << "UE: unparseable " << to_string(msg.type) << " (count \"" << count_it->second << "\", mac \"" << mac_it->second << "\": " << e.what() << "), dropping\n";
            break;
        }
        if (nas_sec && count < nas_sec->dl_count)
        {
            std::cout << "UE: " << to_string(msg.type) << " with old NAS COUNT " << count << " (expected >= " << nas_sec->dl_count << "), replay, dropping\n";
            break;
        }

        const std::string &eea = eea_it->second;
        const std::string &eia = eia_it->second;
        // The algorithm is read from a message not yet verified; safe because the MAC covers it.
        std::size_t k_nas_int = toy_nas_int_key(*kasme, eia);

        // 24.301 5.4.3.5: #23 UE security capabilities mismatch, #24 security mode rejected, unspecified
        const char *cause = nullptr;
        if (toy_nas_mac(k_nas_int, /*uplink=*/false, msg) != mac)
        {
            std::cout << "UE: " << to_string(msg.type) << " fails the integrity check, network does not hold my K_ASME (#24)\n";
            cause = "24";
        }
        else if (caps_it->second != UE_CAPS)
        {
            std::cout << "UE: replayed ue_caps \"" << caps_it->second << "\" != sent \"" << UE_CAPS << "\", Attach Request was altered (bidding down, #23)\n";
            cause = "23";
        }
        else if (!has_alg(UE_CAPS, eea) || !has_alg(UE_CAPS, eia) || eia == "EIA0")
        {
            std::cout << "UE: selected " << eea << "/" << eia << " not allowed (unsupported, or null integrity outside an emergency call) (#24)\n";
            cause = "24";
        }

        if (cause)
        {
            Msg reject = {
                .layer = Layer::NAS,
                .type = MsgType::NAS_SECURITY_MODE_REJ, // sent unprotected: no security context was accepted
                .fields = {{"cause", cause}},
                .nas = std::nullopt};
            std::cout << "UE -> MME:\n"
                      << to_string(reject) << "\n";
            uplink.push(std::move(reject));
            break;
        }

        nas_sec = NasSecurity{.eea = eea, .eia = eia, .k_nas_int = k_nas_int, .ul_count = 0, .dl_count = count + 1};
        std::cout << "UE: " << to_string(msg.type) << " verified, NAS security on (" << eea << " ciphering, " << eia << " integrity)\n";

        // ponytail: integrity-protected only; ciphering is not modelled because the message carries
        // no payload here (real one: IMEISV). Ciphering is shown in PDCP (SPEC section F).
        Msg complete = {
            .layer = Layer::NAS,
            .type = MsgType::NAS_SECURITY_MODE_COMP,
            .fields = {{"count", std::to_string(nas_sec->ul_count)}},
            .nas = std::nullopt};
        complete.fields["mac"] = std::format("{:#018x}", toy_nas_mac(nas_sec->k_nas_int, /*uplink=*/true, complete));
        nas_sec->ul_count++;

        std::cout << "UE -> MME:\n"
                  << to_string(complete) << "\n";
        uplink.push(std::move(complete));
        break;
    }

    case MsgType::AUTH_REJ:
    {
        if (emm_state != EmmState::REGISTERED_INITIATED)
        {
            std::cout << "UE: unexpected " << to_string(msg.type) << " while EMM " << to_string(emm_state) << ", dropped\n";
            break;
        }
        // real UE: the USIM now counts as invalid for EPS until it is removed or the UE restarts
        std::cout << "UE: Authentication Reject, the network did not accept this SIM; attach aborted, no retry\n";
        abort_attach();
        break;
    }

    case MsgType::ATTACH_REJ:
    {
        if (emm_state != EmmState::REGISTERED_INITIATED)
        {
            std::cout << "UE: unexpected " << to_string(msg.type) << " while EMM " << to_string(emm_state) << ", dropped\n";
            break;
        }
        // real UE: the EMM cause in the reject decides whether and when to retry; this sim sends none
        std::cout << "UE: Attach Reject (no EMM cause), attach aborted\n";
        abort_attach();
        break;
    }

    default:
        std::cout << "UE: unexpected " << to_string(msg.type) << " while EMM " << to_string(emm_state) << ", RRC " << to_string(rrc_state) << ", RA " << to_string(ra_state) << ", dropped\n";
        break;
    }
}
