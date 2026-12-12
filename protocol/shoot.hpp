#pragma once
#include "ack.hpp"

namespace latency {

struct Shoot { std::uint16_t sequence; std::uint8_t weapon; };

inline std::vector<std::uint8_t> SerializeShoot(Shoot command) {
    std::vector<std::uint8_t> packet{static_cast<std::uint8_t>(PacketType::Shoot)};
    WriteU16(packet, command.sequence);
    WriteU16(packet, 1);
    WriteU16(packet, reliableProtocolVersion);
    packet.push_back(1); // requiresAck
    packet.push_back(command.weapon);
    return packet;
}

inline std::optional<Shoot> ParseShoot(const std::vector<std::uint8_t>& packet) {
    if (packet.size() != 9 || packet[0] != static_cast<std::uint8_t>(PacketType::Shoot))
        return std::nullopt;
    std::size_t offset = 1;
    const auto sequence = ReadU16(packet, offset);
    const auto size = ReadU16(packet, offset);
    const auto version = ReadU16(packet, offset);
    if (!sequence || size != 1 || version != reliableProtocolVersion || packet[7] != 1)
        return std::nullopt;
    return Shoot{*sequence, packet[8]};
}
}
