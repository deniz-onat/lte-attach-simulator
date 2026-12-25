#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <map>
#include <optional>
#include <format>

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
    AUTH_FAIL,
    AUTH_REJ,

    NAS_SECURITY_MODE_CMD,
    NAS_SECURITY_MODE_COMP,

    AS_SECURITY_MODE_CMD,
    AS_SECURITY_MODE_COMP,

    RRC_CONNECTION_RECONFIG,
    RRC_CONNECTION_RECONFIG_COMP,

    NAS_ATTACH_COMP,
    ATTACH_REJ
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
    IDLE,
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
    std::optional<std::size_t> res, ck, ik; // all set only when state == OK; the phone derives K_ASME from ck, ik
};