#include "../protocol/ack.hpp"
#include <iostream>

int main() {
    const auto packet = latency::SerializeAck(17);
    const std::vector<std::uint8_t> expected{
        0x05, 0x00, 0x11, 0x00, 0x02, 0x00, 0x02, 0x00, 0x00, 0x11
    };
    if (packet != expected || latency::ParseAck(packet) != 17) {
        std::cerr << "FAIL: ACK format or sequence\n";
        return 1;
    }
    std::cout << "PASS: 10-byte ACK confirms command #17\n";

    auto truncated = packet;
    truncated.pop_back();
    if (latency::ParseAck(truncated)) {
        std::cerr << "FAIL: truncated ACK accepted\n";
        return 1;
    }
    for (std::size_t index : {0, 4, 6, 7, 9}) {
        auto invalid = packet;
        ++invalid[index];
        if (latency::ParseAck(invalid)) {
            std::cerr << "FAIL: invalid byte accepted at offset " << index << '\n';
            return 1;
        }
    }
    if (latency::ParseAck(latency::SerializeAck(0x1234)) != 0x1234) {
        std::cerr << "FAIL: two-byte sequence lost\n";
        return 1;
    }
    std::cout << "PASS: invalid ACKs rejected, two-byte sequence preserved\n";
    return 0;
}
