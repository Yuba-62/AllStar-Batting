#pragma once

#include "Core/Vector3.h"

class Camera;

namespace PitchScenes
{
    enum class CameraViewMode
    {
        Free,
        RightBatter,
        LeftBatter,
    };

    // Controllerは投球物理そのものを所有せず、カメラ状態だけを所有する
    struct PitchCameraFrameData
    {
        Vector3 desiredLookTarget;
        Vector3 releasePoint;
        float ballSpeedMetersPerSecond;
    };

    // 入力・カメラモード・補間状態をまとめるController
    class PitchCameraController final
    {
    public:
        void Update(
            float deltaTime,
            Camera& camera,
            const PitchCameraFrameData& frame,
            float strikeZoneZ,
            float batterEyeSideX);

        void Apply(
            Camera& camera,
            const PitchCameraFrameData& frame,
            float strikeZoneZ,
            float batterEyeSideX,
            float deltaTime = 1.0f / 60.0f);

        // 固定構図から、位置を保って自由カメラ操作へ引き継ぐ。
        void SetFreeView(const Vector3& position, const Vector3& target);

        void ResetLookTarget(const Vector3& releasePoint);

        // 打者選択の確定時に、選択した打席の一人称視点へ切り替える。
        void SetBatterView(bool rightHandedBatter, const Vector3& releasePoint);

        CameraViewMode GetViewMode() const noexcept { return m_viewMode; }

    private:
        void ResetFreeCamera(float strikeZoneZ);
        void CycleViewMode(const Vector3& releasePoint);
        void ApplyBatterEye(
            Camera& camera,
            const PitchCameraFrameData& frame,
            float strikeZoneZ,
            float batterEyeSideX,
            float deltaTime);

        static Vector3 Lerp(const Vector3& from, const Vector3& to, float t);

        Vector3 m_target = { 0.0f, 0.8f, 8.0f };
        // 初期構図は本塁後方。白球・打点・外野を同じ視線上に置く。
        float m_yaw = 3.1415926535f;
        float m_pitch = 0.12f;
        float m_distance = 16.0f;
        CameraViewMode m_viewMode = CameraViewMode::Free;

        Vector3 m_batterEyeLookTarget = {};
        bool m_batterEyeLookInitialized = false;
    };
}

