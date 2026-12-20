#include "Pitch/PitchDebugScene.h"

#include <algorithm>
#include <cmath>

#include "Core/Input.h"
#include "Pitch/PitchModeStrategy.h"
#include "Pitch/PitchVisualConstants.h"
#include "Rendering/Renderer.h"

namespace PitchScenes
{
namespace
{
    // リプレイ用カメラの調整値
    constexpr float REPLAY_CATCHER_CAMERA_HEIGHT_METERS = 1.0f;

    // 手動投球・リプレイ共通の投手側カメラ位置。単位はm。
    // X=0でマシンの縦中心。高さは投手によらず地面から固定。
    constexpr float REPLAY_PITCHER_CAMERA_CENTER_X_METERS = 0.0f;
    constexpr float PITCHER_CAMERA_HEIGHT_METERS = 1.88f;
    // 手動投球の追加視点：選手のリリース座標から真上への距離。
    constexpr float MANUAL_RELEASE_CAMERA_ABOVE_METERS = 0.10f;
    // マシン非表示時の投手カメラ。高さは地面から、左右と奥行きはリリース位置から測る。
    constexpr float MANUAL_SIGN_BOTTOM_HEIGHT_METERS = 2.00f;
    constexpr float MANUAL_CAMERA_RIGHT_OFFSET_METERS = 0.10f; // 正で捕手を向いて右
    constexpr float MANUAL_CAMERA_DEPTH_OFFSET_METERS = -1.00f; // 正で捕手側、負で投手の後方
    // しゃがんだ捕手の目線。通常の捕球姿勢では頭がゾーン上端付近にくるため、地面から約1mとする。
    constexpr float MANUAL_CATCHER_EYE_HEIGHT_METERS = 1.00f;
    // WASDの移動速度と、カメラを地面より上に保つ最低高さ。
    constexpr float MANUAL_CATCHER_CAMERA_MOVE_SPEED_METERS_PER_SECOND = 1.0f;
    constexpr float MANUAL_CATCHER_CAMERA_MIN_HEIGHT_METERS = 0.10f;
    // マシン前面（リリースZ）から打者側への距離。小さくしても前面の枠より手前に置く。
    constexpr float REPLAY_PITCHER_CAMERA_FRONT_OFFSET_METERS = 0.05f;
    constexpr float REPLAY_PITCHER_CAMERA_FIELD_OF_VIEW_DEGREES = 38.0f;

    // リプレイ中にA/Dを押した時の円軌道回転速度
    // 手動カメラの0.5rad/sと同じ約28.65度/秒にし、通常画面から操作感を変えない
    constexpr float REPLAY_PITCHER_CAMERA_ORBIT_SPEED_DEGREES_PER_SECOND = 28.6479f;

    // ホームランの固定カメラをフェンスから内野側へ戻す距離
    // 通常追従の11mより大きい18mにして、現在より少し手前からフェンス全体が入る余裕を作る
    constexpr float REPLAY_HOME_RUN_FENCE_CAMERA_INFIELD_OFFSET_METERS = 18.0f;

