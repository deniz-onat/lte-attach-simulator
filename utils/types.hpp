#pragma once

#include <string>
#include <map>
#include <optional>
#include <format>

constexpr int RA_ATTEMPT_LIMIT = 3;

enum class Layer
{
    PHY,
    MAC,
    RRC,
    PDCP,
    NAS
};

enum class MsgType
{
    MSG_1,
    MSG_2,
    RRC_CONNECTION_REQ,
    RRC_CONNECTION_SETUP,
    RRC_CONNECTION_SETUP_COMP,

    ATTACH_REQ,
    ATTACH_ACC,

    AUTH_REQ,
    AUTH_RES,

    NAS_SECURITY_MODE_CMD,
    NAS_SECURITY_MODE_COMP,

    AS_SECURITY_MODE_CMD,
    AS_SECURITY_MODE_COMP,

    RRC_CONNECTION_RECONFIG,
    RRC_CONNECTION_RECONFIG_COMP,

    NAS_ATTACH_COMP
};

enum class RrcState
{
    IDLE,
    CONNECTED
};

enum class EmmState
{
    REGISTERED,
    REGISTERED_INITIATED,
    DE_REGISTERED,
};
enum class RaState
{
    NOT_STARTED,
    WAIT_MSG2,
    WAIT_MSG4,
    FAILED
};

enum class AuthStatus
{
    OK,
    MAC_FAILURE,
    SYNC_FAILURE
};

struct Msg
{
    Layer layer;
    MsgType type;
    std::map<std::string, std::string> fields;
    std::optional<MsgType> nas;
};

struct AuthResult
{
    AuthStatus state;
    std::string res;
};