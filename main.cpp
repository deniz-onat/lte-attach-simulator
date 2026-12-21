#include "utils/types.hpp"
#include "utils/utils.hpp"
#include "UE/UE.hpp"
#include "Network/Network.hpp"

#include <cstdint>
#include <iostream>
#include <utility>

constexpr int RA_ATTEMPT_LIMIT = 3;
constexpr std::uint16_t tick = 1;
constexpr int STEP_LIMIT = 1000; // safety net: any stall ends instead of hanging
std::uint64_t now_ms = 0;

int main()
{
    std::queue<Msg> uplink, downlink;
    USIM usim = USIM("42", "001010123456789");

    UE ue = UE(std::move(usim), uplink, downlink);
    Network net = Network(uplink, downlink);
    ue.power_on();

    int steps = 0;
    while (ue.ra_attempts < RA_ATTEMPT_LIMIT && ue.rrc_state == RrcState::IDLE)
    {
        if (++steps > STEP_LIMIT)
        {
            std::cout << "main: step limit (" << STEP_LIMIT << ") hit, stopping\n";
            break;
        }
        ue.step();
        net.step();
        now_ms += tick;
    }
}