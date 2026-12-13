#include "../reliability/reliable_channel.hpp"
#include "../telemetry/baseline.hpp"
#include <iostream>

int main() {
    latency::Series series;
    if (series.RtoUs() != 1'000'000) return 1;

    series.OnSent(1, 0);
    series.OnPong({1, 0, 0, 0}, 40'000);
    if (series.RtoUs() != 120'000) return 1;
    std::cout << "PASS: RTT 40 ms -> RTO 120 ms\n";

    series.OnSent(2, 200'000);
    series.OnPong({2, 200'000, 0, 0}, 280'000);
    if (series.RtoUs() != 145'000) return 1;
    std::cout << "PASS: next RTT 80 ms -> RTO 145 ms\n";

    reliability::ReliableChannel channel;
    channel.OnSent(17, {0x12}, 300'000);
    if (!channel.CollectForRetransmission(444'999, series.RtoUs()).empty()) return 1;
    if (channel.CollectForRetransmission(445'000, series.RtoUs()).size() != 1) return 1;
    std::cout << "PASS: retry at 145 ms\n";

    reliability::AdaptiveTimeout fast, slow;
    fast.OnSample(1.0);
    slow.OnSample(2000.0);
    if (fast.RtoMs() != 100.0 || slow.RtoMs() != 3000.0) return 1;
    std::cout << "PASS: RTO limits 100 and 3000 ms\n";
}
