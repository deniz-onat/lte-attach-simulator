#include "HSS.hpp"

Hss::Hss(std::unordered_map<std::string, Subscriber> subscribers, std::mt19937_64::result_type seed) : rng(seed), subscribers(std::move(subscribers))
{
}

std::optional<AuthVector> Hss::get_auth_vector(const std::string &imsi)
{
    auto it = subscribers.find(imsi);
    if (it == subscribers.end())
    {
        std::cout << "HSS: IMSI: " << imsi << " not found, rejecting\n";
        return std::nullopt;
    }

    std::uint64_t rand = rng();

    it->second.sqn++;

    AuthVector auth_vector = {
        .rand = rand,
        .sqn = it->second.sqn,
        .mac = toy_mac(it->second.k, rand, it->second.sqn),
        .xres = toy_res(it->second.k, rand),
    };

    return auth_vector;
}
