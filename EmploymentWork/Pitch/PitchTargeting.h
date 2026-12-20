#pragma once

#include <random>

// 描画座標を知らず、メートル単位のストライクゾーンと抽選条件だけを扱う
namespace PitchTargeting
{
    struct StrikeZone
    {
        float halfWidthMeters = 0.0f;
        float bottomMeters = 0.0f;
        float topMeters = 0.0f;
    };

    struct TargetPoint
    {
        float xMeters = 0.0f;
        float yMeters = 0.0f;
    };

    bool IsInsideStrikeZone(const StrikeZone& strikeZone, const TargetPoint& target) noexcept;

    TargetPoint SelectAutoPitchTarget(
        std::mt19937& randomEngine,
        const StrikeZone& strikeZone,
        float insideProbability,
        float outsideMarginMeters,
        float outsideExclusionMarginMeters);
}

