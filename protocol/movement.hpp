#pragma once
#include "ping.hpp"
#include "../pr1/protocol.hpp"

namespace latency {

struct Movement {
    std::uint16_t sequence;
    float x, y, z;
};

inline std::vector<std::uint8_t> SerializeMovement(const Movement& move) {
    std::vector<std::uint8_t> packet;
    packet.push_back(static_cast<std::uint8_t>(PacketType::Movement));
    WriteU16(packet, move.sequence);
    WriteU16(packet, 12);
    WriteU16(packet, protocolVersion);
    packet.push_back(0);
    packet.resize(20);
    auto* coordinates = reinterpret_cast<char*>(packet.data() + 8);
    writeCoordinate(coordinates, move.x);
    writeCoordinate(coordinates + 4, move.y);
    writeCoordinate(coordinates + 8, move.z);
    return packet;
}

inline std::optional<Movement> ParseMovement(const std::vector<std::uint8_t>& packet) {
    if (packet.size() != 20 || packet[0] != static_cast<std::uint8_t>(PacketType::Movement)) {
        return std::nullopt;
    }
    std::size_t offset = 1;
    const auto sequence = ReadU16(packet, offset);
    const auto size = ReadU16(packet, offset);
    const auto version = ReadU16(packet, offset);
    if (!sequence || size != 12 || version != protocolVersion || packet[offset] != 0) {
        return std::nullopt;
    }
    const auto* coordinates = reinterpret_cast<const char*>(packet.data() + offset + 1);
    return Movement{*sequence, readCoordinate(coordinates), readCoordinate(coordinates + 4),
                    readCoordinate(coordinates + 8)};
}

}
