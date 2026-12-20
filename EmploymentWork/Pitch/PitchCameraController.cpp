#include "Pitch/PitchCameraController.h"

#include <algorithm>
#include <cmath>

#include "Rendering/Camera.h"
#include "Core/Input.h"

namespace PitchScenes
{
    namespace
    {
        constexpr float ROTATE_SPEED_RADIANS_PER_SECOND = 0.5f;
        constexpr float ZOOM_SPEED_METERS_PER_SECOND = 5.0f;
        constexpr float BATTER_EYE_HEIGHT_METERS = 1.70f;
        constexpr float BATTER_EYE_BASE_TRACK_SPEED = 10.0f;
        constexpr float BATTER_EYE_SPEED_TRACK_GAIN = 0.24f;
    }

    void PitchCameraController::Update(
        float deltaTime,
        Camera& camera,
        const PitchCameraFrameData& frame,
        float strikeZoneZ,
        float batterEyeSideX)
    {
        if (Input::IsKeyPressed(VK_SHIFT))
        {
            CycleViewMode(frame.releasePoint);
        }

        if (m_viewMode != CameraViewMode::Free)
        {
            Apply(camera, frame, strikeZoneZ, batterEyeSideX, deltaTime);
            return;
        }

        if (Input::IsKeyDown('A')) { m_yaw -= ROTATE_SPEED_RADIANS_PER_SECOND * deltaTime; }
        if (Input::IsKeyDown('D')) { m_yaw += ROTATE_SPEED_RADIANS_PER_SECOND * deltaTime; }
        if (Input::IsKeyDown('W')) { m_pitch += ROTATE_SPEED_RADIANS_PER_SECOND * deltaTime; }
        if (Input::IsKeyDown('S')) { m_pitch -= ROTATE_SPEED_RADIANS_PER_SECOND * deltaTime; }
        if (Input::IsKeyDown('Q')) { m_distance -= ZOOM_SPEED_METERS_PER_SECOND * deltaTime; }
        if (Input::IsKeyDown('E')) { m_distance += ZOOM_SPEED_METERS_PER_SECOND * deltaTime; }

        m_pitch = std::clamp(m_pitch, -0.25f, 1.20f);
        m_distance = std::clamp(m_distance, 6.0f, 36.0f);

        if (Input::IsKeyPressed('C'))
        {
            ResetFreeCamera(strikeZoneZ);
        }

        Apply(camera, frame, strikeZoneZ, batterEyeSideX, deltaTime);
    }

    void PitchCameraController::Apply(
        Camera& camera,
        const PitchCameraFrameData& frame,
        float strikeZoneZ,
        float batterEyeSideX,
        float deltaTime)
    {
        if (m_viewMode != CameraViewMode::Free)
        {
            ApplyBatterEye(camera, frame, strikeZoneZ, batterEyeSideX, deltaTime);
            return;
        }

        const float yawSin = std::sin(m_yaw);
        const float yawCos = std::cos(m_yaw);
        const float pitchSin = std::sin(m_pitch);
        const float pitchCos = std::cos(m_pitch);
        const Vector3 offset = {
            yawSin * pitchCos * m_distance,
            pitchSin * m_distance,
            -yawCos * pitchCos * m_distance,
        };

        camera.SetPosition(m_target + offset);
        camera.SetTarget(m_target);
    }

    void PitchCameraController::SetFreeView(const Vector3& position, const Vector3& target)
    {
        const Vector3 offset = position - target;
        const float distance = std::sqrt(LengthSquared(offset));
        m_target = target;
        m_distance = std::clamp(distance, 6.0f, 36.0f);
        m_yaw = std::atan2(offset.x, -offset.z);
        m_pitch = distance > 0.0001f
            ? std::asin(std::clamp(offset.y / distance, -1.0f, 1.0f)) : 0.0f;
        m_pitch = std::clamp(m_pitch, -0.25f, 1.20f);
        m_viewMode = CameraViewMode::Free;
        m_batterEyeLookInitialized = false;
    }

    void PitchCameraController::SetBatterView(bool rightHandedBatter, const Vector3& releasePoint)
    {
        m_viewMode = rightHandedBatter ? CameraViewMode::RightBatter : CameraViewMode::LeftBatter;
        ResetLookTarget(releasePoint);
    }

    void PitchCameraController::ResetLookTarget(const Vector3& releasePoint)
    {
        m_batterEyeLookInitialized = false;
        m_batterEyeLookTarget = releasePoint;
    }

    void PitchCameraController::ResetFreeCamera(float strikeZoneZ)
    {
        m_viewMode = CameraViewMode::Free;
        m_target = { 0.0f, 0.8f, strikeZoneZ * 0.5f };
        m_yaw = 3.1415926535f;
        m_pitch = 0.12f;
        m_distance = 16.0f;
    }

    void PitchCameraController::CycleViewMode(const Vector3& releasePoint)
    {
        if (m_viewMode == CameraViewMode::Free)
        {
            m_viewMode = CameraViewMode::RightBatter;
        }
        else if (m_viewMode == CameraViewMode::RightBatter)
        {
            m_viewMode = CameraViewMode::LeftBatter;
        }
        else
        {
            m_viewMode = CameraViewMode::Free;
        }
        ResetLookTarget(releasePoint);
    }

    void PitchCameraController::ApplyBatterEye(
        Camera& camera,
        const PitchCameraFrameData& frame,
        float strikeZoneZ,
        float batterEyeSideX,
        float deltaTime)
    {
        const float sideSign = (m_viewMode == CameraViewMode::RightBatter) ? 1.0f : -1.0f;
        const Vector3 eyePosition = {
            sideSign * batterEyeSideX,
            BATTER_EYE_HEIGHT_METERS,
            strikeZoneZ + 0.28f,
        };

        if (!m_batterEyeLookInitialized)
        {
            m_batterEyeLookTarget = frame.desiredLookTarget;
            m_batterEyeLookInitialized = true;
        }
        else
        {
            const float trackingSpeed =
                BATTER_EYE_BASE_TRACK_SPEED +
                frame.ballSpeedMetersPerSecond * BATTER_EYE_SPEED_TRACK_GAIN;
            const float safeDeltaTime = (std::max)(deltaTime, 0.0f);
            const float followRate =
                std::clamp(1.0f - std::exp(-trackingSpeed * safeDeltaTime), 0.0f, 1.0f);
            m_batterEyeLookTarget =
                Lerp(m_batterEyeLookTarget, frame.desiredLookTarget, followRate);
        }

        camera.SetPosition(eyePosition);
        camera.SetTarget(m_batterEyeLookTarget);
    }

    Vector3 PitchCameraController::Lerp(const Vector3& from, const Vector3& to, float t)
    {
        const float clampedT = std::clamp(t, 0.0f, 1.0f);
        return from + (to - from) * clampedT;
    }
}

