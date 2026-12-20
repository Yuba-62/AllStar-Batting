#pragma once
#include <algorithm>
#include "Core/Vector3.h"

namespace PitchScenes::PitchAimMarker
{

    inline float Ease(float progress)
    {
        const float t = std::clamp(progress, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    // 実際の飛行距離だけを参照する。スロー時間やEnter確定では動き出さない。
    inline Vector3 DuringFlight(const Vector3& straight, const Vector3& actual,
        bool isStraight, float ballZ, float releaseZ, float catcherZ, float arrivalZ)
    {
        if (isStraight) return straight;
        const float halfwayZ = (releaseZ + catcherZ) * 0.5f;
        return straight + (actual - straight) * Ease(
            (ballZ - halfwayZ) / (std::max)(arrivalZ - halfwayZ, 0.001f));
    }
}
