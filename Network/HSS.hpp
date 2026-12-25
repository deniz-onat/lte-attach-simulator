#pragma once

#include <string>
#include <iostream>
#include <random>
#include <optional>
#include <unordered_map>

#include "../utils/types.hpp"
#include "../utils/utils.hpp"

struct AuthVector
{
    std::uint64_t rand, sqn;
    std::size_t mac, xres, kasme; // CK and IK stay in the HSS; the MME only gets K_ASME
};

struct Subscriber{
    std::string k;
    std::uint64_t sqn;
};

class Hss
{
public:
    Hss(std::unordered_map<std::string, Subscriber> subscribers, std::mt19937_64::result_type seed);
    std::optional<AuthVector> get_auth_vector(const std::string& imsi);

private:
    std::mt19937_64 rng;
    std::unordered_map<std::string, Subscriber> subscribers; // imsi -> (K, SQN)
};
