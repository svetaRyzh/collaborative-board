#pragma once

#include <cstdint>
#include <vector>

inline void WriteU16(std::vector<std::uint8_t>& buffer, std::uint16_t value){
    const auto highByte = static_cast<std::uint8_t>(value >> 8);
    const auto lowByte = static_cast<std::uint8_t>(value & 0xFF);

    buffer.push_back(highByte);
    buffer.push_back(lowByte);
}