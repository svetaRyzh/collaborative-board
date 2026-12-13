#pragma once

#include <cstdint>
#include <vector>
#include <cstddef>
#include <optional>

inline void WriteU16(std::vector<std::uint8_t>& buffer, std::uint16_t value){
    const auto highByte = static_cast<std::uint8_t>(value >> 8);
    const auto lowByte = static_cast<std::uint8_t>(value & 0xFF);

    buffer.push_back(highByte);
    buffer.push_back(lowByte);
}

inline std::optional<std::uint16_t> ReadU16(
    const std::vector<std::uint8_t>& buffer,
    std::size_t& offset
) {
    if (offset > buffer.size() || buffer.size() - offset < 2){
        return std::nullopt;
    }

    const std::uint8_t highByte = buffer[offset];
    const std::uint8_t lowByte = buffer[offset + 1];

    const auto value = static_cast<std::uint16_t>((highByte << 8) | lowByte);

    offset += 2;
    return value;
}

inline void WriteU64(std::vector<std::uint8_t>& buffer, std::uint64_t value){
    for (int shift = 56; shift >= 0; shift -= 8){
        const auto byte = static_cast<std::uint8_t>(value >> shift);
        buffer.push_back(byte);
    }
}

inline std::optional<std::uint64_t> ReadU64(
    const std::vector<std::uint8_t>& buffer,
    std::size_t& offset
){
    if (offset > buffer.size() || buffer.size() - offset < 8){
        return std::nullopt;
    }

    std::uint64_t value = 0;
    for (std::size_t i = 0; i < 8; ++i){
        value = (value << 8) | buffer[offset + i];
    }

    offset += 8;
    return value;
}