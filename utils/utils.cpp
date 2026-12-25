#include "utils.hpp"
#include <exception>
#include <iostream>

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
    case MsgType::UL_TRANSPORT_BLOCK:
        return "UL_TRANSPORT_BLOCK";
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

// Child key = KDF(parent, label). The label names the key and its algorithm, so a new
// algorithm gives a new key: K_NASint = KDF(K_ASME, "nas-int|EIA2"), K_eNB = KDF(K_ASME, "kenb|<count>").
std::size_t toy_key(std::size_t parent, const std::string &label)
{
    return toy_kdf(std::format("{:#x}", parent), label);
}

SecurityContext nas_context(std::size_t kasme, const std::string &eea, const std::string &eia)
{
    return {.eea = eea, .eia = eia, .k_int = toy_key(kasme, "nas-int|" + eia), .k_enc = toy_key(kasme, "nas-enc|" + eea)};
}

SecurityContext as_context(std::size_t kenb, const std::string &eea, const std::string &eia)
{
    return {.eea = eea, .eia = eia, .k_int = toy_key(kenb, "rrc-int|" + eia), .k_enc = toy_key(kenb, "up-enc|" + eea)};
}

// Integrity MAC (stand-in for EIA1/EIA2, used for NAS and RRC alike) over the message type and
// every field except "mac" (so "count" is covered: a replayed message carries an old COUNT),
// plus the direction, so an uplink message cannot be reflected back down. Real EIA also takes
// the bearer ID.
std::size_t toy_eia_mac(std::size_t k_int, bool uplink, const Msg &msg)
{
    std::string covered = to_string(msg.type);
    for (const auto &[name, value] : msg.fields)
        if (name != "mac")
            covered += std::format("|{}={}", name, value);
    return toy_kdf(std::format("{:#x}", k_int), std::format("mac|{}|{}", uplink ? "ul" : "dl", covered));
}

// Sender side: stamp the next COUNT and the MAC.
// ponytail: integrity only; ciphering is shown once, in PDCP (SPEC section F).
void protect(Msg &msg, SecurityContext &sec, bool uplink)
{
    std::uint32_t &count = uplink ? sec.ul_count : sec.dl_count;
    msg.fields["count"] = std::to_string(count++);
    msg.fields["mac"] = std::format("{:#018x}", toy_eia_mac(sec.k_int, uplink, msg));
}

// Receiver side: COUNT must not be older than expected (replay), MAC must match. On success the
// expected COUNT moves past this message. Logs why it failed; the caller decides what to do.
bool verify(const Msg &msg, SecurityContext &sec, bool uplink, const std::string &who)
{
    auto count_it = msg.fields.find("count");
    auto mac_it = msg.fields.find("mac");
    if (count_it == msg.fields.end() || mac_it == msg.fields.end())
    {
        std::cout << who << ": " << to_string(msg.type) << " is not protected (no count or mac)\n";
        return false;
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
        std::cout << who << ": unparseable " << to_string(msg.type) << " (count \"" << count_it->second << "\", mac \"" << mac_it->second << "\": " << e.what() << ")\n";
        return false;
    }

    std::uint32_t &expected = uplink ? sec.ul_count : sec.dl_count;
    if (count < expected)
    {
        std::cout << who << ": " << to_string(msg.type) << " has old COUNT " << count << " (expected >= " << expected << "), replay\n";
        return false;
    }
    if (toy_eia_mac(sec.k_int, uplink, msg) != mac)
    {
        std::cout << who << ": " << to_string(msg.type) << " fails the integrity check\n";
        return false;
    }
    expected = count + 1;
    return true;
}

// Exact token match in a comma list ("EEA0,EEA1,EIA1"), so "" or "EEA" never match.
bool has_alg(const std::string &caps, const std::string &alg)
{
    return ("," + caps + ",").find("," + alg + ",") != std::string::npos;
}
