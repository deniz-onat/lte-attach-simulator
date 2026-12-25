#include "Network.hpp"

Network::Network(std::queue<Msg> &uplink, std::queue<Msg> &downlink, Hss hss)
    : uplink(uplink), downlink(downlink), hss(std::move(hss))
{
}

void Network::drop_context()
{
    context.imsi.reset();
    context.ue_id.reset();
    context.xres.reset();
    context.kasme.reset();
    context.ue_caps.reset();
    context.nas_sec.reset();
    context.kenb.reset();
    context.as_sec.reset();
    context.ip.reset();
    context.guti.reset();
    context.rlc_rx_sn = 0;
    context.rlc_rx_sdu.reset();
    context.drb1_rx_count = 0;
}

void Network::send_attach_reject()
{
    Msg reject = {
        .layer=Layer::NAS,
        .type=MsgType::ATTACH_REJ,
        .fields={},
        .nas=std::nullopt,
    };

    std::cout<<"MME -> UE:\n"<<to_string(reject)<<"\n";
    downlink.push(std::move(reject));
}

// Authentication Reject: the UE failed authentication (RES != XRES). Unlike Attach Reject,
// the UE must treat its SIM as invalid for EPS and not retry.
void Network::send_auth_reject()
{
    Msg reject = {
        .layer = Layer::NAS,
        .type = MsgType::AUTH_REJ,
        .fields = {},
        .nas = std::nullopt,
    };

    std::cout << "MME -> UE:\n"
              << to_string(reject) << "\n";
    downlink.push(std::move(reject));
}

