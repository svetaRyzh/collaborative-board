#include "../protocol/pong.hpp"
#include <iostream>

int main() {
    const latency::Ping ping{7, 1000};
    auto packet = latency::SerializePong(ping, 50000, 50020);
    const auto pong = latency::ParsePong(packet);

    if (packet.size() != 31 || !pong || pong->sequenceNumber != 7 ||
        pong->clientSendTimeUs != 1000 || pong->serverReceiveTimeUs != 50000 ||
        pong->serverSendTimeUs != 50020) {
        std::cerr << "FAIL: incorrect PONG\n";
        return 1;
    }

    packet.pop_back();
    if (latency::ParsePong(packet)) {
        std::cerr << "FAIL: truncated PONG accepted\n";
        return 1;
    }
    std::cout << "PASS: PONG fields restored, truncated packet rejected\n";
    return 0;
}
