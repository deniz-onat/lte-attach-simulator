#include "USIM.hpp"

USIM::USIM(std::string k, std::string imsi) : k(std::move(k)), imsi(std::move(imsi)) {}

AuthResult USIM::authenticate(std::uint64_t rand, std::uint64_t sqn, std::size_t mac)
{
    if(toy_mac(k, rand, sqn) != mac){
        return {AuthStatus::MAC_FAILURE, std::nullopt, std::nullopt, std::nullopt};
    }
    if(highest_sqn>=sqn){
        return {AuthStatus::SYNC_FAILURE, std::nullopt, std::nullopt, std::nullopt};
    }
    highest_sqn=sqn;
    return {AuthStatus::OK, toy_res(k, rand), toy_ck(k, rand), toy_ik(k, rand)};
}