#include "UE.hpp"
#include <utility>
#include <iostream>


USIM::USIM(std::string k, std::string imsi) : k(std::move(k)), imsi(std::move(imsi)) {}

AuthResult USIM::authenticate(const std::string &rand, const std::string &autn)
{
    return {AuthStatus::MAC_FAILURE, ""};
}

UE::UE(USIM usim, std::queue<Msg> &uplink, std::queue<Msg> &downlink) : usim(std::move(usim)), uplink(uplink), downlink(downlink) {}


void UE::power_on(){

    // build msg1
    if(ra_state != RaState::NOT_STARTED) return;

    Msg msg1 = {Layer::MAC, MsgType::MSG_1,{{"preamble", "42"}}, std::nullopt};

    std::cout<<"UE -> eNB:\n"<<to_string(msg1)<<"\n";
    uplink.push(std::move(msg1));
    ra_attempts++;
    ra_state = RaState::WAIT_MSG2;
}