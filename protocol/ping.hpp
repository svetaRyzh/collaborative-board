#pragma once
#include "byte_io.hpp"

namespace latency{
    enum class PacketType: std::uint8_t {
        Movement = 1,
        Shoot = 2,
        Ping = 3,
        Pong = 4
    };
    constexpr std::uint16_t protocolVersion = 1;

    inline std::vector<std::uint8_t> SerializePing(
        std::uint16_t sequenceNumber,
        std::uint64_t clientSendTimeUs
    ){
        std::vector<std::uint8_t> packet;

        packet.push_back(static_cast<std::uint8_t>(PacketType::Ping));
        WriteU16(packet, sequenceNumber);
        WriteU16(packet, 8);
        WriteU16(packet, protocolVersion);
        WriteU64(packet, clientSendTimeUs);

        return packet;
    }
}

