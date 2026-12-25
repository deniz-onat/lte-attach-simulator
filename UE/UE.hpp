#pragma once
#include "../utils/types.hpp"
#include "../utils/utils.hpp"
#include "../utils/datapath.hpp"
#include "USIM.hpp"
#include <queue>


class UE
{
public:
    UE(USIM usim, std::queue<Msg> &uplink, std::queue<Msg> &downlink);

    static constexpr int RA_ATTEMPT_LIMIT = 3;      // preambleTransMax (36.331), set low for the sim
    static constexpr int ATTACH_ATTEMPT_LIMIT = 5;  // attach attempt counter limit (24.301)
    static constexpr std::uint64_t T3410_MS = 15000; // attach request sent -> Attach Accept
    static constexpr std::uint64_t T3411_MS = 10000; // wait before retrying a failed attach
    static constexpr std::uint64_t CONTENTION_RESOLUTION_MS = 64; // mac-ContentionResolutionTimer, sf64 (36.321)
    // UE security capabilities, sent unprotected in the Attach Request (real UE: a bitmap in the
    // UE network capability IE). EEA0/EIA0 = null, EEA1/EIA1 = SNOW 3G, EEA2/EIA2 = AES.
    static constexpr std::size_t UL_TB_BYTES = 24; // uplink grant per TTI for the data
    static constexpr const char *UE_CAPS = "EEA0,EEA1,EEA2,EIA1,EIA2";

    USIM usim;

    RrcState rrc_state = RrcState::IDLE;
    EmmState emm_state = EmmState::DE_REGISTERED;
    RaState ra_state = RaState::IDLE;

    std::optional<std::uint64_t> t3410_deadline_ms; // empty = stopped
    std::optional<std::uint64_t> t3411_deadline_ms; // empty = stopped
    std::optional<std::uint64_t> contention_deadline_ms; // runs from Msg3 until Msg4
    int attach_attempts = 0;
    int ra_attempts = 0;

    std::optional<std::string> ip, guti;
    std::optional<std::uint64_t> ue_id;
    std::optional<std::uint16_t> temp_c_rnti;
    std::optional<std::uint16_t> c_rnti;
    std::optional<std::size_t> kasme;
    std::optional<std::size_t> kenb;         // derived when the NAS Security Mode Complete is sent
    std::optional<SecurityContext> nas_sec; // set once the NAS Security Mode Command is accepted
    std::optional<SecurityContext> as_sec;  // set once the AS Security Mode Command is accepted
    std::uint32_t drb1_ul_count = 0; // PDCP COUNT, HFN = 0 here
    std::uint16_t rlc_ul_sn = 0;
    int preamble = 0;
    bool attach_failed = false;
    bool impostor = false; // fault case 1: knows the IMSI but not K, so it skips the USIM and guesses RES

    std::queue<Msg> &uplink;
    std::queue<Msg> &downlink;

    void start_random_access();
    void step(std::uint64_t now_ms);
    void ra_atempt_failed();
    void t3410_expired(std::uint64_t now_ms);
    void t3411_expired();
    void send_attach_req(std::uint64_t now_ms);
    void abort_attach();
    void send_ip_packet(std::uint64_t now_ms);
};
