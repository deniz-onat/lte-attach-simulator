#pragma once
#include "../utils/types.hpp"
#include "../utils/utils.hpp"
#include <queue>

class USIM
{
private:
    std::string k;
    int highest_sqn = 0;

public:
    USIM(std::string k, std::string imsi);
    std::string imsi;
    AuthResult authenticate(const std::string &rand, const std::string &autn);
};

class UE
{
public:
    UE(USIM usim, std::queue<Msg> &uplink, std::queue<Msg> &downlink);

    USIM usim;

    RrcState rrc_state = RrcState::IDLE;
    EmmState emm_state = EmmState::DE_REGISTERED;
    RaState ra_state = RaState::IDLE;

    std::optional<int> t3410_deadline_ms; // empty = stopped
    int attach_attempts = 0;
    int ra_attempts = 0;

    std::optional<std::string> ip, guti;
    std::optional<std::uint64_t> ue_id;
    std::optional<std::uint16_t> temp_c_rnti;
    std::optional<std::uint16_t> c_rnti;
    int preamble = 0;

    std::queue<Msg> &uplink;
    std::queue<Msg> &downlink;

    void start_random_access();
    void step();
    void ra_atempt_failed();
};