    // フェンス上端と打球を同時に見やすくする、ホームラン固定カメラ専用の高さと画角
    constexpr float REPLAY_HOME_RUN_FENCE_CAMERA_HEIGHT_METERS = 5.2f;
    constexpr float REPLAY_HOME_RUN_FENCE_CAMERA_FIELD_OF_VIEW_DEGREES = 46.0f;
}

void PitchDebugScene::ApplyBatterBoxIntroCamera()
{
    Camera& camera = GetCamera();
    const Vector3 eye = camera.GetPosition();
    const Vector3 release = GetReleasePoint3D();
    // つま先の少し先を向くと、白線と本塁が選んだ打席側から見える。
    const Vector3 towardFloor{0.0f, -eye.y, -0.55f};
    // 両視線を等しい長さにそろえ、遠くのリリース位置へ急に顔が跳ね上がるのを防ぐ。
    const float scale = std::sqrt(LengthSquared(release - eye) / LengthSquared(towardFloor));
    const float lift = SmoothStep01(1.0f - (m_batterBoxIntroRemainingSeconds -
        BATTER_BOX_PITCHER_HOLD_SECONDS - 2.f * BATTER_BOX_FADE_SECONDS) /
        (std::max)(BATTER_BOX_LOOK_UP_SECONDS, 0.0001f));
    camera.SetTarget(LerpVector3(eye + towardFloor * scale, release, lift));
}

void PitchDebugScene::UpdateCameraInput(float deltaTime)
{
    if (m_hasBattedBallFollowCamera && m_contactFeedbackAge >= BATTED_FOLLOW_CAMERA_DELAY_SECONDS)
    {
        FollowBattedBall();
        return;
    }
    if (!m_pitchMode->UsesRandomPitchSelection())
    {
        if (Input::IsKeyPressed('P'))
        {
            switch (m_manualCameraView)
            {
            case ManualCameraView::Original:
                m_cameraBeforeManualView = GetCamera();
                m_manualCameraView = ManualCameraView::Pitcher;
                break;
            case ManualCameraView::Pitcher:
                m_manualCameraView = ManualCameraView::AboveRelease;
                break;
            case ManualCameraView::AboveRelease:
                m_manualCameraView = ManualCameraView::Catcher;
                m_manualCatcherCameraOffset = {};
                break;
            case ManualCameraView::Catcher:
                m_manualCameraView = ManualCameraView::Original;
                GetCamera() = m_cameraBeforeManualView;
                return;
            }
        }
        const bool rearView = IsManualRearView();
        if (rearView || m_manualCameraView == ManualCameraView::Catcher)
        {
            const float right = rearView ? 1.f : -1.f;
            const Vector3 direction = {
                right * (Input::IsKeyDown('D') - Input::IsKeyDown('A')),
                static_cast<float>(Input::IsKeyDown('W')) - static_cast<float>(Input::IsKeyDown('S')),
                0.0f,
            };
            const float directionLength = std::sqrt((std::max)(1.0f, LengthSquared(direction)));
            const float distance = MANUAL_CATCHER_CAMERA_MOVE_SPEED_METERS_PER_SECOND * (std::max)(0.0f, deltaTime);
            Vector3& offset = rearView ? m_manualPitcherCameraOffset : m_manualCatcherCameraOffset;
            const float baseHeight = rearView ? MANUAL_SIGN_BOTTOM_HEIGHT_METERS : MANUAL_CATCHER_EYE_HEIGHT_METERS;
            offset += direction * (distance / directionLength);
            offset.y = (std::max)(offset.y, MANUAL_CATCHER_CAMERA_MIN_HEIGHT_METERS - baseHeight);
            if (rearView && Input::IsKeyPressed(VK_HOME)) offset = {};
        }
        if (m_manualCameraView != ManualCameraView::Original)
        {
            ApplyManualCamera();
            return;
        }
    }
    const bool countdownZoom = m_isAutoPitchSequenceActive &&
        m_autoPitchWaitTimer >= AUTO_PITCH_COUNTDOWN_SECONDS - RELEASE_CAMERA_COUNTDOWN_SECONDS;
    const bool releaseZoom = m_isPitching && (m_battingControlMode == BattingControlMode::NineGrid
        ? (m_releaseReturnRemaining > 0.0f)
        : m_releaseCameraRemainingSeconds > 0.0f);
    if (!m_isRealSpeedMode && m_pitchMode->UsesRandomPitchSelection() && (countdownZoom || releaseZoom))
    {
        const Vector3 release = GetReleasePoint3D();
        GetCamera().SetPosition(release + Vector3{
            0.0f, RELEASE_CAMERA_HEIGHT_OFFSET_METERS,
            (std::max)(0.1f, RELEASE_CAMERA_DISTANCE_METERS)});
        GetCamera().SetTarget(release);
        GetCamera().SetFieldOfView(RELEASE_CAMERA_FIELD_OF_VIEW_DEGREES);
        if (m_battingControlMode == BattingControlMode::NineGrid && m_releaseReturnRemaining > 0.0f)
        {
            const float elapsed = RELEASE_RETURN_SECONDS - m_releaseReturnRemaining;
            if ((!UsesAutomaticBattingSelection() || IsNineGridPractice()) && NINE_GRID_SPIN_CLOSE_UP_SECONDS > 0.0f)
            {
                const bool closeUp = IsPitchSpinCloseUpActive();
                const float zoomInSeconds = (std::min)(NINE_GRID_SPIN_CLOSE_UP_BLEND_SECONDS,
                    NINE_GRID_SPIN_CLOSE_UP_SECONDS * 0.5f);
                const float closeUpBlend = closeUp
                    ? SmoothStep01((NINE_GRID_SPIN_CLOSE_UP_SECONDS - m_pitchSpinCloseUpRemainingSeconds) / zoomInSeconds)
                    : 1.0f - SmoothStep01(elapsed / NINE_GRID_SPIN_CLOSE_UP_BLEND_SECONDS);
                const Vector3 ball = m_rockState.position;
                const Vector3 eye = ball + Vector3{0.08f, 0.04f, NINE_GRID_SPIN_CLOSE_UP_DISTANCE_METERS};
                GetCamera().SetPosition(LerpVector3(GetCamera().GetPosition(), eye, closeUpBlend));
                GetCamera().SetTarget(LerpVector3(GetCamera().GetTarget(), ball, closeUpBlend));
                if (closeUp)
                {
                    m_isReleaseCameraActive = true;
                    return;
                }
            }
            const Camera zoomCamera = GetCamera();
            m_cameraController.SetBatterView(m_isSelectedBatterRightHanded, release);
            m_cameraController.ResetLookTarget(GetBatterEyeDesiredLookTarget());
            GetCamera().SetFieldOfView(42.0f);
            ApplyDebugCamera(0.0f);
            const float t = std::clamp(elapsed / RELEASE_CAMERA_RETURN_SECONDS, 0.0f, 1.0f);
            const float ease = t*t*(3.0f-2.0f*t);
            GetCamera().SetPosition(LerpVector3(zoomCamera.GetPosition(),GetCamera().GetPosition(),ease));
            GetCamera().SetTarget(LerpVector3(zoomCamera.GetTarget(),GetCamera().GetTarget(),ease));
            GetCamera().SetFieldOfView(RELEASE_CAMERA_FIELD_OF_VIEW_DEGREES +
                (42.0f-RELEASE_CAMERA_FIELD_OF_VIEW_DEGREES)*ease);
        }
        m_isReleaseCameraActive = true;
        return;
    }
    if (m_isReleaseCameraActive)
    {
        m_isReleaseCameraActive = false;
        GetCamera().SetFieldOfView(42.0f);
        m_cameraController.SetBatterView(m_isSelectedBatterRightHanded, GetReleasePoint3D());
        m_cameraController.ResetLookTarget(GetBatterEyeDesiredLookTarget());
    }
    // 初心者モードではWASDを打撃枠専用にし、自由カメラとの同時操作を防ぐ。
    if (UsesAutomaticBattingSelection() && m_battingControlMode == BattingControlMode::NineGrid)
    {
        ApplyDebugCamera(deltaTime);
        return;
    }
    const PitchCameraFrameData frame = {
        GetBatterEyeDesiredLookTarget(),
        GetReleasePoint3D(),
        std::sqrt(LengthSquared(m_rockState.velocity)),
    };
    m_cameraController.Update(
        deltaTime,
        GetCamera(),
        frame,
        STRIKE_ZONE_Z_METERS,
        BATTER_EYE_SIDE_X_METERS);
}

void PitchDebugScene::ApplyDebugCamera(float deltaTime)
{
    if (m_manualCameraView != ManualCameraView::Original)
    {
        ApplyManualCamera();
        return;
    }
    const PitchCameraFrameData frame = {
        GetBatterEyeDesiredLookTarget(),
        GetReleasePoint3D(),
        std::sqrt(LengthSquared(m_rockState.velocity)),
    };
    m_cameraController.Apply(
        GetCamera(),
        frame,
        STRIKE_ZONE_Z_METERS,
        BATTER_EYE_SIDE_X_METERS,
        deltaTime);
}

void PitchDebugScene::ApplyManualCamera()
{
    Camera& camera = GetCamera();
    camera.SetNearFar(0.04f, 420.0f);
    if (IsManualRearView())
    {
        const Vector3 release = GetReleasePoint3D();
        const float referenceX = GetCurrentPlayerProfile().throwHand == PitcherThrowHand::Left
            ? std::fabs(PitchCatalog::GetOhtaniProfile().releaseSideOffsetMeters) : release.x;
        camera.SetPosition(Vector3{referenceX + MANUAL_CAMERA_RIGHT_OFFSET_METERS,
            MANUAL_SIGN_BOTTOM_HEIGHT_METERS, release.z + MANUAL_CAMERA_DEPTH_OFFSET_METERS} + m_manualPitcherCameraOffset);
        camera.SetTarget({0.f, MANUAL_CATCHER_EYE_HEIGHT_METERS, CATCHER_Z_METERS});
        camera.SetFieldOfView(76.f);
        return;
    }
    if (m_manualCameraView == ManualCameraView::Catcher)
    {
        const Vector3 eye = {0.0f, MANUAL_CATCHER_EYE_HEIGHT_METERS, CATCHER_Z_METERS};
        camera.SetPosition(eye + m_manualCatcherCameraOffset);
        camera.SetTarget(GetReleasePoint3D() + m_manualCatcherCameraOffset);
        camera.SetFieldOfView(42.0f);
        return;
    }

    // リプレイと同じ顔位置を使用。通常カメラの操作状態は保持する。
    m_replayPitcherCameraYawDegrees = 0.0f;
    UpdateReplayPitcherOrbitTransform();
    Vector3 position = m_replayCameraPosition;
    if (m_manualCameraView == ManualCameraView::AboveRelease)
    {
        const Vector3 release = GetReleasePoint3D();
        position.x = release.x;
        position.y = release.y + MANUAL_RELEASE_CAMERA_ABOVE_METERS;
    }
    camera.SetPosition(position);
    camera.SetTarget(m_replayCameraLookTarget);
    camera.SetFieldOfView(REPLAY_PITCHER_CAMERA_FIELD_OF_VIEW_DEGREES);
}

void PitchDebugScene::ResetBatterEyeLookTarget()
{
    m_cameraController.ResetLookTarget(GetReleasePoint3D());
}

void PitchDebugScene::ResetReplayCameraState()
{
    m_isReplayBroadcastFollowingBall = false;
    // カメラを切り替えた時は、前の投手後方映像で使ったホームラン固定状態を持ち越さない
    m_isReplayHomeRunCameraFrozen = false;
    m_replayHomeRunCameraFreezeTimerSeconds = 0.0f;

    if (m_replayCameraMode == ReplayCameraMode::Catcher)
    {
        m_replayCameraPosition = {
            0.0f,
            REPLAY_CATCHER_CAMERA_HEIGHT_METERS,
            CATCHER_Z_METERS + 0.72f,
        };
        m_replayCameraLookTarget = GetReleasePoint3D();
        GetCamera().SetFieldOfView(40.0f);
    }
    else
    {
        // 左右どちらの投手でも、切り替え直後はマシン前面の縦中心へ戻す。
        m_replayPitcherCameraYawDegrees = 0.0f;
        UpdateReplayPitcherOrbitTransform();
        GetCamera().SetFieldOfView(REPLAY_PITCHER_CAMERA_FIELD_OF_VIEW_DEGREES);
    }

    GetCamera().SetPosition(m_replayCameraPosition);
    GetCamera().SetTarget(m_replayCameraLookTarget);
    // ホームラン後の着地まで描けるよう、通常投球より遠い外野側もクリップしない設定にする
    GetCamera().SetNearFar(0.04f, 420.0f);
}

void PitchDebugScene::UpdateReplayPitcherOrbitTransform()
{
    m_replayCameraLookTarget = {
        0.0f,
        STRIKE_ZONE_CENTER_HEIGHT_METERS,
        STRIKE_ZONE_Z_METERS,
    };

    const Vector3 releasePoint = GetReleasePoint3D();
    // 射出口の枠と近クリップ面に余裕を持たせ、箱の内側へ入り込ませない。
    const float zeroDegreeCameraZ =
        releasePoint.z + (std::max)(0.12f, REPLAY_PITCHER_CAMERA_FRONT_OFFSET_METERS);
    const float horizontalOrbitRadius =
        m_replayCameraLookTarget.z - zeroDegreeCameraZ;
    constexpr float DEGREES_TO_RADIANS = 3.1415926535f / 180.0f;
    const float yawRadians =
        m_replayPitcherCameraYawDegrees * DEGREES_TO_RADIANS;

    m_replayCameraPosition = {
        m_replayCameraLookTarget.x +
            std::cos(yawRadians) * REPLAY_PITCHER_CAMERA_CENTER_X_METERS +
            std::sin(yawRadians) * horizontalOrbitRadius,
        PITCHER_CAMERA_HEIGHT_METERS,
        m_replayCameraLookTarget.z +
            std::sin(yawRadians) * REPLAY_PITCHER_CAMERA_CENTER_X_METERS -
            std::cos(yawRadians) * horizontalOrbitRadius,
    };
}

void PitchDebugScene::ApplyReplayCamera(float deltaTime)
{
    const float safeDeltaTime = (std::max)(deltaTime, 0.0f);
    const Vector3 ballPosition = m_rockState.position;

    if (m_replayCameraMode == ReplayCameraMode::Catcher)
    {
        // 投球だけのリプレイでは投手方向を見続け、捕球直前に地面へ急旋回しないようにする
        const Vector3 desiredLookTarget = m_isBattedBallFlying
            ? ballPosition
            : GetReleasePoint3D();
        const float lookRate = std::clamp(1.0f - std::exp(-12.0f * safeDeltaTime), 0.0f, 1.0f);
        m_replayCameraLookTarget = LerpVector3(
            m_replayCameraLookTarget,
            desiredLookTarget,
            lookRate);
        GetCamera().SetPosition(m_replayCameraPosition);
        GetCamera().SetTarget(m_replayCameraLookTarget);
        return;
    }

    // ホームランがフェンスを越えた後は、ボールの再生だけを進めてカメラ位置と注視点をその場に固定する
    // UpdateReplay側の2秒タイマーが終わるまでSetPosition/SetTargetへ同じ値を渡し続ける
    if (m_isReplayHomeRunCameraFrozen)
    {
        GetCamera().SetPosition(m_replayCameraPosition);
        GetCamera().SetTarget(m_replayCameraLookTarget);
        return;
    }

    if (!m_isReplayBroadcastFollowingBall)
    {
        float orbitInput = 0.0f;
        if (Input::IsKeyDown('A')) { orbitInput -= 1.0f; }
        if (Input::IsKeyDown('D')) { orbitInput += 1.0f; }
        m_replayPitcherCameraYawDegrees +=
            orbitInput *
            REPLAY_PITCHER_CAMERA_ORBIT_SPEED_DEGREES_PER_SECOND *
            safeDeltaTime;
        UpdateReplayPitcherOrbitTransform();
    }

    GetCamera().SetPosition(m_replayCameraPosition);
    GetCamera().SetTarget(m_replayCameraLookTarget);
    if (!m_isReplayBroadcastFollowingBall &&
        m_isBattedBallFlying &&
        IsReplayBallOutsideCurrentView())
    {
        m_isReplayBroadcastFollowingBall = true;
    }

    if (!m_isReplayBroadcastFollowingBall)
    {
        return;
    }

    FollowBattedBall();
    m_replayCameraPosition = GetCamera().GetPosition();
    m_replayCameraLookTarget = GetCamera().GetTarget();
}

void PitchDebugScene::FollowBattedBall()
{
    // 本塁側の斜め上から固定方向で見る。位置と注視点を同じ量だけ平行移動する。
    const Vector3 offset{0.0f, 4.5f, 11.0f};
    GetCamera().SetPosition(m_rockState.position + offset);
    GetCamera().SetTarget(m_rockState.position);
}

bool PitchDebugScene::IsReplayBallOutsideCurrentView() const
{
    const float screenWidth = static_cast<float>(Renderer::GetScreenWidth());
    const float screenHeight = static_cast<float>(Renderer::GetScreenHeight());
    const float aspectRatio = screenWidth / (std::max)(screenHeight, 1.0f);
    const DirectX::XMMATRIX viewProjection =
        GetCamera().GetViewMatrix() * GetCamera().GetProjectionMatrix(aspectRatio);
    const DirectX::XMVECTOR worldPosition = DirectX::XMVectorSet(
        m_rockState.position.x,
        m_rockState.position.y,
        m_rockState.position.z,
        1.0f);
    const DirectX::XMVECTOR projected =
        DirectX::XMVector3TransformCoord(worldPosition, viewProjection);
    const float projectedX = DirectX::XMVectorGetX(projected);
    const float projectedY = DirectX::XMVectorGetY(projected);
    const float projectedZ = DirectX::XMVectorGetZ(projected);

    // 少し内側の92%を境界にし、高速球が完全に見えなくなる直前のフレームから追従を始める
    return projectedZ <= 0.0f || projectedZ >= 1.0f ||
        std::fabs(projectedX) >= 0.92f ||
        std::fabs(projectedY) >= 0.92f;
}

bool PitchDebugScene::IsReplayBallBeyondFence() const
{
    const Vector3 offset = m_rockState.position - m_battedBallOrigin;
    const float horizontalDistance = std::sqrt(
        offset.x * offset.x + offset.z * offset.z);
    if (horizontalDistance <= 0.0001f)
    {
        return false;
    }

    // -Zをセンター方向として現在位置の打球角度を求め、描画・衝突判定と同じ角度別距離を参照する
    constexpr float RADIANS_TO_DEGREES = 180.0f / 3.1415926535f;
    const float angleDegrees =
        std::atan2(offset.x, -offset.z) * RADIANS_TO_DEGREES;
    if (!BattedBallJudge::IsFairAngle(angleDegrees))
    {
        return false;
    }

    return horizontalDistance >=
        BattedBallJudge::GetFenceDistanceMeters(angleDegrees);
}

void PitchDebugScene::SetReplayHomeRunFenceCameraView()
{
    Vector3 outwardDirection = m_rockState.position - m_battedBallOrigin;
    outwardDirection.y = 0.0f;
    const float directionLength = std::sqrt(LengthSquared(outwardDirection));
    outwardDirection = (directionLength > 0.0001f)
        ? outwardDirection / directionLength
        : Vector3{ 0.0f, 0.0f, -1.0f };

    // 現在の打球角度に対応するフェンス面を求め、その18m内野側へ固定カメラを置く
    // ボール追従位置をそのまま止めないため、フェンスより外へカメラが回り込むこともない
    constexpr float RADIANS_TO_DEGREES = 180.0f / 3.1415926535f;
    const float angleDegrees = std::atan2(
        outwardDirection.x,
        -outwardDirection.z) * RADIANS_TO_DEGREES;
    const float fenceDistance =
        BattedBallJudge::GetFenceDistanceMeters(angleDegrees);
    const Vector3 fencePosition =
        m_battedBallOrigin + outwardDirection * fenceDistance;
    m_replayCameraPosition =
        fencePosition -
        outwardDirection * REPLAY_HOME_RUN_FENCE_CAMERA_INFIELD_OFFSET_METERS;
    m_replayCameraPosition.y = REPLAY_HOME_RUN_FENCE_CAMERA_HEIGHT_METERS;

    // フェンス上端と越えた瞬間のボールの中間へ視線を向け、両方を縦の画角へ収める
    m_replayCameraLookTarget = fencePosition;
    m_replayCameraLookTarget.y =
        (BattedBallJudge::FENCE_HEIGHT_METERS +
            (std::max)(m_rockState.position.y, BattedBallJudge::FENCE_HEIGHT_METERS)) *
        0.5f;
    GetCamera().SetFieldOfView(
        REPLAY_HOME_RUN_FENCE_CAMERA_FIELD_OF_VIEW_DEGREES);
    GetCamera().SetPosition(m_replayCameraPosition);
    GetCamera().SetTarget(m_replayCameraLookTarget);
}

bool PitchDebugScene::IsReplayBallOccludedByFenceFromCatcher() const
{
    if (!IsReplayBallBeyondFence())
    {
        return false;
    }

    // ボール上端までの視線がフェンス上端より下を通った時を「全体が見えなくなった」とみなする
    const Vector3 sightStart = m_replayCameraPosition;
    const Vector3 sightEnd =
        m_rockState.position + Vector3{ 0.0f, BASEBALL_REAL_RADIUS_METERS, 0.0f };
    constexpr float RADIANS_TO_DEGREES = 180.0f / 3.1415926535f;
    const auto getSignedFenceDistance = [this](const Vector3& position)
    {
        const Vector3 offset = position - m_battedBallOrigin;
        const float horizontalDistance = std::sqrt(
            offset.x * offset.x + offset.z * offset.z);
        const float angleDegrees =
            std::atan2(offset.x, -offset.z) * RADIANS_TO_DEGREES;
        if (!BattedBallJudge::IsFairAngle(angleDegrees))
        {
            return -1.0f;
        }
        return horizontalDistance -
            BattedBallJudge::GetFenceDistanceMeters(angleDegrees);
    };

    // 視線の始点がフェンス内、終点がフェンス外でなければ、間に遮るフェンス面はない
    if (getSignedFenceDistance(sightStart) >= 0.0f ||
        getSignedFenceDistance(sightEnd) < 0.0f)
    {
        return false;
    }

    // 曲面フェンスとの交点を二分探索し、その位置での視線の高さと3mのフェンス上端を比較する
    float insideRatio = 0.0f;
    float outsideRatio = 1.0f;
    constexpr int FENCE_SIGHT_INTERSECTION_SEARCH_STEPS = 16;
    for (int i = 0; i < FENCE_SIGHT_INTERSECTION_SEARCH_STEPS; ++i)
    {
        const float middleRatio = (insideRatio + outsideRatio) * 0.5f;
        const Vector3 middlePosition = sightStart +
            (sightEnd - sightStart) * middleRatio;
        if (getSignedFenceDistance(middlePosition) >= 0.0f)
        {
            outsideRatio = middleRatio;
        }
        else
        {
            insideRatio = middleRatio;
        }
    }

    const Vector3 fenceSightIntersection = sightStart +
        (sightEnd - sightStart) * outsideRatio;
    return fenceSightIntersection.y <= BattedBallJudge::FENCE_HEIGHT_METERS;
}

Vector3 PitchDebugScene::LerpVector3(const Vector3& from, const Vector3& to, float t) const
{
    const float clampedT = std::clamp(t, 0.0f, 1.0f);
    return from + (to - from) * clampedT;
}

float PitchDebugScene::SmoothStep01(float value) const
{
    const float t = std::clamp(value, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float PitchDebugScene::GetPitchProgressByZ(const Vector3& ballPosition) const
{
    const float travelDistance = (std::max)(STRIKE_ZONE_Z_METERS - RELEASE_Z_METERS, 0.0001f);
    return std::clamp((ballPosition.z - RELEASE_Z_METERS) / travelDistance, 0.0f, 1.0f);
}

Vector3 PitchDebugScene::GetTrajectoryPositionAtZ(float targetZ) const
{
    if (m_rockTrajectory.empty())
    {
        return { 0.0f, STRIKE_ZONE_CENTER_HEIGHT_METERS, targetZ };
    }

    for (size_t i = 1; i < m_rockTrajectory.size(); ++i)
    {
        const Vector3& previous = m_rockTrajectory[i - 1].position;
        const Vector3& current = m_rockTrajectory[i].position;
        const bool crossedForward = previous.z <= targetZ && current.z >= targetZ;
        const bool crossedBackward = previous.z >= targetZ && current.z <= targetZ;
        if (crossedForward || crossedBackward)
        {
            const float deltaZ = current.z - previous.z;
            const float ratio = (std::fabs(deltaZ) > 0.00001f)
                ? std::clamp((targetZ - previous.z) / deltaZ, 0.0f, 1.0f)
                : 0.0f;
            return previous + (current - previous) * ratio;
        }
    }

    // 指定Zが予測軌道の範囲外なら、近い端点を返す
    const Vector3& first = m_rockTrajectory.front().position;
    const Vector3& last = m_rockTrajectory.back().position;
    return (std::fabs(targetZ - first.z) < std::fabs(targetZ - last.z)) ? first : last;
}

Vector3 PitchDebugScene::GetPredictedContactPoint3D() const
{
    const float contactZ = STRIKE_ZONE_Z_METERS - BATTER_EYE_CONTACT_POINT_BEFORE_PLATE_METERS;
    return GetTrajectoryPositionAtZ(contactZ);
}

Vector3 PitchDebugScene::GetBatterEyeDesiredLookTarget() const
{
    const Vector3 releasePoint = GetReleasePoint3D();

    // 接触後は予測打点ではなく、実際に飛んでいる打球を追う
    // ヒットストップ中も同じ位置を返すため、停止中に視線だけが飛ぶことはない
    const BattingResult battingResult = m_battingSystem.GetResult();
    const bool hasBattedBallResult =
        battingResult == BattingResult::Fair ||
        battingResult == BattingResult::Foul;
    if (m_isBattedBallFlying || (m_isWaitingAfterPitch && hasBattedBallResult))
    {
        return m_rockState.position;
    }

    if (!m_isPitching && m_pitchTimer <= 0.001f)
    {
        return releasePoint;
    }

    if (!m_isPitching)
    {
        return GetPredictedContactPoint3D();
    }

    const Vector3 ballPosition = m_rockState.position;
    const float progress = GetPitchProgressByZ(ballPosition);
    const float contactBlendRange = (std::max)(BATTER_EYE_CONTACT_BLEND_END_PROGRESS - BATTER_EYE_CONTACT_BLEND_START_PROGRESS, 0.0001f);
    const float contactBlend = SmoothStep01((progress - BATTER_EYE_CONTACT_BLEND_START_PROGRESS) / contactBlendRange);

    // ホーム手前では、完全追従ではなく予測打点へ混ぜ
    // contactBlendが0ならボール、1なら予測打点を見
    return LerpVector3(ballPosition, GetPredictedContactPoint3D(), contactBlend);
}
}
