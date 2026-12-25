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
    contention_deadline_ms.reset();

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
    as_sec.reset(); // RRC release ends the AS security context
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
        .fields = {{"imsi", usim.imsi}, {"ue_caps", UE_CAPS}, {"esm", "PDN_CONNECTIVITY_REQ"}},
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
    kenb.reset();
    nas_sec.reset();
    as_sec.reset();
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
    if (contention_deadline_ms && now_ms >= *contention_deadline_ms)
    {
        std::cout << "UE: contention resolution timer expired at " << now_ms << " ms, no Msg4, random access attempt " << ra_attempts << " failed\n";
        ra_atempt_failed();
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
        contention_deadline_ms = now_ms + CONTENTION_RESOLUTION_MS;
        break;
    }

    case MsgType::RRC_CONNECTION_SETUP:
    {
        if (ra_state != RaState::WAIT_MSG4)
        {
            std::cout << "UE: unexpected " << to_string(msg.type) << " while " << to_string(ra_state) << ", dropped\n";
            return;
        }
        contention_deadline_ms.reset();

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
        if (eea_it == msg.fields.end() || eia_it == msg.fields.end() || caps_it == msg.fields.end())
        {
            std::cout << "UE: " << to_string(msg.type) << " is missing eea, eia or ue_caps, dropping\n";
            break;
        }
        const std::string &eea = eea_it->second;
        const std::string &eia = eia_it->second;

        // The algorithm is read from a message not yet verified; safe because the MAC covers it.
        SecurityContext sec = nas_context(*kasme, eea, eia);
        if (nas_sec)
            sec.dl_count = nas_sec->dl_count; // a repeated command under the same K_ASME must carry a newer COUNT

        // 24.301 5.4.3.5: #23 UE security capabilities mismatch, #24 security mode rejected, unspecified
        const char *cause = nullptr;
        if (!verify(msg, sec, /*uplink=*/false, "UE"))
        {
            std::cout << "UE: network does not hold my K_ASME, or the command is replayed (#24)\n";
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

        nas_sec = sec;
        std::cout << "UE: " << to_string(msg.type) << " verified, NAS security on (" << eea << " ciphering, " << eia << " integrity)\n";

        Msg complete = {
            .layer = Layer::NAS,
            .type = MsgType::NAS_SECURITY_MODE_COMP,
            .fields = {},
            .nas = std::nullopt};
        std::uint32_t ul_count = nas_sec->ul_count;
        protect(complete, *nas_sec, /*uplink=*/true);
        // K_eNB = KDF(K_ASME, uplink NAS COUNT) (33.401 A.3); the MME derives the same from this message
        kenb = toy_key(*kasme, std::format("kenb|{}", ul_count));

        std::cout << "UE -> MME:\n"
                  << to_string(complete) << "\n";
        uplink.push(std::move(complete));
        break;
    }

    case MsgType::AS_SECURITY_MODE_CMD:
    {
        if (rrc_state != RrcState::CONNECTED || !kenb)
        {
            std::cout << "UE: unexpected " << to_string(msg.type) << " while RRC " << to_string(rrc_state) << (kenb ? "" : ", no K_eNB") << ", dropped\n";
            break;
        }
        auto eea_it = msg.fields.find("eea");
        auto eia_it = msg.fields.find("eia");
        if (eea_it == msg.fields.end() || eia_it == msg.fields.end())
        {
            std::cout << "UE: " << to_string(msg.type) << " is missing eea or eia, dropping\n";
            break;
        }
        const std::string &eea = eea_it->second;
        const std::string &eia = eia_it->second;
        if (!has_alg(UE_CAPS, eea) || !has_alg(UE_CAPS, eia) || eia == "EIA0")
        {
            std::cout << "UE: " << to_string(msg.type) << " selects " << eea << "/" << eia << ", not allowed, dropping\n";
            break;
        }

        SecurityContext sec = as_context(*kenb, eea, eia);
        if (!verify(msg, sec, /*uplink=*/false, "UE"))
        {
            // a real UE answers with SecurityModeFailure; here T3410 takes care of recovery
            std::cout << "UE: dropping " << to_string(msg.type) << "\n";
            break;
        }
        as_sec = sec;
        std::cout << "UE: " << to_string(msg.type) << " verified, AS security on (" << eea << " ciphering, " << eia << " integrity, keys from K_eNB)\n";

        Msg complete = {
            .layer = Layer::RRC,
            .type = MsgType::AS_SECURITY_MODE_COMP,
            .fields = {},
            .nas = std::nullopt};
        protect(complete, *as_sec, /*uplink=*/true);
        std::cout << "UE -> eNB:\n"
                  << to_string(complete) << "\n";
        uplink.push(std::move(complete));
        break;
    }

    case MsgType::RRC_CONNECTION_RECONFIG:
    {
        if (emm_state != EmmState::REGISTERED_INITIATED || rrc_state != RrcState::CONNECTED || !nas_sec || !as_sec)
        {
            std::cout << "UE: unexpected " << to_string(msg.type) << " while EMM " << to_string(emm_state) << ", RRC " << to_string(rrc_state) << (as_sec ? "" : ", no AS security") << ", dropped\n";
            break;
        }
        // the only reconfiguration in this sim is the one carrying the Attach Accept
        if (msg.nas != MsgType::ATTACH_ACC)
        {
            std::cout << "UE: " << to_string(msg.type) << " carries NAS " << (msg.nas ? to_string(*msg.nas) : "none") << ", expected ATTACH_ACC, dropping\n";
            break;
        }
        auto ip_it = msg.fields.find("ip");
        auto guti_it = msg.fields.find("guti");
        if (ip_it == msg.fields.end() || guti_it == msg.fields.end())
        {
            std::cout << "UE: Attach Accept is missing ip or guti, dropping\n";
            break;
        }
        if (!verify(msg, *as_sec, /*uplink=*/false, "UE"))
        {
            std::cout << "UE: dropping " << to_string(msg.type) << "\n";
            break;
        }

        t3410_deadline_ms.reset();
        attach_attempts = 0;
        ip = ip_it->second;
        guti = guti_it->second;
        std::cout << "UE: Attach Accept, T3410 stopped, IP " << *ip << ", GUTI " << *guti << ", DRB1 up\n";

        Msg reconfig_complete = {
            .layer = Layer::RRC,
            .type = MsgType::RRC_CONNECTION_RECONFIG_COMP,
            .fields = {},
            .nas = std::nullopt};
        protect(reconfig_complete, *as_sec, /*uplink=*/true);
        std::cout << "UE -> eNB:\n"
                  << to_string(reconfig_complete) << "\n";
        uplink.push(std::move(reconfig_complete));

        Msg attach_complete = {
            .layer = Layer::NAS,
            .type = MsgType::NAS_ATTACH_COMP,
            .fields = {{"esm", "ACTIVATE_DEFAULT_EPS_BEARER_CTX_ACC"}},
            .nas = std::nullopt};
        protect(attach_complete, *nas_sec, /*uplink=*/true);
        std::cout << "UE -> MME:\n" // really carried in RRC ULInformationTransfer
                  << to_string(attach_complete) << "\n";
        uplink.push(std::move(attach_complete));

        std::cout << "UE: EMM " << to_string(emm_state) << " -> REGISTERED\n";
        emm_state = EmmState::REGISTERED;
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

void UE::send_ip_packet(std::uint64_t now_ms)
{
    if (emm_state != EmmState::REGISTERED || !as_sec || !ip)
    {
        std::cout << "UE: no IP connectivity (EMM " << to_string(emm_state) << "), not sending\n";
        return;
    }

    auto packet = build_ipv4(*ip, "8.8.8.8", 1, build_icmp_echo(1, 1, "ping"));
    if (!packet)
    {
        std::cout << "UE: cannot build an IP packet from address \"" << *ip << "\"\n";
        return;
    }
    std::cout << "UE IP: echo request " << ipv4_summary(*packet) << "\n"
              << "  " << to_hex(*packet) << "\n";

    // PDCP data PDU, 12-bit SN. User plane is ciphered only: LTE has no integrity protection on DRBs.
    std::uint32_t count = drb1_ul_count++;
    Bytes pdcp = {static_cast<std::uint8_t>(0x80 | ((count >> 8) & 0x0F)), static_cast<std::uint8_t>(count & 0xFF)};
    Bytes sdu = *packet;
    toy_eea(sdu, as_sec->k_enc, count, DRB1_ID, /*uplink=*/true);
    pdcp.insert(pdcp.end(), sdu.begin(), sdu.end());
    std::cout << "UE PDCP: DRB" << int(DRB1_ID) << ", SN " << count << ", ciphered with " << as_sec->eea << " (K_UPenc), " << pdcp.size() << " bytes\n"
              << "  " << to_hex(pdcp) << "\n";

    // Each TB carries 1 byte MAC subheader + 2 bytes RLC header + data, 3 bytes CRC added by PHY
    std::vector<Bytes> pieces = segment(pdcp, UL_TB_BYTES - 3);
    std::cout << "UE MAC: UL grant " << UL_TB_BYTES << " bytes per TTI -> RLC sends " << pieces.size() << " segment(s)\n";

    for (std::size_t i = 0; i < pieces.size(); ++i)
    {
        // 36.322 AMD PDU, 10-bit SN. FI bit 1: does not start the SDU, bit 0: does not end it.
        std::uint8_t fi = (i == 0 ? 0 : 0b10) | (i + 1 == pieces.size() ? 0 : 0b01);
        std::uint16_t sn = rlc_ul_sn;
        rlc_ul_sn = (rlc_ul_sn + 1) & 0x3FF;
        Bytes rlc = {static_cast<std::uint8_t>(0x80 | (fi << 3) | ((sn >> 8) & 0x03)), static_cast<std::uint8_t>(sn & 0xFF)};
        rlc.insert(rlc.end(), pieces[i].begin(), pieces[i].end());
        std::cout << "UE RLC AM: SN " << sn << ", FI " << std::format("{:02b}", fi) << ", " << pieces[i].size() << " data bytes\n";

        Bytes tb = {DRB1_LCID};
        tb.insert(tb.end(), rlc.begin(), rlc.end());
        std::cout << "UE MAC: LCID " << int(DRB1_LCID) << " (DRB" << int(DRB1_ID) << "), MAC PDU " << tb.size() << " bytes\n";

        std::uint32_t crc = crc24a(tb);
        tb.push_back(crc >> 16);
        tb.push_back(crc >> 8);
        tb.push_back(crc);
        std::uint64_t tti = now_ms + i;
        std::cout << "UE PHY: CRC24A " << std::format("{:06x}", crc) << ", PUSCH, TTI " << tti << ", HARQ process " << tti % 8 << "\n";

        Msg msg = {
            .layer = Layer::PHY,
            .type = MsgType::UL_TRANSPORT_BLOCK,
            .fields = {{"tti", std::to_string(tti)}, {"tb", to_hex(tb)}},
            .nas = std::nullopt};
        std::cout << "UE -> eNB:\n"
                  << to_string(msg) << "\n";
        uplink.push(std::move(msg));
    }
}
