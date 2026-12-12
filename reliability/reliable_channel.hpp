#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace reliability {

struct PendingPacket {
    std::uint16_t sequence;
    std::vector<std::uint8_t> rawBytes;
    std::uint64_t lastSentAtUs;
    std::uint32_t attempts;
};

class ReliableChannel {
public:
    explicit ReliableChannel(std::uint32_t maxAttempts = 5)
        : maxAttempts_(maxAttempts) {
        if (maxAttempts == 0) {
            throw std::invalid_argument("maxAttempts must be positive");
        }
    }

    bool OnSent(std::uint16_t sequence,
                const std::vector<std::uint8_t>& bytes,
                std::uint64_t nowUs) {
        PendingPacket packet{sequence, bytes, nowUs, 1};
        return pending_.emplace(sequence, packet).second;
    }

    bool OnAckReceived(std::uint16_t sequence) {
        return pending_.erase(sequence) == 1;
    }

    std::vector<PendingPacket> CollectForRetransmission(
        std::uint64_t nowUs, std::uint64_t rtoUs
    ) {
        if (rtoUs == 0) {
            throw std::invalid_argument("RTO must be positive");
        }

        std::vector<PendingPacket> due;
        auto it = pending_.begin();

        while (it != pending_.end()) {
            auto& packet = it->second;

            if (nowUs < packet.lastSentAtUs ||
                nowUs - packet.lastSentAtUs < rtoUs) {
                ++it;
                continue;
            }

            if (packet.attempts >= maxAttempts_) {
                failed_.push_back(packet.sequence);
                it = pending_.erase(it);
                continue;
            }

            ++packet.attempts;
            packet.lastSentAtUs = nowUs;
            due.push_back(packet);
            ++it;
        }

        return due;
    }

    std::size_t PendingCount() const { return pending_.size(); }
    std::size_t FailedCount() const { return failed_.size(); }

private:
    std::uint32_t maxAttempts_;
    std::unordered_map<std::uint16_t, PendingPacket> pending_;
    std::vector<std::uint16_t> failed_;
};

} // namespace reliability