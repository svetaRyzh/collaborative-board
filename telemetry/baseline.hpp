#pragma once
#include "../protocol/pong.hpp"
#include "../reliability/adaptive_timeout.hpp"
#include <array>
#include <iomanip>
#include <ostream>

namespace latency {

constexpr std::size_t sampleCount = 50;
constexpr std::uint64_t timeoutUs = 1'000'000;

enum class Status { Pending, Received, Timeout };
struct Flight {
    std::uint16_t sequence;
    std::uint64_t sentUs;
    const char* experiment;
    Status status;
    unsigned attempts;
    double rttMs{};
    double srttMs{};
};

class Series {
public:
    explicit Series(const char* experimentName = "baseline") : name(experimentName) {}
    std::size_t Sent() const { return sent; }
    std::size_t Received() const { return received; }
    bool Done() const { return sent == sampleCount && pending == 0; }

    std::uint64_t RtoUs() const { return timeoutEstimate_.RtoUs(); }

    void OnSent(std::uint16_t sequence, std::uint64_t now) {
        records.at(sent) = {sequence, now, name, Status::Pending, 1};
        ++sent;
        ++pending;
    }

    void Expire(std::uint64_t now) {
        for (std::size_t i = 0; i < sent; ++i) {
            auto& f = records[i];
            if (f.status == Status::Pending && now - f.sentUs >= timeoutUs) {
                f.status = Status::Timeout;
                --pending;
            }
        }
    }

    std::uint64_t NextDeadline(std::uint64_t wake) const {
        for (std::size_t i = 0; i < sent; ++i) {
            const auto& f = records[i];
            if (f.status == Status::Pending && f.sentUs + timeoutUs < wake)
                wake = f.sentUs + timeoutUs;
        }
        return wake;
    }

    const char* OnPong(const Pong& pong, std::uint64_t now) {
        if (pong.sequenceNumber == 0 || pong.sequenceNumber > sent)
            return "unknown_response";
        auto& f = records[pong.sequenceNumber - 1];
        if (pong.clientSendTimeUs != f.sentUs) return "invalid_response";
        if (f.status == Status::Received) return "duplicate_response";
        Expire(now);
        if (f.status == Status::Timeout) return "late_response";

        f.status = Status::Received;
        f.rttMs = (now - f.sentUs) / 1000.0;
        timeoutEstimate_.OnSample(f.rttMs);
        f.srttMs = timeoutEstimate_.SrttMs();
        ++received;
        --pending;
        return "received";
    }

    void WriteCsv(std::ostream& out) const {
        out << "experiment_id;sample;sequence;sent_at_ms;rtt_ms;srtt_ms;status\n"
            << std::fixed << std::setprecision(3);
        for (std::size_t i = 0; i < sent; ++i) {
            const auto& f = records[i];
            out << f.experiment << ';' << i + 1 << ';' << f.sequence << ';'
                << (f.sentUs - records[0].sentUs) / 1000.0 << ';';
            if (f.status == Status::Received)
                out << f.rttMs << ';' << f.srttMs << ";received\n";
            else
                out << ";;timeout\n";
        }
    }

private:
    const char* name;
    std::array<Flight, sampleCount> records{};
    std::size_t sent{}, received{}, pending{};
    reliability::AdaptiveTimeout timeoutEstimate_;
};
using Baseline = Series;
}
