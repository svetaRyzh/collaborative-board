#include "../telemetry/baseline.hpp"
#include <iostream>
#include <sstream>
#include <string>

int failures = 0;

void Check(bool condition, const char* label) {
    std::cout << (condition ? "PASS: " : "FAIL: ") << label << '\n';
    if (!condition) ++failures;
}

int main() {
    latency::Baseline series;
    series.OnSent(1, 10'000);
    const latency::Pong first{1, 10'000, 500, 510};
    Check(std::string(series.OnPong(first, 50'000)) == "received",
          "first reply accepted");
    Check(std::string(series.OnPong(first, 51'000)) == "duplicate_response"
              && series.Received() == 1,
          "duplicate reply counted only once");

    series.OnSent(2, 210'000);
    const latency::Pong second{2, 210'000, 800, 820};
    Check(std::string(series.OnPong(second, 290'000)) == "received",
          "second reply accepted");

    series.OnSent(3, 410'000);
    const latency::Pong unknown{9, 410'000, 0, 0};
    Check(std::string(series.OnPong(unknown, 411'000)) == "unknown_response",
          "unknown sequence rejected");
    const latency::Pong mismatch{3, 409'999, 0, 0};
    Check(std::string(series.OnPong(mismatch, 412'000)) == "invalid_response",
          "wrong client timestamp rejected");

    series.Expire(1'410'000);
    const latency::Pong late{3, 410'000, 0, 0};
    Check(std::string(series.OnPong(late, 1'411'000)) == "late_response"
              && series.Received() == 2,
          "late reply after timeout excluded from RTT");

    std::ostringstream csv;
    series.WriteCsv(csv);
    const std::string log = csv.str();
    Check(log.find("baseline;1;1;0.000;40.000;40.000;received\n") != std::string::npos,
          "first RTT and SRTT both equal 40 ms");
    Check(log.find("baseline;2;2;200.000;80.000;45.000;received\n") != std::string::npos,
          "second RTT = 80 ms, smoothed RTT = 45 ms");
    Check(log.find("baseline;3;3;400.000;;;timeout\n") != std::string::npos
              && series.Sent() == 3,
          "timeout recorded with empty RTT and SRTT");
    std::cout << "Failures: " << failures << '\n';
    return failures == 0 ? 0 : 1;
}
