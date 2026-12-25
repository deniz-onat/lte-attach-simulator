#pragma once

#include <queue>
#include <string>
#include <iostream>
#include <cstdint>

#include "../utils/types.hpp"
#include "../utils/utils.hpp"
#include "HSS.hpp"

struct UeContext
{
    std::uint16_t temp_c_rnti;
    std::optional<std::string> ue_id;
    std::optional<std::string> imsi;
    std::optional<std::size_t> xres;
    std::optional<std::size_t> kasme;
    std::optional<std::string> ue_caps;  // as received in the Attach Request, replayed in the Security Mode Command
    std::optional<NasSecurity> nas_sec; // set when the Security Mode Command is sent
};

class Network
{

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
    bool bidding_down = false; // fault case: an attacker strips the strong algorithms from the unprotected Attach Request
    void step();
};
