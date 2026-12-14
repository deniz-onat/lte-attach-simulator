#include "UE.hpp"
#include <utility>


USIM::USIM(std::string k, std::string imsi) : k(std::move(k)), imsi(std::move(imsi)) {}

AuthResult USIM::authenticate(const std::string &rand, const std::string &autn)
{
    return {AuthStatus::MAC_FAILURE, ""};
}

UE::UE(USIM usim, std::queue<Msg> &uplink, std::queue<Msg> &downlink) : usim(std::move(usim)), uplink(uplink), downlink(downlink) {}
