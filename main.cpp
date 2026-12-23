#include "utils/types.hpp"
#include "utils/utils.hpp"
#include "UE/UE.hpp"
#include "Network/Network.hpp"

#include <cstdint>
#include <iostream>
#include <utility>

constexpr std::uint16_t tick = 1;
// safety net: any stall ends instead of hanging. Worst case is 5 attach attempts:
// 5 x T3410 (15 s) + 4 x T3411 (10 s) = 115 s, plus a few ms per signalling exchange.
constexpr int STEP_LIMIT = 120000;
std::uint64_t now_ms = 0;

int main()
{
    std::queue<Msg> uplink, downlink;
    USIM usim = USIM("42", "001010123456789");

    UE ue = UE(std::move(usim), uplink, downlink);
    Network net = Network(uplink, downlink);
    ue.start_random_access();

    int steps = 0;
    while (!ue.attach_failed && ue.ra_state != RaState::FAILED && ue.emm_state != EmmState::REGISTERED)
    {
        if (++steps > STEP_LIMIT)
        {
            std::cout << "main: step limit (" << STEP_LIMIT << ") hit, stopping\n";
            break;
        }
        ue.step(now_ms);
        net.step();
        now_ms += tick;
    }
}
