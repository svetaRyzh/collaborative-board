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

inline void writeCoordinate(char* destination, float value){
    std::uint32_t bits{};
    static_assert(sizeof(value) == sizeof(bits), "Expected 32-bit float");
    std::memcpy(&bits, &value, sizeof(bits));
    bits = htonl(bits);
    std::memcpy(destination, &bits, sizeof(bits));
}

inline float readCoordinate(const char* source){
    std::uint32_t bits{};
    std::memcpy(&bits, source, sizeof(bits));
    bits = ntohl(bits);

    float value{};
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

inline std::array<char, 17> makeMovementPacket(std::uint16_t sequenceNumber, float x, float y, float z){
    std::array<char, 17> packet{};
    packet[0] = static_cast<char>(PacketType::Movement);
    const std::uint16_t networkSequence = htons(sequenceNumber);
    const std::uint16_t networkPayloadSize = htons(12);

    std::memcpy(packet.data() + 1, &networkSequence, sizeof(networkSequence));
    std::memcpy(packet.data() + 3, &networkPayloadSize, sizeof(networkPayloadSize));

    writeCoordinate(packet.data() + 5, x);
    writeCoordinate(packet.data() + 9, y);
    writeCoordinate(packet.data() + 13, z);
    return packet;
}