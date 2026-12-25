#pragma once

#include <string>
#include <iostream>
#include "../utils/types.hpp"
#include "../utils/utils.hpp"

class USIM
{
private:
    std::string k;
    std::uint64_t highest_sqn = 0;

public:
    USIM(std::string k, std::string imsi);
    std::string imsi;
    // AUTN = SQN + MAC here (real AUTN also has AMF, and the SQN is hidden by XOR with AK)
    AuthResult authenticate(std::uint64_t rand, std::uint64_t sqn, std::size_t mac);
};
