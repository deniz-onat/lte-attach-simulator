#pragma once

#include "types.hpp"
#include <cstddef>
#include <cstdint>
#include <format>
#include <functional>
#include <string>

std::string to_string(Layer layer);
std::string to_string(MsgType type);
std::string to_string(const std::map<std::string, std::string> &fields);
std::string to_string(const Msg &msg);
std::string to_string(const RaState ra_state);
std::string to_string(RrcState state);
std::string to_string(EmmState state);
std::size_t toy_mac(const std::string &K, std::uint64_t rand, std::uint64_t sqn);
std::size_t toy_res(const std::string &K, std::uint64_t rand);
std::size_t toy_ck(const std::string &K, std::uint64_t rand);
std::size_t toy_ik(const std::string &K, std::uint64_t rand);
std::size_t toy_kdf(const std::string &key, const std::string &s);
std::size_t toy_kasme(std::size_t ck, std::size_t ik, std::uint64_t sqn);
std::size_t toy_key(std::size_t parent, const std::string &label);
SecurityContext nas_context(std::size_t kasme, const std::string &eea, const std::string &eia);
SecurityContext as_context(std::size_t kenb, const std::string &eea, const std::string &eia);
std::size_t toy_eia_mac(std::size_t k_int, bool uplink, const Msg &msg);
void protect(Msg &msg, SecurityContext &sec, bool uplink);
bool verify(const Msg &msg, SecurityContext &sec, bool uplink, const std::string &who);
bool has_alg(const std::string &caps, const std::string &alg);
