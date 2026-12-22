#include "utils.hpp"

std::string to_string(Layer layer)
{
    switch (layer)
    {
    case Layer::PHY:
        return "PHY";
    case Layer::MAC:
        return "MAC";
    case Layer::RRC:
        return "RRC";
    case Layer::PDCP:
        return "PDCP";
    case Layer::NAS:
        return "NAS";
    }
    return "UNKNOWN";
}

std::string to_string(MsgType type)
{
    switch (type)
    {
    case MsgType::MSG_1:
        return "MSG_1";
    case MsgType::MSG_2:
        return "MSG_2";
    case MsgType::RRC_CONNECTION_REQ:
        return "RRC_CONNECTION_REQ";
    case MsgType::RRC_CONNECTION_SETUP:
        return "RRC_CONNECTION_SETUP";
    case MsgType::RRC_CONNECTION_SETUP_COMP:
        return "RRC_CONNECTION_SETUP_COMP";
    case MsgType::ATTACH_REQ:
        return "ATTACH_REQ";
    case MsgType::ATTACH_ACC:
        return "ATTACH_ACC";
    case MsgType::AUTH_REQ:
        return "AUTH_REQ";
    case MsgType::AUTH_RES:
        return "AUTH_RES";
    case MsgType::NAS_SECURITY_MODE_CMD:
        return "NAS_SECURITY_MODE_CMD";
    case MsgType::NAS_SECURITY_MODE_COMP:
        return "NAS_SECURITY_MODE_COMP";
    case MsgType::AS_SECURITY_MODE_CMD:
        return "AS_SECURITY_MODE_CMD";
    case MsgType::AS_SECURITY_MODE_COMP:
        return "AS_SECURITY_MODE_COMP";
    case MsgType::RRC_CONNECTION_RECONFIG:
        return "RRC_CONNECTION_RECONFIG";
    case MsgType::RRC_CONNECTION_RECONFIG_COMP:
        return "RRC_CONNECTION_RECONFIG_COMP";
    case MsgType::NAS_ATTACH_COMP:
        return "NAS_ATTACH_COMP";
    }
    // No default above, so -Wswitch flags any MsgType added later without a
    // case.
    return "UNKNOWN";
}

std::string to_string(const std::map<std::string, std::string> &fields)
{
    std::string str;
    for (const auto &field : fields)
    {
        str.append(std::format("{}: {}\n", field.first, field.second));
    }
    return str;
}

std::string to_string(const Msg &msg)
{
    std::string str;

    str = str + std::format("Layer: {}\n", to_string(msg.layer));
    str = str + std::format("Type: {}\n", to_string(msg.type));
    if (msg.nas)
        str = str + std::format("NAS: {}\n", to_string(*msg.nas));
    str = str + to_string(msg.fields);

    return str;
}

std::string to_string(const RaState ra_state)
{
    switch (ra_state)
    {
    case RaState::NOT_STARTED:
        return "NOT_STARTED";
    case RaState::WAIT_MSG2:
        return "WAIT_MSG2";
    case RaState::WAIT_MSG4:
        return "WAIT_MSG4";
    case RaState::FAILED:
        return "FAILED";
    }
    return "UNKNOWN";
}