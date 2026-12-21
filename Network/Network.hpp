#pragma once

#include <queue>
#include <string>
#include <iostream>
#include <cstdint>

#include "../utils/types.hpp"
#include "../utils/utils.hpp"

struct UeContext
{
    std::uint16_t temp_c_rnti;
    std::optional<std::uint64_t> ue_id;
};

class Network
{
public:
    Network(std::queue<Msg> &uplink, std::queue<Msg> &downlink);
    std::queue<Msg> &uplink;
    std::queue<Msg> &downlink;
    UeContext context;

    void step();
};