#pragma once

#include "../protocol/byte_io.hpp"

#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace board {

inline constexpr std::uint16_t kProtocolVersion = 3;
inline constexpr std::uint16_t kDefaultPort = 54010;
inline constexpr std::size_t kHeaderSize = 8;
inline constexpr std::size_t kMaxPointsPerChunk = 80;

enum class PacketType : std::uint8_t {
    Join = 1,
    Welcome = 2,
    Stroke = 3,
    Undo = 4,
    Ack = 5
};

struct Point {
    std::uint16_t x = 0;
    std::uint16_t y = 0;
};

struct Header {
    PacketType type = PacketType::Join;
    std::uint16_t sequence = 0;
    std::uint16_t payloadSize = 0;
    std::uint8_t requiresAck = 0;
};

struct StrokeChunk {
    std::uint16_t sequence = 0;
    std::uint8_t requiresAck = 1;
    std::uint32_t strokeId = 0;
    std::uint16_t author = 0;
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;
    std::uint8_t thickness = 2;
    std::vector<Point> points;
};

struct Welcome {
    std::uint16_t clientId = 0;
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;
};

inline void WriteU32(std::vector<std::uint8_t>& buffer, std::uint32_t value) {
    buffer.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFF));
    buffer.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFF));
    buffer.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
    buffer.push_back(static_cast<std::uint8_t>(value & 0xFF));
}

inline std::optional<std::uint32_t> ReadU32(
    const std::vector<std::uint8_t>& buffer,
    std::size_t& offset
) {
    if (offset > buffer.size() || buffer.size() - offset < 4) {
        return std::nullopt;
    }
    std::uint32_t value = 0;
    for (std::size_t index = 0; index < 4; ++index) {
        value = (value << 8) | buffer[offset + index];
    }
    offset += 4;
    return value;
}

inline void WriteHeader(
    std::vector<std::uint8_t>& packet,
    PacketType type,
    std::uint16_t sequence,
    std::uint16_t payloadSize,
    std::uint8_t requiresAck
) {
    packet.push_back(static_cast<std::uint8_t>(type));
    WriteU16(packet, sequence);
    WriteU16(packet, payloadSize);
    WriteU16(packet, kProtocolVersion);
    packet.push_back(requiresAck);
}

inline std::optional<Header> ReadHeader(
    const std::vector<std::uint8_t>& packet,
    std::size_t& offset
) {
    if (packet.size() < kHeaderSize) {
        return std::nullopt;
    }
    Header header;
    header.type = static_cast<PacketType>(packet[0]);
    offset = 1;
    const auto sequence = ReadU16(packet, offset);
    const auto payloadSize = ReadU16(packet, offset);
    const auto version = ReadU16(packet, offset);
    if (!sequence || !payloadSize || !version || *version != kProtocolVersion) {
        return std::nullopt;
    }
    if (packet.size() != kHeaderSize + *payloadSize) {
        return std::nullopt;
    }
    header.sequence = *sequence;
    header.payloadSize = *payloadSize;
    header.requiresAck = packet[offset];
    ++offset;
    return header;
}

inline std::vector<std::uint8_t> SerializeJoin(std::uint16_t sequence) {
    std::vector<std::uint8_t> packet;
    WriteHeader(packet, PacketType::Join, sequence, 0, 0);
    return packet;
}

inline std::vector<std::uint8_t> SerializeWelcome(
    std::uint16_t sequence,
    std::uint16_t clientId,
    std::uint8_t red,
    std::uint8_t green,
    std::uint8_t blue
) {
    std::vector<std::uint8_t> packet;
    WriteHeader(packet, PacketType::Welcome, sequence, 5, 0);
    WriteU16(packet, clientId);
    packet.push_back(red);
    packet.push_back(green);
    packet.push_back(blue);
    return packet;
}

inline std::optional<Welcome> ParseWelcome(const std::vector<std::uint8_t>& packet) {
    std::size_t offset = 0;
    const auto header = ReadHeader(packet, offset);
    if (!header || header->type != PacketType::Welcome || header->payloadSize != 5) {
        return std::nullopt;
    }
    const auto clientId = ReadU16(packet, offset);
    if (!clientId || *clientId == 0) {
        return std::nullopt;
    }
    Welcome welcome;
    welcome.clientId = *clientId;
    welcome.red = packet[offset];
    welcome.green = packet[offset + 1];
    welcome.blue = packet[offset + 2];
    return welcome;
}

