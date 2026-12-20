#pragma once
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>
#include "Pitch/BallPhysics.h"

namespace PitchScenes::PitchTunnelTrajectory
{
    inline constexpr float HomeZ = 16.64f;
    inline constexpr float TunnelZ = HomeZ - 6.0f;

    struct PitchMovement
    {
        float horizontalMeters;
        float inducedVerticalMeters;
        float verticalDropMeters;
    };

    inline std::optional<PitchMovement> MeasureMovement(const PhysicsState& launch,
        const Vector3& platePosition, float verticalGravity)
    {
        if (launch.velocity.z <= 0.0f || !std::isfinite(platePosition.x) ||
            !std::isfinite(platePosition.y) || std::fabs(platePosition.z - HomeZ) > 0.0001f ||
            !std::isfinite(platePosition.z))
            return std::nullopt;

        // 同じ初速・方向で直進する球と、そこに重力だけを加えた球のホーム通過位置。
        const float referenceTime = (HomeZ - launch.position.z) / launch.velocity.z;
        const Vector3 straight = launch.position + launch.velocity * referenceTime;
        const float gravityOnlyY = straight.y + 0.5f * verticalGravity * referenceTime * referenceTime;
        return PitchMovement{
            straight.x - platePosition.x, // 捕手から見て右がプラス。
            platePosition.y - gravityOnlyY,
            straight.y - platePosition.y
        };
    }

    inline Vector3 AtZ(const std::vector<Vector3>& points, float z)
    {
        if (points.empty()) return {};
        for (size_t i = 1; i < points.size(); ++i)
        {
            if (points[i].z >= z)
            {
                const float ratio = std::clamp((z - points[i - 1].z) /
                    (std::max)(points[i].z - points[i - 1].z, 0.000001f), 0.0f, 1.0f);
                return points[i - 1] + (points[i] - points[i - 1]) * ratio;
            }
        }
        return points.back();
    }

    // 本編と同じRK4を使用。面の通過点のみ補間し、軌道を後から曲げない。
    inline std::vector<Vector3> Trace(PhysicsState state, const MagnusPhysicsParameters& parameters, float endZ)
    {
        std::vector<Vector3> points{state.position};
        for (int step = 0; step < 1440 && state.position.z < endZ; ++step)
        {
            state = BallPhysics::IntegrateRK4(state, parameters, 1.0f / 480.0f);
            points.push_back(state.position);
        }
        if (points.back().z >= endZ) points.back() = AtZ(points, endZ);
        return points;
    }

    // 球速を変えず、リリース方向だけを反復調整して指定した面の通過点をそろえる。
    inline PhysicsState Fit(const Vector3& release, const Vector3& target, float speed,
        const MagnusPhysicsParameters& parameters)
    {
        Vector3 aim = target;
        PhysicsState state{};
        for (int iteration = 0; iteration < 24; ++iteration)
        {
            Vector3 direction = aim - release;
            state = {release, direction * (speed / (std::max)(std::sqrt(LengthSquared(direction)), 0.001f))};
            const Vector3 reached = Trace(state, parameters, target.z).back();
            const Vector3 error = {target.x - reached.x, target.y - reached.y, 0.0f};
            if (LengthSquared(error) < 0.000001f) break;
            aim += error * 0.9f;
        }
        return state;
    }
}
