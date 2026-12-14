#include "utils/types.hpp"
#include "utils/utils.hpp"

#include <iostream>

int main()
{
    // RRC message carrying a NAS Attach Request; the IMSI is a NAS field.
    // 001/01 is the reserved test network (MCC 001, MNC 01).
    Msg msg{
        Layer::RRC,
        MsgType::RRC_CONNECTION_SETUP_COMP,
        {{"imsi", "001010123456789"}},
        MsgType::ATTACH_REQ,
    };

    std::cout << to_string(msg);
    return 0;
}