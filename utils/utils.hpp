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
