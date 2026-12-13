#include "../reliability/reliable_channel.hpp"
#include <iostream>

int main() {
    constexpr std::uint64_t rtoUs = 200'000;
    const std::vector<std::uint8_t> bytes{0x12, 0x34};

    // 1. Повторяем тот же пакет только после истечения RTO.
    reliability::ReliableChannel channel(2);
    channel.OnSent(17, bytes, 0);

    if (!channel.CollectForRetransmission(199'999, rtoUs).empty()) {
        std::cerr << "FAIL: retry too early\n";
        return 1;
    }

    const auto retry = channel.CollectForRetransmission(200'000, rtoUs);
    if (retry.size() != 1 || retry[0].sequence != 17 ||
        retry[0].rawBytes != bytes || retry[0].attempts != 2 ||
        !channel.CollectForRetransmission(200'001, rtoUs).empty()) {
        std::cerr << "FAIL: incorrect retry\n";
        return 1;
    }
    std::cout << "PASS: same packet retried once after RTO\n";

    // 2. Прошёл срок второй попытки. Третью отправку не делаем.
    const auto extra = channel.CollectForRetransmission(400'000, rtoUs);
    if (!extra.empty() || channel.PendingCount() != 0 ||
        channel.FailedCount() != 1) {
        std::cerr << "FAIL: attempt limit\n";
        return 1;
    }
    std::cout << "PASS: final timeout recorded\n";

    // 3. Для новой команды первый ACK принимается, повторный игнорируется.
    channel.OnSent(18, bytes, 500'000);
    const bool firstAck = channel.OnAckReceived(18);
    const bool secondAck = channel.OnAckReceived(18);

    if (!firstAck || secondAck || channel.PendingCount() != 0) {
        std::cerr << "FAIL: duplicate ACK handling\n";
        return 1;
    }
    std::cout << "PASS: duplicate ACK ignored\n";
    return 0;
}