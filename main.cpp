#include "utils/types.hpp"
#include "utils/utils.hpp"
#include "UE/UE.hpp"
#include "Network/Network.hpp"

#include <iostream>

int main()
{
    std::queue<Msg> uplink, downlink;
    USIM usim = USIM("42", "666666666666666");
    
    UE ue = UE(usim, uplink, downlink);
    Network net = Network(uplink, downlink);
    ue.power_on();
    net.step();
    
}