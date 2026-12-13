#pragma once
#include "ping.hpp"

namespace latency {

struct Pong {
    std::uint16_t sequenceNumber;
    std::uint64_t clientSendTimeUs;
    std::uint64_t serverReceiveTimeUs;
    std::uint64_t serverSendTimeUs;
};

inline std::vector<std::uint8_t> SerializePong(
    const Ping& ping,
    std::uint64_t serverReceiveTimeUs,
    std::uint64_t serverSendTimeUs
) {
    std::vector<std::uint8_t> packet;
    packet.push_back(static_cast<std::uint8_t>(PacketType::Pong));
    WriteU16(packet, ping.sequenceNumber);
    WriteU16(packet, 24);
    WriteU16(packet, protocolVersion);
    packet.push_back(0); // PONG does not request an ACK.
    WriteU64(packet, ping.clientSendTimeUs);
    WriteU64(packet, serverReceiveTimeUs);
    WriteU64(packet, serverSendTimeUs);
    return packet;
}

inline std::optional<Pong> ParsePong(const std::vector<std::uint8_t>& packet) {
    if (packet.size() != 32 || packet[0] != static_cast<std::uint8_t>(PacketType::Pong)) {
        return std::nullopt;
    }

    std::size_t offset = 1;
    const auto sequence = ReadU16(packet, offset);
    const auto size = ReadU16(packet, offset);
    const auto version = ReadU16(packet, offset);
    if (!sequence || size != 24 || version != protocolVersion || packet[offset] != 0) {
        return std::nullopt;
    }

    ++offset;
    const auto clientSent = ReadU64(packet, offset);
    const auto serverReceived = ReadU64(packet, offset);
    const auto serverSent = ReadU64(packet, offset);
    if (!clientSent || !serverReceived || !serverSent) {
        return std::nullopt;
    }
    return Pong{*sequence, *clientSent, *serverReceived, *serverSent};
}
}
