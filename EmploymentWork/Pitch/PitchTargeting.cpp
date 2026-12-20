#include "Pitch/PitchTargeting.h"

#include <algorithm>

namespace PitchTargeting
{
    bool IsInsideStrikeZone(const StrikeZone& strikeZone, const TargetPoint& target) noexcept
    {
        return target.xMeters >= -strikeZone.halfWidthMeters
            && target.xMeters <= strikeZone.halfWidthMeters
            && target.yMeters >= strikeZone.bottomMeters
            && target.yMeters <= strikeZone.topMeters;
    }

    TargetPoint SelectAutoPitchTarget(
        std::mt19937& randomEngine,
        const StrikeZone& strikeZone,
        float insideProbability,
        float outsideMarginMeters,
        float outsideExclusionMarginMeters)
    {
        const float safeHalfWidth = (std::max)(strikeZone.halfWidthMeters, 0.0f);
        const float safeBottom = (std::min)(strikeZone.bottomMeters, strikeZone.topMeters);
        const float safeTop = (std::max)(strikeZone.bottomMeters, strikeZone.topMeters);
        const float safeOutsideMargin = (std::max)(outsideMarginMeters, 0.0f);
        const StrikeZone safeStrikeZone{ safeHalfWidth, safeBottom, safeTop };

        const float safeOutsideExclusionMargin = std::clamp(
            outsideExclusionMarginMeters,
            0.0f,
            (std::max)(safeOutsideMargin - 0.001f, 0.0f));
        const StrikeZone outsideExclusionZone{
            safeHalfWidth + safeOutsideExclusionMargin,
            safeBottom - safeOutsideExclusionMargin,
            safeTop + safeOutsideExclusionMargin,
        };

        std::bernoulli_distribution insideDistribution(std::clamp(insideProbability, 0.0f, 1.0f));
        const bool selectInside = insideDistribution(randomEngine) || safeOutsideMargin <= 0.0f;

        if (selectInside)
        {
            std::uniform_real_distribution<float> xDistribution(-safeHalfWidth, safeHalfWidth);
            std::uniform_real_distribution<float> yDistribution(safeBottom, safeTop);
            return { xDistribution(randomEngine), yDistribution(randomEngine) };
        }

        std::uniform_real_distribution<float> xDistribution(
            -safeHalfWidth - safeOutsideMargin,
            safeHalfWidth + safeOutsideMargin);
        std::uniform_real_distribution<float> yDistribution(
            safeBottom - safeOutsideMargin,
            safeTop + safeOutsideMargin);

        TargetPoint target = {};
        do
        {
            target = { xDistribution(randomEngine), yDistribution(randomEngine) };
        } while (IsInsideStrikeZone(outsideExclusionZone, target));

        return target;
    }
}

