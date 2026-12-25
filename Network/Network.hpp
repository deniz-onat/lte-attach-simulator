#pragma once

#include <queue>
#include <string>
#include <iostream>
#include <cstdint>

#include "../utils/types.hpp"
#include "../utils/utils.hpp"
#include "../utils/datapath.hpp"
#include "HSS.hpp"

struct UeContext
{
    std::uint16_t temp_c_rnti;
    std::optional<std::string> ue_id;
    std::optional<std::string> imsi;
    std::optional<std::size_t> xres;
    std::optional<std::size_t> kasme;
    std::optional<std::string> ue_caps;  // as received in the Attach Request, replayed in the Security Mode Command
    std::optional<SecurityContext> nas_sec; // set when the NAS Security Mode Command is sent
    std::optional<std::size_t> kenb;         // MME derives it, hands it to the eNB (Initial Context Setup)
    std::optional<SecurityContext> as_sec;  // eNB side, set when the AS Security Mode Command is sent
    std::optional<std::string> ip, guti;
    std::uint16_t rlc_rx_sn = 0;
    std::optional<Bytes> rlc_rx_sdu; // empty while waiting for the first segment of an SDU
    std::uint32_t drb1_rx_count = 0;
};

class Network
{
    // one UE only, so fixed IP, GUTI and APN (a real PGW assigns the IP from a pool)
    static constexpr const char *APN = "internet";
    static constexpr const char *UE_IP = "10.45.0.2";
    static constexpr const char *GUTI = "001-01-8001-01-c0ffee01"; // MCC-MNC-MMEGI-MMEC-M-TMSI

private:
    UeContext context;
    std::queue<Msg> &uplink;
    std::queue<Msg> &downlink;
    Hss hss;

    void send_attach_reject();
    void send_auth_reject();
    void drop_context();

public:
    Network(std::queue<Msg> &uplink, std::queue<Msg> &downlink, Hss hss);
    bool bidding_down = false;     // an attacker strips the strong algorithms from the unprotected Attach Request
    bool msg4_lost = false;        // Msg4 (RRC Connection Setup) never reaches the UE
    bool no_attach_accept = false; // the RRC Reconfiguration with the Attach Accept is never sent
    void step();
};