void Network::step()
{
    if (uplink.empty())
        return;

    Msg msg = std::move(uplink.front());
    uplink.pop();

    switch (msg.type)
    {
    case MsgType::MSG_1:
    {

        // setup temp C RNTI
        context.temp_c_rnti = 0x42;

        Msg msg_2 = {
            Layer::MAC,
            MsgType::MSG_2,
            {{"ta", "12"},
             {"ul_grant_bytes", "7"},
             {"temp_c_rnti", std::format("{:#06x}", context.temp_c_rnti)},
             {"preamble", msg.fields.at("preamble")}},
            std::nullopt};

        std::cout << "eNB -> UE:\n"
                  << to_string(msg_2) << "\n";
        downlink.push(std::move(msg_2));

        break;
    }
    case MsgType::RRC_CONNECTION_REQ:
    {
        auto c_rnti_it = msg.fields.find("temp_c_rnti");
        auto ue_id_it = msg.fields.find("ue_id");
        if (c_rnti_it == msg.fields.end())
        {
            std::cout << "eNB: missing temp_c_rnti in " << to_string(msg.type) << ", dropping\n";
            break;
        }
        if (ue_id_it == msg.fields.end())
        {
            std::cout << "eNB: missing ue_id in " << to_string(msg.type) << ", dropping\n";
            break;
        }

        unsigned long recieved_rnti = 0;

        try
        {
            recieved_rnti = std::stoul(c_rnti_it->second, nullptr, 16);
        }
        catch (const std::exception &e)
        {
            std::cout << "eNB: unparseable " << to_string(msg.type) << " (temp_c_rnti \"" << c_rnti_it->second << "\": " << e.what() << "), dropping\n";
            break;
        }

        if (recieved_rnti != context.temp_c_rnti)
        {
            std::cout << "eNB: " << to_string(msg.type) << " carries temp_c_rnti " << std::format("{:#06x}", recieved_rnti) << ", this context has " << std::format("{:#06x}", context.temp_c_rnti) << ", dropping\n";
            break;
        }
        context.ue_id = ue_id_it->second;
        if (msg4_lost)
        {
            std::cout << "eNB: Msg4 lost on the air (--msg4-lost)\n";
            break;
        }

        Msg rrc_connection_setup = {
            .layer = Layer::RRC,
            .type = MsgType::RRC_CONNECTION_SETUP,
            .fields = {
                {"ue_id", *context.ue_id},
                {"temp_c_rnti", std::format("{:#06x}", context.temp_c_rnti)},
            },
            .nas = std::nullopt,
        };

        std::cout << "eNB -> UE:\n"
                  << to_string(rrc_connection_setup) << "\n";
        downlink.push(std::move(rrc_connection_setup));
        break;
    }

    case MsgType::RRC_CONNECTION_SETUP_COMP:
    {
        if (msg.nas != MsgType::ATTACH_REQ)
        {
            std::cout << "eNB: " << to_string(msg.type) << " carries NAS " << (msg.nas ? to_string(*msg.nas) : "none") << ", expected ATTACH_REQ, dropping\n";
            break;
        }

        auto imsi_it = msg.fields.find("imsi");
        if (imsi_it == msg.fields.end())
        {
            std::cout << "MME: missing imsi in Attach Request (" << to_string(msg.type) << "), dropping\n";
            break;
        }

        auto caps_it = msg.fields.find("ue_caps");
        if (caps_it == msg.fields.end())
        {
            std::cout << "MME: missing ue_caps in Attach Request (" << to_string(msg.type) << "), dropping\n";
            break;
        }

        auto auth_vector = hss.get_auth_vector(imsi_it->second);
        if (!auth_vector)
        {
            std::cout << "MME: no authentication vector for IMSI " << imsi_it->second << ", rejecting attach (Attach Reject not modelled yet)\n";
            break;
        }

        context.imsi = imsi_it->second;
        context.xres = auth_vector->xres;
        context.kasme = auth_vector->kasme;
        context.nas_sec.reset(); // new K_ASME, new Security Mode Command
        context.ue_caps = caps_it->second;
        if (bidding_down)
        {
            context.ue_caps = "EEA0,EIA1";
            std::cout << "attacker: rewrites ue_caps in the unprotected Attach Request: \"" << caps_it->second << "\" -> \"" << *context.ue_caps << "\"\n";
        }

        Msg auth_req = {
            .layer = Layer::NAS,
            .type = MsgType::AUTH_REQ,
            .fields = {
                {"rand", std::format("{:#018x}", auth_vector->rand)},
                {"sqn", std::format("{:#018x}", auth_vector->sqn)},
                {"mac", std::format("{:#018x}", auth_vector->mac)}},
            .nas = std::nullopt,
        };

        std::cout << "MME -> UE:\n" // really carried in S1AP Downlink NAS Transport + RRC DLInformationTransfer
                  << to_string(auth_req) << "\n";
        downlink.push(std::move(auth_req));
        break;
    }

    case MsgType::AUTH_RES:
    {

        auto res_it = msg.fields.find("res");
        if (res_it == msg.fields.end())
        {
            std::cout << "MME: " << to_string(msg.type) << " carries no res, dropping context and rejecting attach\n";
            drop_context();
            send_attach_reject();
            break;
        }

        std::size_t res;
        try
        {
            res = std::stoull(res_it->second, nullptr, 16);
        }
        catch (const std::exception &e)
        {
            std::cout << "MME: unparseable " << to_string(msg.type) << " (res \"" << res_it->second << "\": " << e.what() << "), dropping\n";
            drop_context();
            send_attach_reject();
            break;
        }
        if (!context.xres || !context.kasme || !context.ue_caps) // all three are set together with the challenge
        {
            std::cout << "MME: " << to_string(msg.type) << " but no authentication challenge is outstanding (duplicate or late), dropping\n";
            break;
        }
        if (res != *context.xres)
        {
            std::cout << "MME: RES " << std::format("{:#018x}", res) << " != XRES " << std::format("{:#018x}", *context.xres) << ", UE does not know K, rejecting\n";
            drop_context();
            send_auth_reject();
            break;
        }
        context.xres.reset();
        std::cout << "MME: RES matches XRES, UE authenticated\n";

        // strongest algorithm both sides support; EEA0 (null ciphering) is always supported,
        // EIA0 (null integrity) is never chosen outside an emergency call
        const std::string &caps = *context.ue_caps;
        std::string eea = has_alg(caps, "EEA2") ? "EEA2" : has_alg(caps, "EEA1") ? "EEA1" : "EEA0";
        std::string eia = has_alg(caps, "EIA2") ? "EIA2" : has_alg(caps, "EIA1") ? "EIA1" : "";
        if (eia.empty())
        {
            std::cout << "MME: no integrity algorithm in common with ue_caps \"" << caps << "\", rejecting attach\n";
            drop_context();
            send_attach_reject();
            break;
        }

        context.nas_sec = nas_context(*context.kasme, eea, eia);
        Msg security_mode_cmd = {
            .layer = Layer::NAS,
            .type = MsgType::NAS_SECURITY_MODE_CMD,
            .fields = {
                {"eea", eea},
                {"eia", eia},
                {"ue_caps", caps}}, // replayed, so the UE can detect a bidding-down attack
            .nas = std::nullopt};
        // integrity-protected with the new K_NASint, not ciphered (the UE has no key yet to decipher it)
        protect(security_mode_cmd, *context.nas_sec, /*uplink=*/false);

        std::cout << "MME -> UE:\n" // really carried in S1AP Downlink NAS Transport + RRC DLInformationTransfer
                  << to_string(security_mode_cmd) << "\n";
        downlink.push(std::move(security_mode_cmd));
        break;
    }

    case MsgType::NAS_SECURITY_MODE_COMP:
    {
        if (!context.nas_sec || !context.kasme || !context.imsi)
        {
            std::cout << "MME: " << to_string(msg.type) << " but no Security Mode Command was sent, dropping\n";
            break;
        }
        if (!verify(msg, *context.nas_sec, /*uplink=*/true, "MME"))
        {
            std::cout << "MME: dropping " << to_string(msg.type) << "\n";
            break;
        }
        const SecurityContext &nas = *context.nas_sec;
        std::cout << "MME: NAS security on (" << nas.eea << " ciphering, " << nas.eia << " integrity)\n";

        // step 13: default bearer. The SGW/PGW is only these log lines and a fixed address
        context.ip = UE_IP;
        std::cout << "MME -> SGW/PGW: Create Session Request (IMSI " << *context.imsi << ", APN " << APN << ")\n"
                  << "SGW/PGW -> MME: Create Session Response (UE IP " << *context.ip << ", default bearer EBI 5)\n";

        // K_eNB from K_ASME and the uplink NAS COUNT of this message (verify moved ul_count past it)
        context.kenb = toy_key(*context.kasme, std::format("kenb|{}", nas.ul_count - 1));
        context.guti = GUTI;
        std::cout << "MME -> eNB: Initial Context Setup Request (K_eNB, UE security capabilities, NAS Attach Accept)\n"; // S1AP

        // step 14: AS security, eNB <-> UE, keys from K_eNB.
        // the eNB reuses the MME's algorithms; a real eNB has its own priority list
        context.as_sec = as_context(*context.kenb, nas.eea, nas.eia);
        Msg as_security_mode_cmd = {
            .layer = Layer::RRC,
            .type = MsgType::AS_SECURITY_MODE_CMD,
            .fields = {{"eea", nas.eea}, {"eia", nas.eia}},
            .nas = std::nullopt};
        protect(as_security_mode_cmd, *context.as_sec, /*uplink=*/false); // integrity only, like the NAS one

        std::cout << "eNB -> UE:\n"
                  << to_string(as_security_mode_cmd) << "\n";
        downlink.push(std::move(as_security_mode_cmd));
        break;
    }

    case MsgType::AS_SECURITY_MODE_COMP:
    {
        if (!context.as_sec || !context.ip || !context.guti)
        {
            std::cout << "eNB: " << to_string(msg.type) << " but no AS Security Mode Command was sent, dropping\n";
            break;
        }
        if (!verify(msg, *context.as_sec, /*uplink=*/true, "eNB"))
        {
            std::cout << "eNB: dropping " << to_string(msg.type) << "\n";
            break;
        }
        std::cout << "eNB: AS security on (" << context.as_sec->eea << " ciphering, " << context.as_sec->eia << " integrity)\n";
        if (no_attach_accept)
        {
            std::cout << "eNB: RRC Reconfiguration with the Attach Accept not sent (--no-attach-accept)\n";
            break;
        }

        // step 15: DRB1 setup, carrying the Attach Accept + Activate Default EPS Bearer Context Request.
        // only the RRC MAC protects this; a real Attach Accept also carries its own NAS MAC
        Msg reconfig = {
            .layer = Layer::RRC,
            .type = MsgType::RRC_CONNECTION_RECONFIG,
            .fields = {
                {"drb", "1"},
                {"esm", "ACTIVATE_DEFAULT_EPS_BEARER_CTX_REQ"},
                {"apn", APN},
                {"ip", *context.ip},
                {"guti", *context.guti}},
            .nas = MsgType::ATTACH_ACC};
        protect(reconfig, *context.as_sec, /*uplink=*/false);

        std::cout << "eNB -> UE:\n"
                  << to_string(reconfig) << "\n";
        downlink.push(std::move(reconfig));
        break;
    }

    case MsgType::RRC_CONNECTION_RECONFIG_COMP:
    {
        if (!context.as_sec || !verify(msg, *context.as_sec, /*uplink=*/true, "eNB"))
        {
            std::cout << "eNB: dropping " << to_string(msg.type) << "\n";
            break;
        }
        std::cout << "eNB: DRB1 established\n";
        break;
    }

    case MsgType::NAS_ATTACH_COMP:
    {
        if (!context.nas_sec || !verify(msg, *context.nas_sec, /*uplink=*/true, "MME"))
        {
            std::cout << "MME: dropping " << to_string(msg.type) << "\n";
            break;
        }
        std::cout << "MME: Attach Complete, UE EMM-REGISTERED (IMSI " << context.imsi.value_or("?") << ", GUTI " << context.guti.value_or("?") << ", IP " << context.ip.value_or("?") << ")\n";
        break;
    }

    case MsgType::NAS_SECURITY_MODE_REJ:
    {
        auto cause_it = msg.fields.find("cause");
        std::cout << "MME: UE rejects the Security Mode Command (cause #" << (cause_it == msg.fields.end() ? "none" : cause_it->second) << "), aborting attach\n";
        // 24.301 only says to abort the procedure; Attach Reject ends the run now instead of after 5 x T3410
        drop_context();
        send_attach_reject();
        break;
    }

    case MsgType::UL_TRANSPORT_BLOCK:
    {
        auto tb_it = msg.fields.find("tb");
        auto tb = tb_it == msg.fields.end() ? std::nullopt : from_hex(tb_it->second);
        if (!tb || tb->size() < 6)
        {
            std::cout << "eNB PHY: missing or malformed transport block, dropping\n";
            break;
        }
        if (crc24a(*tb) != 0)
        {
            std::cout << "eNB PHY: CRC24A fails, HARQ NACK\n";
            break;
        }
        std::cout << "eNB PHY: CRC24A ok, HARQ ACK\n";

        if (((*tb)[0] & 0x1F) != DRB1_LCID)
        {
            std::cout << "eNB MAC: LCID " << ((*tb)[0] & 0x1F) << " has no bearer, dropping\n";
            break;
        }
        Bytes rlc(tb->begin() + 1, tb->end() - 3);
        std::cout << "eNB MAC: LCID " << int(DRB1_LCID) << " -> DRB" << int(DRB1_ID) << "\n";

        std::uint8_t fi = (rlc[0] >> 3) & 0x03;
        std::uint16_t sn = ((rlc[0] & 0x03) << 8) | rlc[1];
        if (sn != context.rlc_rx_sn)
        {
            std::cout << "eNB RLC AM: SN " << sn << ", expected " << context.rlc_rx_sn << ", gap, discarding the partial SDU\n";
            context.rlc_rx_sdu.reset();
        }
        context.rlc_rx_sn = (sn + 1) & 0x3FF;
        if (!(fi & 0b10))
            context.rlc_rx_sdu = Bytes{};
        if (!context.rlc_rx_sdu)
        {
            std::cout << "eNB RLC AM: SN " << sn << " continues an SDU whose start is missing, dropping\n";
            break;
        }
        context.rlc_rx_sdu->insert(context.rlc_rx_sdu->end(), rlc.begin() + 2, rlc.end());
        if (fi & 0b01)
        {
            std::cout << "eNB RLC AM: SN " << sn << ", FI " << std::format("{:02b}", fi) << ", " << context.rlc_rx_sdu->size() << " bytes buffered, waiting for the rest\n";
            break;
        }
        Bytes pdcp = std::move(*context.rlc_rx_sdu);
        context.rlc_rx_sdu.reset();
        std::cout << "eNB RLC AM: SN " << sn << ", FI " << std::format("{:02b}", fi) << ", SDU reassembled, " << pdcp.size() << " bytes\n";

        if (pdcp.size() < 2 || !(pdcp[0] & 0x80) || !context.as_sec)
        {
            std::cout << "eNB PDCP: not a data PDU or no AS security context, dropping\n";
            break;
        }
        std::uint32_t count = ((pdcp[0] & 0x0F) << 8) | pdcp[1];
        if (count < context.drb1_rx_count)
        {
            std::cout << "eNB PDCP: SN " << count << " already received, duplicate, dropping\n";
            break;
        }
        context.drb1_rx_count = count + 1;
        Bytes packet(pdcp.begin() + 2, pdcp.end());
        toy_eea(packet, context.as_sec->k_enc, count, DRB1_ID, /*uplink=*/true);
        if (!ipv4_valid(packet))
        {
            std::cout << "eNB PDCP: SN " << count << " deciphers to garbage (wrong key or COUNT), dropping\n";
            break;
        }
        std::cout << "eNB PDCP: SN " << count << ", deciphered with " << context.as_sec->eea << " (K_UPenc)\n"
                  << "eNB -> SGW: GTP-U over S1-U, " << ipv4_summary(packet) << "\n"
                  << "PGW -> internet: " << ipv4_summary(packet) << "\n";
        break;
    }

    case MsgType::AUTH_FAIL:
    {
        auto cause_it = msg.fields.find("cause");
        // else-if chain: cause_it->second is only read once cause_it is known to be valid
        if (cause_it == msg.fields.end())
        {
            std::cout << "MME: " << to_string(msg.type) << " carries no cause\n";
        }
        else if (cause_it->second == "20")
        {
            std::cout << "MME: UE reports MAC failure (#20): it rejects this network as not knowing K\n";
        }
        else if (cause_it->second == "21")
        {
            // real MME: take AUTS from the message, let the HSS resync its SQN, retry with a new vector
            std::cout << "MME: UE reports synch failure (#21), SQN resynchronisation not modelled\n";
        }
        else
        {
            std::cout << "MME: " << to_string(msg.type) << " with unknown cause \"" << cause_it->second << "\"\n";
        }

        drop_context();
        send_attach_reject();
        break;
    }

    default:
        std::cout << (msg.layer == Layer::NAS ? "MME" : "eNB") << ": unexpected " << to_string(msg.type) << ", dropped\n";
        break;
    }
}
