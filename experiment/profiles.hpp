#pragma once
#include <string_view>

namespace experiment {

struct Profile {
    const char* name;
    int minDelayMs;
    int maxDelayMs;
    int lossPercent;
};

inline constexpr Profile profiles[] = {
    {"baseline", 0, 0, 0},
    {"delay_50", 50, 50, 0},
    {"delay_100", 100, 100, 0},
    {"jitter", 50, 150, 0},
    {"loss_5", 0, 0, 5},
    {"combined", 80, 120, 5},
    {"loss_10", 0, 0, 10},
    {"loss_20", 0, 0, 20},
    {"delay_100_loss_5", 100, 100, 5},
    {"jitter_loss_10", 50, 150, 10}
};

inline const Profile* Find(std::string_view name) {
    for (const auto& profile : profiles) {
        if (name == profile.name) return &profile;
    }
    return nullptr;
}
}