inline std::vector<std::uint8_t> SerializeStroke(const StrokeChunk& chunk) {
    const auto pointCount = static_cast<std::uint16_t>(chunk.points.size());
    const auto payloadSize = static_cast<std::uint16_t>(12 + pointCount * 4);
    std::vector<std::uint8_t> packet;
    WriteHeader(packet, PacketType::Stroke, chunk.sequence, payloadSize, chunk.requiresAck);
    WriteU32(packet, chunk.strokeId);
    WriteU16(packet, chunk.author);
    packet.push_back(chunk.red);
    packet.push_back(chunk.green);
    packet.push_back(chunk.blue);
    packet.push_back(chunk.thickness == 0 ? 1 : chunk.thickness);
    WriteU16(packet, pointCount);
    for (const Point& point : chunk.points) {
        WriteU16(packet, point.x);
        WriteU16(packet, point.y);
    }
    return packet;
}

inline std::optional<StrokeChunk> ParseStroke(const std::vector<std::uint8_t>& packet) {
    std::size_t offset = 0;
    const auto header = ReadHeader(packet, offset);
    if (!header || header->type != PacketType::Stroke || header->payloadSize < 12) {
        return std::nullopt;
    }
    const auto strokeId = ReadU32(packet, offset);
    const auto author = ReadU16(packet, offset);
    if (!strokeId || !author || *strokeId == 0) {
        return std::nullopt;
    }
    StrokeChunk chunk;
    chunk.sequence = header->sequence;
    chunk.requiresAck = header->requiresAck;
    chunk.strokeId = *strokeId;
    chunk.author = *author;
    chunk.red = packet[offset];
    chunk.green = packet[offset + 1];
    chunk.blue = packet[offset + 2];
    chunk.thickness = packet[offset + 3];
    offset += 4;
    const auto pointCount = ReadU16(packet, offset);
    if (!pointCount || *pointCount == 0 || *pointCount > kMaxPointsPerChunk) {
        return std::nullopt;
    }
    if (header->payloadSize != 12 + *pointCount * 4) {
        return std::nullopt;
    }
    chunk.points.reserve(*pointCount);
    for (std::uint16_t index = 0; index < *pointCount; ++index) {
        const auto x = ReadU16(packet, offset);
        const auto y = ReadU16(packet, offset);
        if (!x || !y) {
            return std::nullopt;
        }
        chunk.points.push_back(Point{*x, *y});
    }
    if (chunk.thickness == 0) {
        chunk.thickness = 1;
    }
    return chunk;
}

inline std::vector<std::uint8_t> SerializeUndo(
    std::uint16_t sequence,
    std::uint32_t strokeId,
    std::uint16_t author,
    std::uint8_t requiresAck
) {
    std::vector<std::uint8_t> packet;
    WriteHeader(packet, PacketType::Undo, sequence, 6, requiresAck);
    WriteU32(packet, strokeId);
    WriteU16(packet, author);
    return packet;
}

inline std::optional<std::pair<std::uint32_t, std::uint16_t>> ParseUndo(
    const std::vector<std::uint8_t>& packet
) {
    std::size_t offset = 0;
    const auto header = ReadHeader(packet, offset);
    if (!header || header->type != PacketType::Undo || header->payloadSize != 6) {
        return std::nullopt;
    }
    const auto strokeId = ReadU32(packet, offset);
    const auto author = ReadU16(packet, offset);
    if (!strokeId || !author || *strokeId == 0) {
        return std::nullopt;
    }
    return std::make_pair(*strokeId, *author);
}

inline std::vector<std::uint8_t> SerializeAck(std::uint16_t acknowledgedSequence) {
    std::vector<std::uint8_t> packet;
    WriteHeader(packet, PacketType::Ack, acknowledgedSequence, 2, 0);
    WriteU16(packet, acknowledgedSequence);
    return packet;
}

inline std::optional<std::uint16_t> ParseAck(const std::vector<std::uint8_t>& packet) {
    std::size_t offset = 0;
    const auto header = ReadHeader(packet, offset);
    if (!header || header->type != PacketType::Ack || header->payloadSize != 2) {
        return std::nullopt;
    }
    if (header->requiresAck != 0) {
        return std::nullopt;
    }
    const auto acknowledged = ReadU16(packet, offset);
    if (!acknowledged || *acknowledged != header->sequence) {
        return std::nullopt;
    }
    return acknowledged;
}

inline std::optional<Header> ParseHeaderOnly(const std::vector<std::uint8_t>& packet) {
    std::size_t offset = 0;
    return ReadHeader(packet, offset);
}

}  // namespace board
