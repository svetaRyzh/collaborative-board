#pragma once

#include <winsock2.h>
#include <array>
#include <cstdint>
#include <cstring>

enum class PacketType : std::uint8_t {
    Movement = 1,
    Shoot = 2
};

inline std::array<char, 6> makeShootPacket(std::uint16_t sequenceNumber,
                                          std::uint8_t weaponId) {
    std::array<char, 6> packet{};

    packet[0] = static_cast<char>(PacketType::Shoot);

    const std::uint16_t networkSequence = htons(sequenceNumber);
    std::memcpy(packet.data() + 1, &networkSequence, sizeof(networkSequence));

    const std::uint16_t networkPayloadSize = htons(1);
    std::memcpy(packet.data() + 3, &networkPayloadSize, sizeof(networkPayloadSize));

    packet[5] = static_cast<char>(weaponId);

    return packet;
}