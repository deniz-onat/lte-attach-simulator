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
    case MsgType::AUTH_FAIL:
        return "AUTH_FAIL";
    case MsgType::AUTH_REJ:
        return "AUTH_REJ";
    case MsgType::NAS_SECURITY_MODE_CMD:
        return "NAS_SECURITY_MODE_CMD";
    case MsgType::NAS_SECURITY_MODE_COMP:
        return "NAS_SECURITY_MODE_COMP";
    case MsgType::NAS_SECURITY_MODE_REJ:
        return "NAS_SECURITY_MODE_REJ";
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
    case MsgType::ATTACH_REJ:
        return "ATTACH_REJ";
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
    case RaState::IDLE:
        return "IDLE";
    case RaState::WAIT_MSG2:
        return "WAIT_MSG2";
    case RaState::WAIT_MSG4:
        return "WAIT_MSG4";
    case RaState::FAILED:
        return "FAILED";
    }
    return "UNKNOWN";
}

std::string to_string(RrcState state)
{
    switch (state)
    {
    case RrcState::IDLE:
        return "IDLE";
    case RrcState::CONNECTED:
        return "CONNECTED";
    }
    return "UNKNOWN";
}

std::string to_string(EmmState state)
{
    switch (state)
    {
    case EmmState::REGISTERED:
        return "REGISTERED";
    case EmmState::REGISTERED_INITIATED:
        return "REGISTERED_INITIATED";
    case EmmState::DE_REGISTERED:
        return "DE_REGISTERED";
    }
    return "UNKNOWN";
}

// Toy stand-ins for the AKA functions (real LTE uses Milenage f1 for the MAC, f2 for RES).
// - Not cryptographic: std::hash is fast and predictable, anyone can compute or steer it.
// - Only stable within one run of the program: never store these values or compare them
//   across machines. The HSS and the USIM run in the same process, so they agree.
// - "|" separates the inputs so different inputs cannot join into the same string,
//   and the salt ("mac", "res") keeps the two outputs different for the same K and RAND.
std::size_t toy_mac(const std::string &K, std::uint64_t rand, std::uint64_t sqn)
{
    return std::hash<std::string>{}(std::format("{}|{}|{}|mac", K, rand, sqn));
}

std::size_t toy_res(const std::string &K, std::uint64_t rand)
{
    return std::hash<std::string>{}(std::format("{}|{}|res", K, rand));
}

// f3, f4: the cipher and integrity keys from the same AKA run. Never sent; the HSS and
// the USIM each compute them from K and RAND.
std::size_t toy_ck(const std::string &K, std::uint64_t rand)
{
    return std::hash<std::string>{}(std::format("{}|{}|ck", K, rand));
}

std::size_t toy_ik(const std::string &K, std::uint64_t rand)
{
    return std::hash<std::string>{}(std::format("{}|{}|ik", K, rand));
}

// Toy stand-in for the 33.401 KDF (HMAC-SHA-256(key, S)). S names what is derived,
// e.g. "kasme|<sqn>" or later "nas-int|<alg>", so each derived key differs.
std::size_t toy_kdf(const std::string &key, const std::string &s)
{
    return std::hash<std::string>{}(std::format("{}|{}|kdf", key, s));
}

// K_ASME = KDF(CK || IK, S). Shared by the HSS and the phone (ME) so both derive the same key.
// ponytail: real S also has the serving network ID (MCC/MNC) and SQN XOR AK; the sim has
// no PLMN yet, add it to S with SIB1 (SPEC section A).
std::size_t toy_kasme(std::size_t ck, std::size_t ik, std::uint64_t sqn)
{
    return toy_kdf(std::format("{}|{}", ck, ik), std::format("kasme|{}", sqn));
}

// K_NASint = KDF(K_ASME, "nas-int" + algorithm): a new algorithm gives a new key.
std::size_t toy_nas_int_key(std::size_t kasme, const std::string &eia)
{
    return toy_kdf(std::format("{:#x}", kasme), "nas-int|" + eia);
}

// NAS-MAC over the message type and every field except "mac" (so the "count" field is covered:
// a replayed message carries an old COUNT), plus the direction, so an uplink message cannot be
// reflected back down as a valid downlink one. Real EIA1/EIA2 also take the bearer ID.
std::size_t toy_nas_mac(std::size_t k_nas_int, bool uplink, const Msg &msg)
{
    std::string covered = to_string(msg.type);
    for (const auto &[name, value] : msg.fields)
        if (name != "mac")
            covered += std::format("|{}={}", name, value);
    return toy_kdf(std::format("{:#x}", k_nas_int), std::format("nas-mac|{}|{}", uplink ? "ul" : "dl", covered));
}

// Exact token match in a comma list ("EEA0,EEA1,EIA1"), so "" or "EEA" never match.
bool has_alg(const std::string &caps, const std::string &alg)
{
    return ("," + caps + ",").find("," + alg + ",") != std::string::npos;
}
