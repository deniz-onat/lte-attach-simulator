#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using Bytes = std::vector<std::uint8_t>;

constexpr std::uint8_t DRB1_ID = 1;
constexpr std::uint8_t DRB1_LCID = 3;

std::uint16_t inet_checksum(const Bytes &data, std::size_t offset, std::size_t length);
Bytes build_icmp_echo(std::uint16_t id, std::uint16_t seq, const std::string &data);
std::optional<Bytes> build_ipv4(const std::string &src, const std::string &dst, std::uint8_t proto, const Bytes &payload);
bool ipv4_valid(const Bytes &packet);
std::string ipv4_summary(const Bytes &packet);

void toy_eea(Bytes &data, std::size_t k_enc, std::uint32_t count, std::uint8_t bearer, bool uplink);
std::vector<Bytes> segment(const Bytes &sdu, std::size_t max_bytes);
std::uint32_t crc24a(const Bytes &data);

std::string to_hex(const Bytes &data);
std::optional<Bytes> from_hex(const std::string &hex);
