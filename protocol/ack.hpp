#pragma once
#include "ping.hpp"

namespace latency {

inline constexpr std::uint16_t reliableProtocolVersion = 2;

inline std::vector<std::uint8_t> SerializeAck(std::uint16_t acknowledgedSequence) {
    std::vector<std::uint8_t> packet;
    packet.push_back(static_cast<std::uint8_t>(PacketType::Ack));
    WriteU16(packet, acknowledgedSequence); 
    WriteU16(packet, 2);                   
    WriteU16(packet, reliableProtocolVersion);
    packet.push_back(0);                    
    WriteU16(packet, acknowledgedSequence); 
    return packet;
}

inline std::optional<std::uint16_t> ParseAck(const std::vector<std::uint8_t>& packet) {
    if (packet.size() != 10 || packet[0] != static_cast<std::uint8_t>(PacketType::Ack)) {
        return std::nullopt;
    }
    std::size_t offset = 1;
    const auto sequence = ReadU16(packet, offset);
    const auto payloadSize = ReadU16(packet, offset);
    const auto version = ReadU16(packet, offset);
    if (payloadSize != 2 || version != reliableProtocolVersion || packet[offset] != 0) {
        return std::nullopt;
    }
    ++offset;
    const auto acknowledged = ReadU16(packet, offset);
    if (!sequence || !acknowledged || *sequence != *acknowledged) {
        return std::nullopt;
    }
    return acknowledged;
}

} // namespace latency
