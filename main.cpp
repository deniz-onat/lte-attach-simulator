#include "utils/types.hpp"
#include "utils/utils.hpp"
#include "UE/UE.hpp"
#include "Network/Network.hpp"

#include <cstdint>
#include <iostream>
#include <utility>
#include <string>
#include <string_view>
#include <unordered_map>

constexpr std::uint16_t tick = 1;
// safety net: any stall ends instead of hanging. Worst case is 5 attach attempts:
// 5 x T3410 (15 s) + 4 x T3411 (10 s) = 115 s, plus a few ms per signalling exchange.
constexpr int STEP_LIMIT = 120000;
std::uint64_t now_ms = 0;

int main(int argc, char *argv[])
{
    // one flag per SPEC fault case
    bool impostor = false, bidding_down = false, fake_network = false, msg4_lost = false, no_attach_accept = false;
    for (int i = 1; i < argc; ++i)
    {
        std::string_view arg = argv[i];
        if (arg == "--impostor")
            impostor = true;
        else if (arg == "--bidding-down")
            bidding_down = true;
        else if (arg == "--fake-network")
            fake_network = true;
        else if (arg == "--msg4-lost")
            msg4_lost = true;
        else if (arg == "--no-attach-accept")
            no_attach_accept = true;
        else
        {
            std::cerr << "unknown flag " << arg << "\nusage: sim [--impostor] [--bidding-down] [--fake-network] [--msg4-lost] [--no-attach-accept]\n";
            return 1;
        }
    }

    std::queue<Msg> uplink, downlink;
    std::string k = "42";
    std::string imsi = "001010123456789";

    
    // a fake network does not know the subscriber's K
    Subscriber sub = {
        .k = fake_network ? "13" : k,
        .sqn = 0,
    };
    
    std::unordered_map<std::string, Subscriber> subscribers = {
        {imsi, sub},
    };
    
    Hss hss = Hss(std::move(subscribers), 42);
    USIM usim = USIM(k, imsi);
    UE ue = UE(std::move(usim), uplink, downlink);
    ue.impostor = impostor;
    Network net = Network(uplink, downlink, std::move(hss));
    net.bidding_down = bidding_down;
    net.msg4_lost = msg4_lost;
    net.no_attach_accept = no_attach_accept;
    ue.start_random_access();

    int steps = 0;
    // REGISTERED alone is not the end: the network still has to read the UE's last messages
    while (!ue.attach_failed && ue.ra_state != RaState::FAILED &&
           !(ue.emm_state == EmmState::REGISTERED && uplink.empty() && downlink.empty()))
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

    if (ue.emm_state == EmmState::REGISTERED)
    {
        ue.send_ip_packet(now_ms);
        while (!uplink.empty())
            net.step();
    }
}
