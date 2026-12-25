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

        auto auth_vector = hss.get_auth_vector(imsi_it->second);
        if (!auth_vector)
        {
            std::cout << "MME: no authentication vector for IMSI " << imsi_it->second << ", rejecting attach (Attach Reject not modelled yet)\n";
            break;
        }

        context.imsi = imsi_it->second;
        context.xres = auth_vector->xres;
        context.kasme = auth_vector->kasme;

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
        if(!context.xres){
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

        Msg security_mode_cmd = {
            .layer = Layer::NAS,
            .type = MsgType::NAS_SECURITY_MODE_CMD,
            .fields = {},
            .nas = std::nullopt};

        std::cout << "MME: RES matches XRES, UE authenticated\n";
        std::cout << "MME -> UE:\n" // really carried in S1AP Downlink NAS Transport + RRC DLInformationTransfer
                  << to_string(security_mode_cmd) << "\n";
        downlink.push(std::move(security_mode_cmd));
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
