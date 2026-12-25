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
    void step();
};
