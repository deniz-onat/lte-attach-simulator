#include "Network.hpp"

Network::Network(std::queue<Msg> &uplink, std::queue<Msg> &downlink, Hss hss)
    : uplink(uplink), downlink(downlink), hss(std::move(hss))
{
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
        if(msg.nas != MsgType::ATTACH_REQ){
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
        if(!auth_vector){
            std::cout << "MME: no authentication vector for IMSI " << imsi_it->second << ", rejecting attach (Attach Reject not modelled yet)\n";
            break;
        }

        context.imsi = imsi_it->second;
        context.xres = auth_vector->xres;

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
    default:
        std::cout << (msg.layer == Layer::NAS ? "MME" : "eNB") << ": unexpected " << to_string(msg.type) << ", dropped\n";
        break;
    }
}
