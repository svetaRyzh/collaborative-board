#pragma once
#include "byte_io.hpp"

namespace latency{
    enum class PacketType: std::uint8_t {
        Movement = 1,
        Shoot = 2,
        Ping = 3,
        Pong = 4,
        Ack = 5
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

    struct Ping {
        std::uint16_t sequenceNumber;
        std::uint64_t clientSendTimeUs;
    };
    inline std::optional<Ping> ParsePing(const std::vector<std::uint8_t>& packet){
        if (packet.size() != 15){
            return std::nullopt;
        }
        if (packet[0] != static_cast<std::uint8_t>(PacketType::Ping)){
            return std::nullopt;
        }

        std::size_t offset = 1;
        const auto sequence = ReadU16(packet, offset);
        const auto payloadSize = ReadU16(packet, offset);
        const auto version = ReadU16(packet, offset);

        if (!sequence || payloadSize != 8 || version != protocolVersion){
            return std::nullopt;
        }
        const auto sentTime = ReadU64(packet, offset);
        if (!sentTime){
            return std::nullopt;
        }

        return Ping{sequence.value(), sentTime.value()};
    }
}

