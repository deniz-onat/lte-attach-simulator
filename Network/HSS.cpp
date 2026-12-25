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
    const std::string &k = it->second.k;
    std::uint64_t sqn = it->second.sqn;

    AuthVector auth_vector = {
        .rand = rand,
        .sqn = sqn,
        .mac = toy_mac(k, rand, sqn),
        .xres = toy_res(k, rand),
        .kasme = toy_kasme(toy_ck(k, rand), toy_ik(k, rand), sqn),
    };

    return auth_vector;
}
