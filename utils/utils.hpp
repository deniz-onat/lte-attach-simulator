#pragma once

#include "types.hpp"
#include "../UE/UE.hpp" 
#include <string>
#include <format>

std::string to_string(Layer layer);
std::string to_string(MsgType type);
std::string to_string(const std::map<std::string, std::string>& fields);
std::string to_string(const Msg& msg);
std::string to_string(const RaState& ra_state);
