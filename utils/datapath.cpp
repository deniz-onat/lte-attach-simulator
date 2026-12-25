#include "datapath.hpp"
#include "utils.hpp"

#include <arpa/inet.h>
#include <algorithm>
#include <charconv>
#include <cstring>
#include <format>

// RFC 1071
std::uint16_t inet_checksum(const Bytes &data, std::size_t offset, std::size_t length)
{
    std::uint32_t sum = 0;
    for (std::size_t i = 0; i < length; i += 2)
    {
        std::uint16_t word = data[offset + i] << 8;
        if (i + 1 < length)
            word |= data[offset + i + 1];
        sum += word;
    }
    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);
    return static_cast<std::uint16_t>(~sum);
}

Bytes build_icmp_echo(std::uint16_t id, std::uint16_t seq, const std::string &data)
{
    Bytes icmp = {8, 0, 0, 0,
                  static_cast<std::uint8_t>(id >> 8), static_cast<std::uint8_t>(id),
                  static_cast<std::uint8_t>(seq >> 8), static_cast<std::uint8_t>(seq)};
    icmp.insert(icmp.end(), data.begin(), data.end());
    std::uint16_t checksum = inet_checksum(icmp, 0, icmp.size());
    icmp[2] = checksum >> 8;
    icmp[3] = checksum & 0xFF;
    return icmp;
}

std::optional<Bytes> build_ipv4(const std::string &src, const std::string &dst, std::uint8_t proto, const Bytes &payload)
{
    in_addr src_addr{}, dst_addr{};
    if (inet_pton(AF_INET, src.c_str(), &src_addr) != 1 || inet_pton(AF_INET, dst.c_str(), &dst_addr) != 1)
        return std::nullopt;

    std::uint16_t total = static_cast<std::uint16_t>(20 + payload.size());
    Bytes packet = {0x45, 0,
                    static_cast<std::uint8_t>(total >> 8), static_cast<std::uint8_t>(total),
                    0, 1, 0, 0, // id 1, no fragmentation
                    64, proto, 0, 0};
    packet.resize(20);
    std::memcpy(&packet[12], &src_addr, 4);
    std::memcpy(&packet[16], &dst_addr, 4);
    std::uint16_t checksum = inet_checksum(packet, 0, 20);
    packet[10] = checksum >> 8;
    packet[11] = checksum & 0xFF;

    packet.insert(packet.end(), payload.begin(), payload.end());
    return packet;
}

bool ipv4_valid(const Bytes &packet)
{
    if (packet.size() < 20 || packet[0] != 0x45)
        return false;
    std::size_t total = (packet[2] << 8) | packet[3];
    return total == packet.size() && inet_checksum(packet, 0, 20) == 0;
}

std::string ipv4_summary(const Bytes &packet)
{
    if (packet.size() < 20)
        return "not an IPv4 packet";
    std::string proto = packet[9] == 1 ? "ICMP" : packet[9] == 17 ? "UDP" : packet[9] == 6 ? "TCP" : std::to_string(packet[9]);
    return std::format("{}.{}.{}.{} -> {}.{}.{}.{}, {}, {} bytes",
                       packet[12], packet[13], packet[14], packet[15],
                       packet[16], packet[17], packet[18], packet[19],
                       proto, packet.size());
}

// Stand-in for EEA2 (AES-CTR): XOR with a keystream from K_UPenc, COUNT, BEARER and DIRECTION.
// Applying it twice gives the plaintext back, so the receiver uses the same function.
void toy_eea(Bytes &data, std::size_t k_enc, std::uint32_t count, std::uint8_t bearer, bool uplink)
{
    for (std::size_t block = 0; block * 8 < data.size(); ++block)
    {
        std::size_t keystream = toy_kdf(std::format("{:#x}", k_enc), std::format("eea|{}|{}|{}|{}", count, bearer, uplink ? 0 : 1, block));
        for (std::size_t i = 0; i < 8 && block * 8 + i < data.size(); ++i)
            data[block * 8 + i] ^= static_cast<std::uint8_t>(keystream >> (8 * i));
    }
}

std::vector<Bytes> segment(const Bytes &sdu, std::size_t max_bytes)
{
    std::vector<Bytes> pieces;
    for (std::size_t pos = 0; pos < sdu.size(); pos += max_bytes)
    {
        auto end = sdu.begin() + std::min(pos + max_bytes, sdu.size());
        pieces.emplace_back(sdu.begin() + pos, end);
    }
    return pieces;
}

// 36.212 5.1.1, gCRC24A. With the CRC appended, the CRC over the whole block is 0.
std::uint32_t crc24a(const Bytes &data)
{
    std::uint32_t crc = 0;
    for (std::uint8_t byte : data)
    {
        crc ^= static_cast<std::uint32_t>(byte) << 16;
        for (int bit = 0; bit < 8; ++bit)
        {
            crc <<= 1;
            if (crc & 0x1000000)
                crc ^= 0x1864CFB;
        }
    }
    return crc & 0xFFFFFF;
}

std::string to_hex(const Bytes &data)
{
    std::string hex;
    for (std::uint8_t byte : data)
        hex += std::format("{:02x}", byte);
    return hex;
}

std::optional<Bytes> from_hex(const std::string &hex)
{
    if (hex.size() % 2 != 0)
        return std::nullopt;
    Bytes data(hex.size() / 2);
    for (std::size_t i = 0; i < data.size(); ++i)
    {
        auto [ptr, ec] = std::from_chars(hex.data() + 2 * i, hex.data() + 2 * i + 2, data[i], 16);
        if (ec != std::errc{} || ptr != hex.data() + 2 * i + 2)
            return std::nullopt;
    }
    return data;
}
