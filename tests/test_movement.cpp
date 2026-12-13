#include "../protocol/movement.hpp"
#include <iostream>

int main() {
    const auto packet = latency::SerializeMovement({258, 1.0f, -2.0f, 0.5f});
    const std::vector<std::uint8_t> expected{
        1, 1, 2, 0, 12, 0, 2, 0,
        0x3f, 0x80, 0, 0, 0xc0, 0, 0, 0, 0x3f, 0, 0, 0
    };
    const auto move = latency::ParseMovement(packet);
    if (packet != expected || !move || move->sequence != 258 ||
        move->x != 1 || move->y != -2 || move->z != 0.5f) return 1;
    for (const int field : {0, 4, 6, 7}) {
        auto invalid = packet;
        ++invalid[field];
        if (latency::ParseMovement(invalid)) return 1;
    }
    auto truncated = packet;
    truncated.pop_back();
    if (latency::ParseMovement(truncated)) return 1;
    std::cout << "PASS: MOVEMENT wire format and coordinates verified" << std::endl;
}
