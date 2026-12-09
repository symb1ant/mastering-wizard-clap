// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <array>
#include <optional>
#include <string_view>

namespace mw::wizard
{
enum class Target
{
    streaming,
    loud,
    podcast,
    gentle
};

struct TargetSpec
{
    Target id;
    const char* key;
    const char* name;
    double integratedLufs;
    double ceilingDbtp;
    double maxRatio;
    double typicalReductionDb;
    double attackMs;
    double releaseMs;
    double sidechainHz;
    double limiterReleaseMs;
    const char* description;
};

inline constexpr double referenceTiltDbPerOctave = -1.5;

inline constexpr std::array<TargetSpec, 4> targets { {
    { Target::streaming, "streaming", "Streaming", -14.0, -1.0, 2.5, 2.0, 30.0, 200.0, 80.0, 100.0, "Spotify, Apple Music, YouTube. Keeps the dynamics." },
    { Target::loud, "loud", "Loud / Club", -9.0, -0.3, 4.0, 3.0, 30.0, 200.0, 80.0, 60.0, "DJ sets and club systems. Heavier limiting." },
    { Target::podcast, "podcast", "Podcast", -16.0, -1.0, 3.0, 3.0, 10.0, 120.0, 120.0, 100.0, "Speech and spoken word. Clear and even." },
    { Target::gentle, "gentle", "Gentle", -16.0, -1.0, 1.5, 1.0, 30.0, 200.0, 80.0, 100.0, "Ambient and acoustic. Light compression only." },
} };

inline const TargetSpec& spec (Target target) noexcept
{
    return targets[static_cast<size_t> (target)];
}

inline std::optional<Target> targetFromKey (std::string_view key) noexcept
{
    for (const auto& t : targets)
        if (key == t.key)
            return t.id;
    return std::nullopt;
}
}
