#pragma once
#include "../utils/types.hpp"
#include <queue>

enum class MACRandomAccState{
    BOOTING,            // send Msg1
    WAIT,               //wait for Msg2 & RRCConnectionSetup
    RRC_CONNECTION_REQ, //send Msg3
    RETRY               // start over
};

class USIM
{

private:
    std::string k;
    int highest_sqn = 0;

public:
    USIM(std::string k, std::string imsi);
    std::string imsi;
    AuthResult authenticate(const std::string& rand, const std::string& autn);
};


class UE
{
public:
    UE(USIM usim, std::queue<Msg>& uplink, std::queue<Msg>& downlink);

    USIM usim;
    RrcState rrc_state = RrcState::IDLE;
    EmmState emm_state = EmmState::DE_REGISTERED;
    MACRandomAccState mac_random_access_state = MACRandomAccState::BOOTING;
    std::optional<int> t3410_deadline_ms; // empty = stopped
    int attach_attempts = 0;
    std::optional<std::string> ip, guti;

    std::queue<Msg>& uplink;
    std::queue<Msg>& downlink;

};
