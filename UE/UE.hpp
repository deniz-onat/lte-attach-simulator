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

    static constexpr int RA_ATTEMPT_LIMIT = 3;      // preambleTransMax (36.331), set low for the sim
    static constexpr int ATTACH_ATTEMPT_LIMIT = 5;  // attach attempt counter limit (24.301)
    static constexpr std::uint64_t T3410_MS = 15000; // attach request sent -> Attach Accept
    static constexpr std::uint64_t T3411_MS = 10000; // wait before retrying a failed attach

    USIM usim;

    RrcState rrc_state = RrcState::IDLE;
    EmmState emm_state = EmmState::DE_REGISTERED;
    RaState ra_state = RaState::IDLE;

    std::optional<std::uint64_t> t3410_deadline_ms; // empty = stopped
    std::optional<std::uint64_t> t3411_deadline_ms; // empty = stopped
    int attach_attempts = 0;
    int ra_attempts = 0;

    std::optional<std::string> ip, guti;
    std::optional<std::uint64_t> ue_id;
    std::optional<std::uint16_t> temp_c_rnti;
    std::optional<std::uint16_t> c_rnti;
    int preamble = 0;
    bool attach_failed = false;

    std::queue<Msg> &uplink;
    std::queue<Msg> &downlink;

    void start_random_access();
    void step(std::uint64_t now_ms);
    void ra_atempt_failed();
    void t3410_expired(std::uint64_t now_ms);
    void t3411_expired();
    void send_attach_req(std::uint64_t now_ms);
};
