#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace reliability {

class AdaptiveTimeout {
public:
    void OnSample(double rttMs) {
        if (!initialized_) {
            srttMs_ = rttMs;
            rttVarMs_ = rttMs / 2.0;
            initialized_ = true;
            return;
        }

        const double deviationMs = std::abs(srttMs_ - rttMs);
        rttVarMs_ = 0.75 * rttVarMs_ + 0.25 * deviationMs;
        srttMs_ = 0.875 * srttMs_ + 0.125 * rttMs;
    }

    double SrttMs() const { return srttMs_; }

    double RtoMs() const {
        if (!initialized_) return 1000.0;
        return std::clamp(srttMs_ + 4.0 * rttVarMs_, 100.0, 3000.0);
    }

    std::uint64_t RtoUs() const {
        return static_cast<std::uint64_t>(std::ceil(RtoMs() * 1000.0));
    }

private:
    bool initialized_ = false;
    double srttMs_ = 0.0;
    double rttVarMs_ = 0.0;
};
}
