#include "Network.hpp"

Network::Network(std::queue<Msg> &uplink, std::queue<Msg> &downlink)
    : uplink(uplink), downlink(downlink)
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
        break;
    }

    case MsgType::RRC_CONNECTION_SETUP_COMP:
    {
        break;
    }
    default:
        std::cout << "eNB: unexpected " << to_string(msg.type) << ", dropped\n";
        break;
    }
}