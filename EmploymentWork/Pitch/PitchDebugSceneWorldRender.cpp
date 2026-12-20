#include "Pitch/PitchDebugScene.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Rendering/ObjModel.h"
#include "Pitch/BaseballField.h"
#include "Pitch/BattingCenter.h"
#include "Pitch/PitchAssetCache.h"
#include "Pitch/PitchModeStrategy.h"
#include "Pitch/PitchVisualConstants.h"

namespace PitchScenes
{
namespace
{
    constexpr float BAT_SWING_LOAD_END_PROGRESS = 0.16f;
    constexpr float BAT_SWING_SLOT_PROGRESS = 0.30f;
    constexpr float BAT_SWING_TURN_PROGRESS = 0.41f;
    constexpr float BAT_SWING_IMPACT_PROGRESS = 0.50f;
    constexpr float BAT_SWING_EXTENSION_END_PROGRESS = 0.74f;

    void DrawPitchSparkle(float x, float y, float size, float opacity)
    {
        Renderer::DrawFilledCircle(x, y, size * 0.70f, 1.0f, 0.54f, 0.18f, opacity * 0.28f, 12);
        Renderer::DrawLine(x - size * 0.68f, y, x + size * 0.68f, y,
            size * 0.18f, 1.0f, 0.86f, 0.43f, opacity);
        Renderer::DrawLine(x, y - size, x, y + size,
            size * 0.18f, 1.0f, 0.94f, 0.70f, opacity);
    }

    float GetBatterBoxXSign(bool isRightHandedBatter)
    {
        // この球場の座標では右打席が+X、左打席が-X。
        return isRightHandedBatter ? 1.0f : -1.0f;
    }

    // バットは打席側からホームベースを横切るため、振り抜くX方向は打席側と反対の符号になる
    // 右打者は-Xへ、左打者は+Xへ進み、同じ軌道を左右反転した動きになる
    float GetSwingAcrossPlateXSign(bool isRightHandedBatter)
    {
        return -GetBatterBoxXSign(isRightHandedBatter);
    }

    // 正規化済みの2方向を球面補間し、バット先端を一定半径の円弧に沿って回す
    // 通常の線形補間では反対向きに近いベクトル同士が中央で短くなり、方向が急に跳ねるため使わない
    Vector3 SlerpBatDirection(const Vector3& from, const Vector3& to, float ratio)
    {
        const float safeRatio = std::clamp(ratio, 0.0f, 1.0f);
        const float dot = std::clamp(
            from.x * to.x + from.y * to.y + from.z * to.z,
            -1.0f,
            1.0f);

        // ほぼ同じ向きなら球面補間のsin(theta)が0に近づくため、正規化した線形補間へ切り替える
        if (dot > 0.9995f)
        {
            const Vector3 blended = from + (to - from) * safeRatio;
            const float lengthSquared = LengthSquared(blended);
            return (lengthSquared > 0.000001f)
                ? blended / std::sqrt(lengthSquared)
                : from;
        }

        if (dot < -0.9995f)
        {
            const Vector3 reference = (std::fabs(from.y) < 0.9f)
                ? Vector3{ 0.0f, 1.0f, 0.0f }
                : Vector3{ 1.0f, 0.0f, 0.0f };
            Vector3 perpendicular = {
                from.y * reference.z - from.z * reference.y,
                from.z * reference.x - from.x * reference.z,
                from.x * reference.y - from.y * reference.x,
            };
            const float perpendicularLengthSquared = LengthSquared(perpendicular);
            if (perpendicularLengthSquared > 0.000001f)
            {
                perpendicular = perpendicular / std::sqrt(perpendicularLengthSquared);
            }
            const float angle = 3.1415926535f * safeRatio;
            return from * std::cos(angle) + perpendicular * std::sin(angle);
        }

        const float angle = std::acos(dot);
        const float inverseSinAngle = 1.0f / std::sin(angle);
        const float fromWeight = std::sin((1.0f - safeRatio) * angle) * inverseSinAngle;
        const float toWeight = std::sin(safeRatio * angle) * inverseSinAngle;
        return from * fromWeight + to * toWeight;
    }
}

void PitchDebugScene::DrawDebugView() const
{
    const float width = static_cast<float>(Renderer::GetScreenWidth());

    const float height = static_cast<float>(Renderer::GetScreenHeight());

    const PitchSetting& setting = GetCurrentPitchSetting();

    Renderer::PrepareSunShadows(STRIKE_ZONE_Z_METERS);
    for (int cascade = 0; cascade < 2; ++cascade)
    {
        Renderer::BeginSunShadowPass(cascade);
        BaseballFieldRenderer::Draw(STRIKE_ZONE_Z_METERS, true, -1, &m_centerActivity);
        DrawPitchingMachine3D(1.0f);
        if (!CanChangeSelectedPlayer() && !m_isBatterSelectionActive)
        {
            DrawRockModel3D(setting);
            DrawBaseballBat3D();
        }
    }
    Renderer::EndSunShadowPass();

    // 空の上部を青く、地平線を淡くして球場の距離感をつくる。
    Renderer::DrawSkyGradient(width,height);

    DrawSimpleField3D();

    if (m_batterBoxIntroRemainingSeconds > BATTER_BOX_FADE_SECONDS)
    {
        DrawBaseballBat3D();
        BaseballFieldRenderer::DrawNets(STRIKE_ZONE_Z_METERS, m_centerActivity);
        const float scale = (std::min)(width / 1280.0f, height / 720.0f);
        const float fadePhase = m_batterBoxIntroRemainingSeconds / BATTER_BOX_FADE_SECONDS;
        const float alpha = SmoothStep01(fadePhase - 1.0f);
        Renderer::DrawFilledRect(28 * scale, height - 74 * scale, 108 * scale, 42 * scale,
            0.025f, 0.09f, 0.13f, 0.85f * alpha);
        Renderer::DrawTextUtf8(42 * scale, height - 70 * scale,
            m_isSelectedBatterRightHanded ? "右打席" : "左打席", 24 * scale, 1, 0.96f, 0.83f, alpha);
        if (fadePhase < 2.f)
            Renderer::DrawFilledRect(0,0,width,height,0,0,0,1.f-alpha);
        return;
    }

    if (m_isReplayActive)
    {
        // リプレイはテレビ映像として見やすくするため、照準・投球予測・通常操作HUDを隠す
        DrawReplayPitchTrail3D(setting);
        DrawBattedBallTrail3D();
        DrawRockModel3D(setting);
        DrawBaseballBat3D();
        DrawStrikeZone3D();

        // 半透明の箱を先に描くと深度バッファが球と軌道を隠すため、投手後方カメラだけは3D要素の最後に重ね
        // 透明度7%ならマシンの場所と射出口を確認しつつ、内側を通る白球と軌道線をはっきり見られ
        if (m_replayCameraMode == ReplayCameraMode::PitcherHigh)
        {
            DrawPitchingMachine3D(0.07f);
        }

        BaseballFieldRenderer::DrawNets(STRIKE_ZONE_Z_METERS, m_centerActivity);
        DrawBattedBallOutcomeOverlay(width, height);
        DrawReplayHud(width, height);
        DrawHomeRunCelebration(width, height);
        return;
    }

    if (CanChangeSelectedPlayer() || m_isBatterSelectionActive)
    {
        DrawPitchingMachine3D(0.35f);
        BaseballFieldRenderer::DrawNets(STRIKE_ZONE_Z_METERS, m_centerActivity);
        if (m_isBatterSelectionActive) DrawBatterSelectionOverlay(width, height);
        else DrawPlayerSelectionOverlay(width, height);
        return;
    }

    if (IsQuiz())
    {
        if (IsZoneQuiz()) DrawStrikeZone3D();
        DrawRockModel3D(setting);
        BaseballFieldRenderer::DrawNets(STRIKE_ZONE_Z_METERS, m_centerActivity);
        return;
    }
    if (m_showAnalysis && m_pitchMode->ShowsTrajectoryPreview() && !m_isBattedBallFlying)
    {
        DrawMagnusTrajectory3D(setting);
    }
    DrawBattedBallTrail3D();
    DrawRockModel3D(setting);
    DrawBaseballBat3D();
    // 投球中はストライクゾーンだけを描画する。
    if (!m_isBattedBallFlying)
    {
        DrawStrikeZone3D();
    }
    BaseballFieldRenderer::DrawNets(STRIKE_ZONE_Z_METERS, m_centerActivity);
    if (!IsPitchSpinCloseUpActive()) DrawPitchEffects(GetCamera());
    if (!m_showAnalysis)
    {
        DrawBroadcastHud(width, height);
        if (UsesMouseMeetCursor() && !m_isReplayActive) DrawBatterEyeWipe(width, height);
        DrawPlayFeedback(width, height);
        DrawHomeRunCelebration(width, height);
        return;
    }
    const bool revealPitchInformation = ShouldRevealPitchInformation();
    // 3D空間の距離感はDrawSimpleField3Dの実寸グラウンドで確認する
    DrawPitchPath(setting);
    if (revealPitchInformation && m_showAnalysis)
    {
        // 球種名・球速・回転情報と選択中タブは、投球結果が出た後にまとめて公開する
        DrawPhysicsPanel(width, height, setting);
        DrawMovementIndicator(setting);
        DrawPitchTypeSelector(width, height);
    }
    DrawBattingHud(width, height);
    DrawFieldLabels(width, height);
    if (m_showAnalysis) DrawBatterEyeWipe(width, height);
    // 自動打撃2モードでは球種を隠している間も、選択中の選手名と変更操作だけは画面上部へ表示する
    DrawPlayerSelectorHud(width, height);
    DrawGameStatusHud(width, height);
    DrawBattedBallOutcomeOverlay(width, height);
    DrawPlayFeedback(width, height);
    DrawHomeRunCelebration(width, height);
    // 必要になった場合は DrawProgressMeter(width, height); を戻すだけで再表示できる
}

void PitchDebugScene::DrawPitchEffects(const Camera& camera) const
{
    const bool homeRunFlight = m_isBattedBallFlying && m_homeRunCelebrationStarted;
    if (!m_feedbackEnabled || (!m_isPitching && !homeRunFlight) || m_isReplayActive) return;
    const auto& trail = homeRunFlight ? m_battedBallTrail : m_pitchEffectTrail;
    if (m_isStrikeout && trail.empty()) return;

    const char* pitchName = GetCurrentPitchSetting().name;
    const bool straight = std::strcmp(pitchName, "FAST") == 0 || std::strstr(pitchName, "-FAST") != nullptr;
    const bool breakingBall = !homeRunFlight && !straight;
    bool redBreakingEffect = m_isStrikeout && breakingBall;
    if (!m_isStrikeout && breakingBall)
    {
        const Vector3 release = GetReleasePoint3D();
        const Vector3 arrival = GetTrajectoryPositionAtZ(STRIKE_ZONE_Z_METERS);
        const float totalDistanceSquared = LengthSquared(arrival - release);
        const float ratio = std::clamp(BREAKING_BALL_RED_EFFECT_DISTANCE_RATIO, 0.0f, 1.0f);
        redBreakingEffect = totalDistanceSquared > 0.000001f &&
            LengthSquared(m_rockState.position - release) >= totalDistanceSquared * ratio * ratio;
    }
    const Vector3 breakingColor = m_isStrikeout ? Vector3{1.0f, 0.50f, 0.22f} : Vector3{1.0f, 0.12f, 0.12f};
    const Vector3 color = homeRunFlight ? Vector3{1.0f, 0.72f, 0.20f}
        : (redBreakingEffect ? breakingColor : Vector3{0.30f, 0.78f, 1.0f});
    using namespace DirectX;
    const float width = static_cast<float>(Renderer::GetScreenWidth()), height = static_cast<float>(Renderer::GetScreenHeight());
    const auto projection = camera.GetProjectionMatrix(width / height);
    const auto vp = camera.GetViewMatrix() * projection;
    const auto project = [&](const Vector3& p, XMFLOAT4& clip) {
        XMStoreFloat4(&clip, XMVector4Transform(XMVectorSet(p.x, p.y, p.z, 1), vp));
        if (clip.w <= 0.1f || clip.z < 0) return false;
        clip.x = (clip.x / clip.w * 0.5f + 0.5f) * width;
        clip.y = (0.5f - clip.y / clip.w * 0.5f) * height;
        return true;
    };
    // 残像の位置は実際に通った軌道のみを使用する。
    const float distanceLimit = m_isStrikeout ? 6.5f : 2.4f;
    const float effectScale = m_isStrikeout ? height / 720.0f : 1.0f;
    const float peakOpacity = m_isStrikeout ? 0.95f : 0.72f;
    const float glowOpacity = m_isStrikeout ? 0.50f : 0.30f;
    const float coreWidth = m_isStrikeout ? 4.0f : 2.0f;
    const Vector3 ballPosition = GetRenderedPitchPosition();
    Vector3 newer = ballPosition;
    float distance = 0.0f;
    for (auto point = trail.rbegin(); point != trail.rend(); ++point)
    {
        const Vector3 older = *point;
        if (m_isPitching && older.z > ballPosition.z) continue;
        const Vector3 end = newer;
        newer = older;
        const float segmentLength = std::sqrt(LengthSquared(end - older));
        if (segmentLength <= 0.0001f) continue;
        distance += segmentLength;
        if (distance > distanceLimit) break;
        const float opacity = (1.0f - distance / distanceLimit) * peakOpacity;
        XMFLOAT4 pa, pb;
        if (!project(older, pa) || !project(end, pb)) continue;
        // 距離が離れても残像が1px未満に潰れない、先細りの二重ストリーク。
        Renderer::DrawLine(pa.x, pa.y, pb.x, pb.y, (3.0f + opacity * 7.0f) * effectScale,
            color.x, color.y, color.z, opacity * glowOpacity);
        Renderer::DrawLine(pa.x, pa.y, pb.x, pb.y, (1.3f + opacity * coreWidth) * effectScale,
            color.x, color.y, color.z, opacity);
    }
    XMFLOAT4 clip;
    if (!project(ballPosition, clip)) return;
    if (m_isStrikeout)
    {
        const float ballRadius = BASEBALL_REAL_RADIUS_METERS * height * 0.5f *
            XMVectorGetY(projection.r[1]) / clip.w;
        // 投手視点で軌跡の奥行きが詰まって見える場合も、残像の先端が分かるようにする。
        for (int layer = 3; layer > 0; --layer)
        {
            Renderer::DrawFilledCircle(clip.x, clip.y, ballRadius + layer * 3.0f * effectScale,
                color.x, color.y, color.z, 0.30f / layer, 24);
        }
        if (breakingBall)
        {
            // 球が通った位置を起点に、少しずつ外へ広がって消える光を描く。
            constexpr int sparkleCount = 6;
            const size_t historyLength = (std::min)(trail.size() - 1, size_t{10});
            for (int i = 0; i < sparkleCount; ++i)
            {
                const float age = std::fmod(m_pitchTimer * 6.0f + static_cast<float>(i) / sparkleCount, 1.0f);
                const size_t behind = static_cast<size_t>(age * historyLength);
                XMFLOAT4 origin;
                if (!project(trail[trail.size() - 1 - behind], origin)) continue;
                const float angle = static_cast<float>(i) * 2.39996f + m_pitchTimer * 2.0f;
                const float spread = ballRadius + (5.0f + age * 24.0f) * effectScale;
                const float brightness = std::sin(age * 3.14159265f);
                const float size = (2.5f + brightness * (i % 2 == 0 ? 5.0f : 3.0f)) * effectScale;
                DrawPitchSparkle(origin.x + std::cos(angle) * spread, origin.y + std::sin(angle) * spread,
                    size, brightness);
            }
        }
        return;
    }
    const float x = clip.x;
    const float y = clip.y;
    const float radius = std::clamp(90.0f / clip.w, 3.0f, 12.0f);
    for (int ring = 0; ring < 3; ++ring)
        for (int segment = 0; segment < 24; ++segment)
        {
            const float a = segment * 6.2831853f / 24, b = (segment + 1) * 6.2831853f / 24;
            const float r = radius + 2 + ring * 2;
            Renderer::DrawLine(x + std::cos(a) * r, y + std::sin(a) * r,
                x + std::cos(b) * r, y + std::sin(b) * r, 1.3f, color.x, color.y, color.z,
                0.25f / (ring + 1));
        }
}

int PitchDebugScene::GetFlashingScoreBoardIndex() const
{
    float flashTime = m_battedBallFlightTimer;
    if (m_isReplayActive)
    {
        // 最終フレームの保持中も、再生時刻に合わせて点滅を進める。
        if (m_replayBoardResultTimeSeconds < 0.0f) return -1;
        flashTime = m_replayPlaybackTimeSeconds - m_replayBoardResultTimeSeconds;
    }
    else if (!m_canSkipAfterFarWall)
    {
        return -1;
    }

    constexpr float period = BattingCenter::SIGN_FLASH_PERIOD;
    if (flashTime < 0.0f || std::fmod(flashTime, period) >= period * 0.5f) return -1;

    const auto& targets = BattingCenter::Targets();
    const auto match = std::find_if(targets.begin(), targets.end(), [this](const BattingCenter::Target& target)
    {
        return target.result == m_realBaseballBoardResult;
    });
    return match != targets.end() ? static_cast<int>(match - targets.begin()) : -1;
}

void PitchDebugScene::DrawSimpleField3D() const
{
    // 本塁の尖った角を基準に、実寸の芝・土・白線・塁・マウンド・外野フェンスを1バッチで描く
    BaseballFieldRenderer::Draw(STRIKE_ZONE_Z_METERS, false, GetFlashingScoreBoardIndex(), &m_centerActivity);
    BaseballFieldRenderer::DrawNeighborBays(STRIKE_ZONE_Z_METERS, m_centerActivity, m_assets);
    DrawMachinePitchLabel();

    // 投手後方リプレイでは球と軌道を先に描いてから半透明のマシンを重ねるため、ここでの描画を見送る
    // 通常プレイと捕手目線リプレイでは、従来どおり不透明なマシンをフィールドと一緒に描く
    if (!m_isReplayActive || m_replayCameraMode != ReplayCameraMode::PitcherHigh)
    {
        DrawPitchingMachine3D(1.0f);
    }

    // 捕手目線では簡易目印がカメラのすぐ近くに来るため、描画を省く。
    if (!m_isReplayActive && !ShowingZoneReplay() && m_manualCameraView != ManualCameraView::Catcher)
    {
        Renderer::DrawCube({ 0.0f, STRIKE_ZONE_CENTER_HEIGHT_METERS, CATCHER_Z_METERS }, { 0.42f, 0.70f, 0.08f }, 0.08f, 0.10f, 0.12f, 0.85f);
    }
}

void PitchDebugScene::DrawPitchingMachine3D(float opacity) const
{
    if (!m_pitchingMachineVisible) return;
    // 呼び出し側から範囲外の値が渡っても描画合成を壊さないよう、透明度を0～1へ収める
    const float safeOpacity = std::clamp(opacity, 0.0f, 1.0f);

    // 本体と映像は共通設定のサイズを使い、高いリリース位置でも上部に余裕を持たせる。
    // 寸法は打球当たり判定と共通化し、見た目と衝突位置がずれないようにする
    const float machineBottomY = BaseballFieldDimensions::PITCHER_MOUND_HEIGHT_METERS;

    // +Zが本塁方向。本体の前面をリリースZへ揃え、本体だけを投手板側へ伸ばす
    const Vector3 releasePoint = GetReleasePoint3D();
    const Vector3 machineCenter = {
        0.0f,
        machineBottomY + PITCHING_MACHINE_SIDE_METERS * 0.5f,
        releasePoint.z - PITCHING_MACHINE_SIDE_METERS * 0.5f,
    };

    Renderer::DrawCube(
        machineCenter,
        { PITCHING_MACHINE_SIDE_METERS, PITCHING_MACHINE_SIDE_METERS, PITCHING_MACHINE_SIDE_METERS },
        0.075f,
        0.115f,
        0.155f,
        safeOpacity);

    constexpr float FRONT_PANEL_SIZE_METERS = PITCHING_MACHINE_SIDE_METERS - 0.22f;
    const float frontPanelCenterZ =
        releasePoint.z + PITCHING_MACHINE_FRONT_PANEL_DEPTH_METERS * 0.5f;
    Renderer::DrawCube(
        { 0.0f, machineCenter.y, frontPanelCenterZ },
        { FRONT_PANEL_SIZE_METERS, FRONT_PANEL_SIZE_METERS, PITCHING_MACHINE_FRONT_PANEL_DEPTH_METERS },
        0.16f,
        0.22f,
        0.28f,
        safeOpacity);

    #include "PitcherScreen.inl"
    // 選手の全球種の設定値を囲む共通の射出口。選択中の球種には依存しない。
    // 余白はボール半径（約3.65cm）より大きく取り、端のリリースも枠で隠さない。
    constexpr float OPENING_MARGIN_METERS = 0.08f;
    constexpr float OPENING_MIN_SIZE_METERS = 0.23f;
    constexpr float OPENING_DEPTH_METERS = 0.026f;
    constexpr float OPENING_FRAME_THICKNESS_METERS = 0.045f;
    constexpr float OPENING_FRAME_DEPTH_METERS = 0.038f;
    const auto& profile = PitchCatalog::GetPlayerProfile(m_playerIndex);
    // 実際の共通リリース位置も必ず範囲内へ含める。
    float minX = releasePoint.x, maxX = releasePoint.x;
    float minY = releasePoint.y, maxY = releasePoint.y;
    const float handSign = m_pitcherThrowHand == PitcherThrowHand::Right ? 1.0f : -1.0f;
    for (size_t i = 0; i < profile.pitchCount; ++i)
    {
        const float x = handSign * std::fabs(profile.pitches[i].releaseSideOffsetMeters);
        const float y = (std::max)(profile.pitches[i].releaseHeightMeters, 0.10f);
        minX = (std::min)(minX, x); maxX = (std::max)(maxX, x);
        minY = (std::min)(minY, y); maxY = (std::max)(maxY, y);
    }
    const float openingX = (minX + maxX) * 0.5f;
    const float openingY = (minY + maxY) * 0.5f;
    const float openingWidth = (std::max)(OPENING_MIN_SIZE_METERS, maxX - minX + OPENING_MARGIN_METERS * 2.0f);
    const float openingHeight = (std::max)(OPENING_MIN_SIZE_METERS, maxY - minY + OPENING_MARGIN_METERS * 2.0f);
    const float openingCenterZ =
        releasePoint.z + 0.091f + OPENING_DEPTH_METERS * 0.5f;
    Renderer::DrawCube(
        { openingX, openingY, openingCenterZ },
        { openingWidth, openingHeight, OPENING_DEPTH_METERS },
        0.006f, 0.008f, 0.010f, safeOpacity);

    // 枠も同じ矩形から計算し、内側へはみ出さないようにする。
    const float frameWidth = openingWidth + OPENING_FRAME_THICKNESS_METERS * 2.0f;
    const float frameOffsetX = (openingWidth + OPENING_FRAME_THICKNESS_METERS) * 0.5f;
    const float frameOffsetY = (openingHeight + OPENING_FRAME_THICKNESS_METERS) * 0.5f;
    const float openingFrameCenterZ =
        releasePoint.z + 0.091f + OPENING_FRAME_DEPTH_METERS * 0.5f;
    for (float sign : { -1.0f, 1.0f })
    {
        Renderer::DrawCube(
            { openingX, openingY + sign * frameOffsetY, openingFrameCenterZ },
            { frameWidth, OPENING_FRAME_THICKNESS_METERS, OPENING_FRAME_DEPTH_METERS },
            0.48f, 0.54f, 0.60f, safeOpacity);
        Renderer::DrawCube(
            { openingX + sign * frameOffsetX, openingY, openingFrameCenterZ },
            { OPENING_FRAME_THICKNESS_METERS, openingHeight, OPENING_FRAME_DEPTH_METERS },
            0.48f, 0.54f, 0.60f, safeOpacity);
    }
}

void PitchDebugScene::DrawMagnusTrajectory3D(const PitchSetting& setting) const
{
    if (m_rockTrajectory.size() < 2)
    {
        return;
    }

    for (size_t i = 1; i < m_rockTrajectory.size(); ++i)
    {
        const Vector3& previous = m_rockTrajectory[i - 1].position;

        const Vector3& current = m_rockTrajectory[i].position;

        Renderer::DrawDebugLine3D(previous, current, setting.r, setting.g, setting.b, 1.0f);
    }
}

void PitchDebugScene::DrawReplayPitchTrail3D(const PitchSetting& setting) const
{
    if (!m_isReplayActive || m_replaySamples.size() < 2)
    {
        return;
    }

    // リプレイ末尾の静止時間に入っても、記録された最後の投球軌道はそのまま残す
    const float visibleTime = std::clamp(
        m_replayPlaybackTimeSeconds,
        0.0f,
        m_replaySamples.back().timeSeconds);

    bool hasPreviousPitchPoint = false;
    Vector3 previousPitchPoint = {};
    float previousPitchTime = 0.0f;

    const auto drawPitchSegment = [this, &setting](const Vector3& from, const Vector3& to)
    {
        DrawThickDebugLine3D(
            from,
            to,
            3,
            0.0035f,
            (std::max)(setting.r, 0.30f),
            (std::max)(setting.g, 0.72f),
            (std::max)(setting.b, 0.92f),
            0.94f);
    };

    for (const ReplaySample& sample : m_replaySamples)
    {
        if (sample.timeSeconds > visibleTime)
        {
            break;
        }

        if (sample.isPitching && !sample.isBattedBall)
        {
            if (hasPreviousPitchPoint)
            {
                drawPitchSegment(previousPitchPoint, sample.ballState.position);
            }
            previousPitchPoint = sample.ballState.position;
            previousPitchTime = sample.timeSeconds;
            hasPreviousPitchPoint = true;
            continue;
        }

        if (hasPreviousPitchPoint)
        {
            drawPitchSegment(previousPitchPoint, sample.ballState.position);
            return;
        }
    }

    // 再生時刻が2つの記録サンプルの間なら、補間済みの現在ボール位置まで線を伸ばす
    if (hasPreviousPitchPoint &&
        m_isPitching &&
        visibleTime > previousPitchTime + 0.000001f)
    {
        drawPitchSegment(previousPitchPoint, m_rockState.position);
    }
}

float PitchDebugScene::GetBaseballRealSizeScale(const ObjModel* baseballModel) const
{
    if (baseballModel == nullptr)
    {
        return 1.0f;
    }

    // 読み込んだFBX/OBJの現在直径。モデル元サイズが変わっても、この値から実寸へ合わせる
    const float loadedModelDiameter = baseballModel->GetLocalDiameter();
    return (loadedModelDiameter > 0.0001f)
        ? BASEBALL_REAL_DIAMETER_METERS / loadedModelDiameter
        : 1.0f;
}

DirectX::XMMATRIX PitchDebugScene::CreateBaseballVisualWorldMatrix(
    const PitchSetting& setting,
    const Vector3& position,
    float modelScale,
    float spinAngleRadians) const
{
    // 縫い目の初期姿勢と回転軸をワールド座標で決め、どのカメラからも同じ姿勢を描く。
    const bool cutter = PitchNameContains(setting, "CUTTER");
    const bool sliderOrSweeper = PitchNameContains(setting, "SLIDER") || PitchNameContains(setting, "SWEEPER");
    const bool twoSeamOrSinker = PitchNameContains(setting, "TWO") || PitchNameContains(setting, "SINKER");
    const bool fourSeamGrip =
        cutter || PitchNameContains(setting, "FAST") || PitchNameContains(setting, "FOUR");
    const float movementAngle = GetPitcherAdjustedMovementAngleDegrees(setting.physics.spinAxisDegrees);
    const float spinDirectionDeltaRadians = DegreesToRadians(
        GetSignedMovementAngleDeltaDegrees(BASEBALL_MODEL_REFERENCE_SPIN_AXIS_DEGREES, movementAngle));
    Vector3 axis = NormalizeVector3OrFallback(m_pitchAngularVelocityAtRelease, {1, 0, 0});
    if (twoSeamOrSinker)
    {
        // 投手は+Zを見る。球の左上を本塁へ押すときのトルクの向きを描画軸にする。
        constexpr Vector3 upperLeftOffset{-1.0f, 1.0f, 0.0f};
        constexpr Vector3 pushTowardPlate{0.0f, 0.0f, 1.0f};
        axis = Cross(upperLeftOffset, pushTowardPlate);
    }
    else if (cutter || sliderOrSweeper)
    {
        const Vector3 transverseAxis = GetSpinAxisFromMovementAngleDegrees(movementAngle);
        const float minTransverseSpin = cutter ? BASEBALL_CUTTER_MIN_VISUAL_TRANSVERSE_SPIN : 0.0f;
        const float maxTransverseSpin = cutter
            ? BASEBALL_CUTTER_MAX_VISUAL_TRANSVERSE_SPIN
            : BASEBALL_SLIDER_SWEEPER_MAX_VISUAL_TRANSVERSE_SPIN;
        const float transverseSpin = std::clamp(setting.physics.spinEfficiency, minTransverseSpin, maxTransverseSpin);

        // 右投手を基準とする。-Zまわりでは右端が下へ、底が左へ流れる。
        const float gyroSpin = std::sqrt(1.0f - transverseSpin * transverseSpin);
        const float signedGyro = m_pitcherThrowHand == PitcherThrowHand::Right ? -gyroSpin : gyroSpin;
        axis = transverseAxis * transverseSpin + Vector3{0.0f, 0.0f, signedGyro};
    }
    const DirectX::XMVECTOR visualSpinAxis = DirectX::XMVectorSet(axis.x, axis.y, axis.z, 0.0f);

    // ストレートとカットボールはフォーシームの縫い目の向きから回し始める。
    const DirectX::XMMATRIX initialRotationMatrix = DirectX::XMMatrixRotationRollPitchYaw(
        DegreesToRadians(fourSeamGrip
            ? BASEBALL_FOUR_SEAM_INITIAL_ROTATION_X_DEGREES
            : BASEBALL_MODEL_INITIAL_ROTATION_X_DEGREES),
        DegreesToRadians(fourSeamGrip
            ? BASEBALL_FOUR_SEAM_INITIAL_ROTATION_Y_DEGREES
            : BASEBALL_MODEL_INITIAL_ROTATION_Y_DEGREES),
        DegreesToRadians(fourSeamGrip
            ? BASEBALL_FOUR_SEAM_INITIAL_ROTATION_Z_DEGREES
            : BASEBALL_MODEL_INITIAL_ROTATION_Z_DEGREES));

    const DirectX::XMMATRIX scaleMatrix = DirectX::XMMatrixScaling(modelScale, modelScale, modelScale);
    const DirectX::XMMATRIX spinDirectionMatrix = DirectX::XMMatrixRotationZ(spinDirectionDeltaRadians);
    const DirectX::XMMATRIX spinRotationMatrix = DirectX::XMMatrixRotationAxis(visualSpinAxis, spinAngleRadians);
    const DirectX::XMMATRIX translationMatrix = DirectX::XMMatrixTranslation(position.x, position.y, position.z);

    return scaleMatrix * initialRotationMatrix * spinDirectionMatrix * spinRotationMatrix * translationMatrix;
}

DirectX::XMMATRIX PitchDebugScene::CreateBattedBallVisualWorldMatrix(
    const Vector3& position,
    float modelScale,
    float spinAngleRadians) const
{
    // BattingSystemで作った角速度ベクトルの向きを、そのまま見た目の回転軸にする
    // 長さがほぼ0の場合だけ純バックスピン軸へ戻し、DirectXへゼロ軸を渡さないようにする
    const Vector3 spinAxisVector = NormalizeVector3OrFallback(
        m_battedBallParameters.angularVelocity,
        { 1.0f, 0.0f, 0.0f });
    const DirectX::XMVECTOR spinAxis = DirectX::XMVector3Normalize(
        DirectX::XMVectorSet(spinAxisVector.x, spinAxisVector.y, spinAxisVector.z, 0.0f));

    // 投球時の球種別回転軸補正は使わず、接触位置で決まった軸だけを適用する
    const DirectX::XMMATRIX initialRotationMatrix = DirectX::XMMatrixRotationRollPitchYaw(
        DegreesToRadians(BASEBALL_MODEL_INITIAL_ROTATION_X_DEGREES),
        DegreesToRadians(BASEBALL_MODEL_INITIAL_ROTATION_Y_DEGREES),
        DegreesToRadians(BASEBALL_MODEL_INITIAL_ROTATION_Z_DEGREES));
    const DirectX::XMMATRIX scaleMatrix = DirectX::XMMatrixScaling(modelScale, modelScale, modelScale);
    const DirectX::XMMATRIX spinRotationMatrix = DirectX::XMMatrixRotationAxis(spinAxis, spinAngleRadians);
    const DirectX::XMMATRIX translationMatrix = DirectX::XMMatrixTranslation(
        position.x,
        position.y,
        position.z);
    return scaleMatrix * initialRotationMatrix * spinRotationMatrix * translationMatrix;
}

float PitchDebugScene::PitchRenderFraction() const
{
    if (!m_isPitching || m_isReplayActive || m_isBattedBallFlying || m_pitchRenderStep <= 0.f) return 1.f;
    return std::clamp(Renderer::GetFrameRemainderSeconds() / m_pitchRenderStep, 0.f, 1.f);
}

float PitchDebugScene::ZoneReplayProgress() const
{
    return std::clamp((ZONE_REPLAY_SECONDS - m_quizFeedbackSeconds + Renderer::GetFrameRemainderSeconds())
        / ZONE_REPLAY_FLIGHT, 0.f, 1.f);
}

Vector3 PitchDebugScene::GetRenderedPitchPosition() const
{
    if (ShowingZoneReplay())
    {
        const float progress = ZoneReplayProgress();
        return GetTrajectoryPositionAtZ(RELEASE_Z_METERS + (STRIKE_ZONE_Z_METERS - RELEASE_Z_METERS)*progress);
    }
    const float fraction = PitchRenderFraction();
    if (fraction >= 1.f) return m_rockState.position;
    return LerpVector3(m_previousPitchPosition, m_rockState.position, fraction);
}

void PitchDebugScene::DrawRockModel3D(const PitchSetting& setting) const
{
    const Vector3 position = GetRenderedPitchPosition();
    const float fraction = PitchRenderFraction();
    const float spin = ShowingZoneReplay() ? ZoneReplayProgress()*m_autoSwingContactTimeSeconds*std::sqrt(LengthSquared(m_pitchAngularVelocityAtRelease)) : fraction >= 1.f ? m_rockSpinVisualAngleRadians :
        m_previousPitchSpin + (m_rockSpinVisualAngleRadians - m_previousPitchSpin) * fraction;
    const Vector3 ballPosition=position+
        m_centerActivity.ClothBallOffset(position-Vector3{0,0,STRIKE_ZONE_Z_METERS});
    const ObjModel* baseballModel = m_assets.GetBaseballModel();
    if (baseballModel != nullptr)
    {
        // 3D空間では1.0 = 1mとして扱っているため、直径0.073mになる倍率を計算する
        // 例: 読み込み後の直径が1.0なら0.073倍、0.05なら1.46倍で、最終的な球は必ず7.3cmになる
        const float realSizeScale = GetBaseballRealSizeScale(baseballModel);

        const BattingResult battingResult = m_battingSystem.GetResult();
        const bool useBattedBallSpin =
            m_isBattedBallFlying ||
            (!m_isPitching &&
                (battingResult == BattingResult::Fair || battingResult == BattingResult::Foul));

        // 接触後は球種の回転軸ではなく、バットの当たり所から生まれた打球回転軸で描画する
        const DirectX::XMMATRIX baseballWorldMatrix = useBattedBallSpin
            ? CreateBattedBallVisualWorldMatrix(
                ballPosition,
                realSizeScale,
                spin)
            : CreateBaseballVisualWorldMatrix(
                setting,
                ballPosition,
                realSizeScale,
                spin);
        baseballModel->DrawWithWorldMatrix(baseballWorldMatrix);
    }
    else
    {
        // OBJが読めなかった時でも物理挙動を確認できるよう、立方体を代わりに描く
        Renderer::DrawCube(ballPosition, { BASEBALL_REAL_DIAMETER_METERS, BASEBALL_REAL_DIAMETER_METERS, BASEBALL_REAL_DIAMETER_METERS }, setting.r, setting.g, setting.b, 1.0f);
    }
}

float PitchDebugScene::GetDisplayedBatterSideX() const
{
    return GetBatterBoxXSign(IsDisplayedRightHandedBatter()) *
        STRIKE_ZONE_WIDTH_METERS * 0.7f;
}

Vector3 PitchDebugScene::GetBaseballBatHandlePosition3D() const
{
    const Vector3 readyPosition = {
        GetDisplayedBatterSideX(),
        BASEBALL_BAT_HANDLE_HEIGHT_METERS,
        STRIKE_ZONE_Z_METERS + 0.1f,
    };

    const float progress = GetDisplayedBaseballBatSwingProgress();
    const bool isRightHandedBatter = IsDisplayedRightHandedBatter();
    const float batterBoxXSign = GetBatterBoxXSign(isRightHandedBatter);
    const float swingAcrossPlateXSign = GetSwingAcrossPlateXSign(isRightHandedBatter);

    // 以降は「小さなトップ→身体近くのスロット→前の打点→高いフィニッシュ」を補間する
    const Vector3 loadedPosition = readyPosition + Vector3{
        batterBoxXSign * 0.080f,
        0.085f,
        0.080f,
    };
    const Vector3 slotPosition = readyPosition + Vector3{
        batterBoxXSign * 0.030f,
        0.005f,
        0.025f,
    };
    const Vector3 impactPosition = readyPosition + Vector3{
        swingAcrossPlateXSign * 0.060f,
        -0.115f,
        -0.130f,
    };
    const Vector3 extendedPosition = readyPosition + Vector3{
        swingAcrossPlateXSign * 0.180f,
        0.015f,
        -0.285f,
    };
    const Vector3 finishPosition = readyPosition + Vector3{
        swingAcrossPlateXSign * 0.240f,
        0.350f,
        0.055f,
    };

    if (progress <= BAT_SWING_LOAD_END_PROGRESS)
    {
        const float ratio = SmoothStep01(progress / BAT_SWING_LOAD_END_PROGRESS);
        return LerpVector3(readyPosition, loadedPosition, ratio);
    }
    if (progress <= BAT_SWING_IMPACT_PROGRESS)
    {
        if (progress <= BAT_SWING_SLOT_PROGRESS)
        {
            const float ratio = SmoothStep01(
                (progress - BAT_SWING_LOAD_END_PROGRESS) /
                    (BAT_SWING_SLOT_PROGRESS - BAT_SWING_LOAD_END_PROGRESS));
            return LerpVector3(loadedPosition, slotPosition, ratio);
        }

        const float ratio = std::clamp(
            (progress - BAT_SWING_SLOT_PROGRESS) /
                (BAT_SWING_IMPACT_PROGRESS - BAT_SWING_SLOT_PROGRESS),
            0.0f,
            1.0f);
        return LerpVector3(slotPosition, impactPosition, SmoothStep01(ratio));
    }
    if (progress <= BAT_SWING_EXTENSION_END_PROGRESS)
    {
        const float ratio = std::clamp(
            (progress - BAT_SWING_IMPACT_PROGRESS) /
                (BAT_SWING_EXTENSION_END_PROGRESS - BAT_SWING_IMPACT_PROGRESS),
            0.0f,
            1.0f);
        const float fastAfterImpactRatio = 1.0f -
            (1.0f - ratio) * (1.0f - ratio) * (1.0f - ratio);
        return LerpVector3(impactPosition, extendedPosition, fastAfterImpactRatio);
    }

    const float finishRatio = SmoothStep01(
        (progress - BAT_SWING_EXTENSION_END_PROGRESS) /
            (1.0f - BAT_SWING_EXTENSION_END_PROGRESS));
    return LerpVector3(extendedPosition, finishPosition, finishRatio);
}

float PitchDebugScene::GetDisplayedBaseballBatSwingProgress() const
{
    // リプレイは記録した進行度を使い、通常プレイはX入力で進むBattingSystemの値をそのまま使う
    return std::clamp(
        m_isReplayActive
            ? m_replayBatSwingProgress
            : m_battingSystem.GetSwingProgress(),
        0.0f,
        1.0f);
}

bool PitchDebugScene::IsDisplayedRightHandedBatter() const
{
    // リプレイ開始後はカメラが捕手／投手後方へ切り替わるため、現在のカメラモードから打者側を推測できない
    return m_isReplayActive
        ? m_replayIsRightHandedBatter
        : IsRightHandedBatter();
}

Vector3 PitchDebugScene::NormalizeVector3OrFallback(const Vector3& value, const Vector3& fallback) const
{
    const float lengthSquared = LengthSquared(value);
    if (lengthSquared <= 0.000001f)
    {
        return fallback;
    }

    const float inverseLength = 1.0f / std::sqrt(lengthSquared);
    return value * inverseLength;
}

Vector3 PitchDebugScene::GetBaseballBatGripToTipDirection3D(
    const ObjModel* batModel,
    const Vector3& handlePosition) const
{
    (void)batModel;

    const float swingProgress = GetDisplayedBaseballBatSwingProgress();
    const bool isRightHandedBatter = IsDisplayedRightHandedBatter();
    const float batterBoxXSign = GetBatterBoxXSign(isRightHandedBatter);
    const float swingAcrossPlateXSign = GetSwingAcrossPlateXSign(isRightHandedBatter);

    const Vector3 readyDirection = NormalizeVector3OrFallback(
        { batterBoxXSign * 0.16f, 0.97f, 0.18f },
        { 0.0f, 1.0f, 0.0f });
    const Vector3 loadedDirection = NormalizeVector3OrFallback(
        { batterBoxXSign * 0.30f, 0.90f, 0.32f },
        readyDirection);

    const Vector3 slotDirection = NormalizeVector3OrFallback(
        { swingAcrossPlateXSign * 0.24f, -0.06f, 0.97f },
        loadedDirection);

    // インパクト直前はホームベースを横切る方向へ先端を回し、捕手側→横方向→投手側の順序を固定する
    // この中間方向により、球面補間が左右どちらでも同じ回転方向を選ぶ
    const Vector3 turnDirection = NormalizeVector3OrFallback(
        { swingAcrossPlateXSign * 0.92f, -0.10f, 0.38f },
        slotDirection);

    // 進行度50%では、動いている手元からミートカーソルへ必ず向ける
    // 打撃判定と3Dモデルの通過位置を一致させ、見た目だけ空振りになることを防ぐ
    const Vector3 contactDirection = NormalizeVector3OrFallback(
        m_battingSystem.GetAimPosition() - handlePosition,
        { swingAcrossPlateXSign * 0.55f, -0.30f, -0.78f });

    const Vector3 extensionDirection = NormalizeVector3OrFallback(
        { swingAcrossPlateXSign * 0.26f, 0.18f, -0.95f },
        contactDirection);
    const Vector3 finishDirection = NormalizeVector3OrFallback(
        { batterBoxXSign * 0.42f, 0.82f, -0.38f },
        extensionDirection);

    if (swingProgress <= BAT_SWING_LOAD_END_PROGRESS)
    {
        const float ratio = SmoothStep01(
            swingProgress / BAT_SWING_LOAD_END_PROGRESS);
        return SlerpBatDirection(readyDirection, loadedDirection, ratio);
    }
    if (swingProgress <= BAT_SWING_IMPACT_PROGRESS)
    {
        if (swingProgress <= BAT_SWING_SLOT_PROGRESS)
        {
            const float ratio = SmoothStep01(
                (swingProgress - BAT_SWING_LOAD_END_PROGRESS) /
                    (BAT_SWING_SLOT_PROGRESS - BAT_SWING_LOAD_END_PROGRESS));
            return SlerpBatDirection(loadedDirection, slotDirection, ratio);
        }

        if (swingProgress <= BAT_SWING_TURN_PROGRESS)
        {
            const float ratio = SmoothStep01(
                (swingProgress - BAT_SWING_SLOT_PROGRESS) /
                    (BAT_SWING_TURN_PROGRESS - BAT_SWING_SLOT_PROGRESS));
            return SlerpBatDirection(slotDirection, turnDirection, ratio);
        }

        // 打点直前の短い区間で最も速く回し、50%で必ずミート位置を通過させる
        const float ratio = SmoothStep01(
            (swingProgress - BAT_SWING_TURN_PROGRESS) /
                (BAT_SWING_IMPACT_PROGRESS - BAT_SWING_TURN_PROGRESS));
        return SlerpBatDirection(turnDirection, contactDirection, ratio);
    }
    if (swingProgress <= BAT_SWING_EXTENSION_END_PROGRESS)
    {
        const float ratio = std::clamp(
            (swingProgress - BAT_SWING_IMPACT_PROGRESS) /
                (BAT_SWING_EXTENSION_END_PROGRESS - BAT_SWING_IMPACT_PROGRESS),
            0.0f,
            1.0f);
        const float fastAfterImpactRatio = 1.0f -
            (1.0f - ratio) * (1.0f - ratio) * (1.0f - ratio);
        return SlerpBatDirection(
            contactDirection,
            extensionDirection,
            fastAfterImpactRatio);
    }

    const float finishRatio = SmoothStep01(
        (swingProgress - BAT_SWING_EXTENSION_END_PROGRESS) /
            (1.0f - BAT_SWING_EXTENSION_END_PROGRESS));
    return SlerpBatDirection(
        extensionDirection,
        finishDirection,
        finishRatio);
}

void PitchDebugScene::DrawBaseballBat3D() const
{
    const ObjModel* batModel = m_assets.GetBaseballBatModel();

    const Vector3 handlePosition = GetBaseballBatHandlePosition3D();
    const Vector3 gripToTipDirection = GetBaseballBatGripToTipDirection3D(
        batModel,
        handlePosition);

    // ObjModelは中心原点へ寄せて読み込まれるため、描画中心はグリップ端から長さの半分だけ進んだ位置
    const Vector3 batCenterPosition = handlePosition + gripToTipDirection * (BASEBALL_BAT_REAL_LENGTH_METERS * 0.5f);
    const Vector3 batTipPosition = handlePosition + gripToTipDirection * BASEBALL_BAT_REAL_LENGTH_METERS;

    if (batModel == nullptr)
    {
        // FBXローダーがバットを読めなかった時の確認用フォールバック
        // 必ず85cmの太めの線を描くことで、X/Z回転込みの配置場所と描画経路が生きているか画面で確認できる
        DrawThickDebugLine3D(handlePosition, batTipPosition, 7, 0.010f, 0.95f, 0.72f, 0.28f, 1.0f);
        return;
    }

    // モデルを差し替えて元サイズが変わっても、最終的な長さは必ず85cmになる
    const float loadedModelLength = batModel->GetLocalDiameter();
    const float batScale = (loadedModelLength > 0.0001f)
        ? BASEBALL_BAT_REAL_LENGTH_METERS / loadedModelLength
        : 1.0f;

    // FBXの一番長いローカル軸を、現在のグリップ→先端方向へ合わせる
    const Vector3 localGripToTipAxis = NormalizeVector3OrFallback(
        batModel->GetLocalLongestAxisDirection() * BASEBALL_BAT_LOCAL_GRIP_TO_TIP_SIGN,
        { 0.0f, 1.0f, 0.0f });
    const DirectX::XMVECTOR localAxis = DirectX::XMVector3Normalize(
        DirectX::XMVectorSet(
            localGripToTipAxis.x,
            localGripToTipAxis.y,
            localGripToTipAxis.z,
            0.0f));
    const DirectX::XMVECTOR worldAxis = DirectX::XMVector3Normalize(
        DirectX::XMVectorSet(
            gripToTipDirection.x,
            gripToTipDirection.y,
            gripToTipDirection.z,
            0.0f));

    const float axisDot = std::clamp(
        DirectX::XMVectorGetX(DirectX::XMVector3Dot(localAxis, worldAxis)),
        -1.0f,
        1.0f);
    DirectX::XMMATRIX alignmentRotation = DirectX::XMMatrixIdentity();
    if (axisDot < 0.9999f)
    {
        DirectX::XMVECTOR rotationAxis = DirectX::XMVector3Cross(localAxis, worldAxis);
        if (DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(rotationAxis)) <= 0.000001f)
        {
            const DirectX::XMVECTOR helperAxis =
                (std::fabs(localGripToTipAxis.y) < 0.9f)
                ? DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f)
                : DirectX::XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f);
            rotationAxis = DirectX::XMVector3Cross(localAxis, helperAxis);
        }
        rotationAxis = DirectX::XMVector3Normalize(rotationAxis);
        alignmentRotation = DirectX::XMMatrixRotationAxis(rotationAxis, std::acos(axisDot));
    }

    const DirectX::XMMATRIX worldMatrix =
        DirectX::XMMatrixScaling(batScale, batScale, batScale) *
        alignmentRotation *
        DirectX::XMMatrixTranslation(
            batCenterPosition.x,
            batCenterPosition.y,
            batCenterPosition.z);
    batModel->DrawWithWorldMatrix(worldMatrix);
}

void PitchDebugScene::DrawBattedBallTrail3D() const
{
    // リプレイでは現在時刻までに記録されていた点だけを使い、未来の完成軌道を先に表示しない
    const size_t visibleTrailPointCount = m_isReplayActive
        ? (std::min)(m_replayBattedBallTrailPointCount, m_battedBallTrail.size())
        : m_battedBallTrail.size();

    if (!m_isBattedBallTrailVisible || visibleTrailPointCount < 2)
    {
        return;
    }

    // 保存した実軌道を黄色から橙色に近い線で描き、投球予測線と区別する
    for (size_t i = 1; i < visibleTrailPointCount; ++i)
    {
        Renderer::DrawDebugLine3D(
            m_battedBallTrail[i - 1],
            m_battedBallTrail[i],
            1.0f,
            0.62f,
            0.08f,
            0.95f);
    }

    if (m_isBattedBallFlying)
    {
        // 現在速度で60FPSの1フレーム中に進む距離を、ボール直後の明るい残像として描く
        // 例えば144km/hなら約0.67mの残像になり、HUDの速度差を画面上の長さとして感じられ
        constexpr float ONE_DISPLAY_FRAME_SECONDS = 1.0f / 60.0f;
        const Vector3 oneFrameMovement = m_rockState.velocity * ONE_DISPLAY_FRAME_SECONDS;
        const Vector3 streakStart = m_rockState.position - oneFrameMovement;
        DrawThickDebugLine3D(
            streakStart,
            m_rockState.position,
            5,
            0.004f,
            1.0f,
            0.92f,
            0.45f,
            0.98f);
    }
}

void PitchDebugScene::DrawGrid(float width, float height) const
{
    for (float x = 80.0f; x < width; x += 80.0f)
    {
        Renderer::DrawLine(x, 0.0f, x, height, 1.0f, 0.12f, 0.14f, 0.18f, 0.45f);
    }
    for (float y = 80.0f; y < height; y += 80.0f)
    {
        Renderer::DrawLine(0.0f, y, width, y, 1.0f, 0.12f, 0.14f, 0.18f, 0.45f);
    }
}

void PitchDebugScene::DrawThickDebugLine3D(const Vector3& from, const Vector3& to, int lineCount, float spacing, float r, float g, float b, float a) const
{
    if (lineCount <= 1 || spacing <= 0.0f)
    {
        Renderer::DrawDebugLine3D(from, to, r, g, b, a);
        return;
    }

    // XY平面上で線と直角になる方向。ストライクゾーンはZ固定の平面なので、X/Yだけで太さを作る
    const float lineX = to.x - from.x;
    const float lineY = to.y - from.y;
    const float lineLength = std::sqrt(lineX * lineX + lineY * lineY);
    if (lineLength <= 0.0001f)
    {
        return;
    }

    const float normalX = -lineY / lineLength;
    const float normalY = lineX / lineLength;

    const int safeLineCount = (lineCount % 2 == 0) ? lineCount + 1 : lineCount;
    const int halfLineCount = safeLineCount / 2;

    for (int i = -halfLineCount; i <= halfLineCount; ++i)
    {
        const float offset = static_cast<float>(i) * spacing;
        const Vector3 offsetVector = { normalX * offset, normalY * offset, 0.0f };
        Renderer::DrawDebugLine3D(from + offsetVector, to + offsetVector, r, g, b, a);
    }
}

Vector3 PitchDebugScene::GetAimCrossPosition3D() const
{
    if (!m_rockTrajectory.empty())
    {
        return GetTrajectoryPositionAtZ(STRIKE_ZONE_Z_METERS);
    }

    // まだ予測軌道が作られていない初期状態では、通常の狙い位置を使う
    return GetRockTargetPoint3D();
}

bool PitchDebugScene::ShouldDrawPitchAimCross() const
{
    // 赤十字も球種情報と同じ公開条件を使い、片方だけ投球前に見えてしまう状態を防ぐ
    return ShouldRevealPitchInformation();
}

bool PitchDebugScene::ShouldRevealPitchInformation() const
{
    // 手動投球は設定確認用なので常時表示し、自動投球2モードだけ結果が出るまで情報を伏せる
    // リプレイは投球結果を振り返る画面なので、保存済みの狙い位置と球種を常に表示する
    return !m_pitchMode->UsesRandomPitchSelection() ||
        m_isAutoPitchResultRevealed ||
        m_isReplayActive;
}

void PitchDebugScene::DrawStrikeZone3D() const
{
    // ストライクゾーンの中心位置。赤十字と同じホーム上のZ平面に置いている
    const Vector3 zoneCenter = { 0.0f, STRIKE_ZONE_CENTER_HEIGHT_METERS, STRIKE_ZONE_Z_METERS };

    // ストライクゾーンの横幅。ワイプ表示と同じ定数を使い、両方の比率を一致させる
    const float zoneWidth = STRIKE_ZONE_WIDTH_METERS;

    // ストライクゾーンの高さ。ワイプ表示と同じ定数を使い、狙い位置の換算ずれを防ぐ
    const float zoneHeight = STRIKE_ZONE_HEIGHT_METERS;

    const float left = zoneCenter.x - zoneWidth * 0.5f;
    const float right = zoneCenter.x + zoneWidth * 0.5f;
    const float bottom = zoneCenter.y - zoneHeight * 0.5f;
    const float top = zoneCenter.y + zoneHeight * 0.5f;
    const float z = zoneCenter.z;

    // 打点が黒枠で隠れないよう細い生成り線へ。大きさと判定位置は実寸のまま。
    constexpr float ZONE_LINE_R = 0.94f;
    constexpr float ZONE_LINE_G = 0.89f;
    constexpr float ZONE_LINE_B = 0.75f;
    constexpr float ZONE_LINE_A = 0.80f;

    constexpr int OUTER_ZONE_LINE_COUNT = 2;
    constexpr float OUTER_ZONE_LINE_SPACING = 0.003f;

    constexpr int INNER_ZONE_LINE_COUNT = 1;
    constexpr float INNER_ZONE_LINE_SPACING = 0.002f;

    DrawThickDebugLine3D({ left, top, z }, { right, top, z }, OUTER_ZONE_LINE_COUNT, OUTER_ZONE_LINE_SPACING, ZONE_LINE_R, ZONE_LINE_G, ZONE_LINE_B, ZONE_LINE_A);
    DrawThickDebugLine3D({ right, top, z }, { right, bottom, z }, OUTER_ZONE_LINE_COUNT, OUTER_ZONE_LINE_SPACING, ZONE_LINE_R, ZONE_LINE_G, ZONE_LINE_B, ZONE_LINE_A);
    DrawThickDebugLine3D({ right, bottom, z }, { left, bottom, z }, OUTER_ZONE_LINE_COUNT, OUTER_ZONE_LINE_SPACING, ZONE_LINE_R, ZONE_LINE_G, ZONE_LINE_B, ZONE_LINE_A);
    DrawThickDebugLine3D({ left, bottom, z }, { left, top, z }, OUTER_ZONE_LINE_COUNT, OUTER_ZONE_LINE_SPACING, ZONE_LINE_R, ZONE_LINE_G, ZONE_LINE_B, ZONE_LINE_A);

    for (int i = 1; i <= 2; ++i)
    {
        const float x = left + zoneWidth * static_cast<float>(i) / 3.0f;
        DrawThickDebugLine3D({ x, top, z }, { x, bottom, z }, INNER_ZONE_LINE_COUNT, INNER_ZONE_LINE_SPACING, ZONE_LINE_R, ZONE_LINE_G, ZONE_LINE_B, 0.9f);
    }

    for (int i = 1; i <= 2; ++i)
    {
        const float y = bottom + zoneHeight * static_cast<float>(i) / 3.0f;
        DrawThickDebugLine3D({ left, y, z }, { right, y, z }, INNER_ZONE_LINE_COUNT, INNER_ZONE_LINE_SPACING, ZONE_LINE_R, ZONE_LINE_G, ZONE_LINE_B, 0.9f);
    }

    if (ShouldDrawPitchAimCross() && (m_showAnalysis || !m_pitchMode->UsesRandomPitchSelection()))
    {
        // 赤い十字の位置。RK4軌道の実際のストライクゾーン到達位置へ置く
        const Vector3 target = GetAimCrossPosition3D();
        const float targetCrossSize = 0.18f;

        constexpr int TARGET_CROSS_LINE_COUNT = 7;
        constexpr float TARGET_CROSS_LINE_SPACING = 0.007f;
        DrawThickDebugLine3D({ target.x - targetCrossSize, target.y, z }, { target.x + targetCrossSize, target.y, z }, TARGET_CROSS_LINE_COUNT, TARGET_CROSS_LINE_SPACING, 1.0f, 0.05f, 0.08f, 1.0f);
        DrawThickDebugLine3D({ target.x, target.y - targetCrossSize, z }, { target.x, target.y + targetCrossSize, z }, TARGET_CROSS_LINE_COUNT, TARGET_CROSS_LINE_SPACING, 1.0f, 0.05f, 0.08f, 1.0f);
    }
}

void PitchDebugScene::DrawPitchPath(const PitchSetting& setting) const
{
    // 予測軌道を線と点で表示する。投げる前でも球種ごとの曲がりを確認できる
    Vec2 previous = GetBallPoint(0.0f);
    for (int i = 1; i <= 36; ++i)
    {
        const float progress = static_cast<float>(i) / 36.0f;

        const Vec2 point = GetBallPoint(progress);
        /*Renderer::DrawLine(previous.x, previous.y, point.x, point.y, 3.0f, setting.r, setting.g, setting.b, 1.0f);
        if (i % 4 == 0)
        {
            Renderer::DrawFilledCircle(point.x, point.y, 4.0f, setting.r, setting.g, setting.b, 0.78f);
        }*/
        previous = point;
    }
}

void PitchDebugScene::DrawBallAndTarget(const PitchSetting& setting) const
{
    const Vec2 release = GetReleasePoint();

    // const Vec2 target = GetTargetPoint();

    const Vec2 ball = GetBallPoint(GetProgress());

    /*Renderer::DrawFilledCircle(release.x, release.y, 13.0f, 0.55f, 0.72f, 1.0f, 1.0f);
    Renderer::DrawFilledCircle(ball.x, ball.y, 12.0f, setting.r, setting.g, setting.b, 1.0f);
    Renderer::DrawFilledCircle(ball.x - 3.0f, ball.y - 3.0f, 4.0f, 1.0f, 1.0f, 1.0f, 0.85f);*/

    // 回転方向が一目で分かるよう、ボールの上に回転軸の線を描く
    // 回転軸の角度をラジアンに変換した値
    const float spinRadians = GetPitcherAdjustedMovementAngleDegrees(setting.physics.spinAxisDegrees) * 3.1415926535f / 180.0f;

    const float spinX = std::cos(spinRadians) * 9.0f;

    const float spinY = std::sin(spinRadians) * 9.0f;
    Renderer::DrawLine(ball.x - spinX, ball.y - spinY, ball.x + spinX, ball.y + spinY, 2.5f, 0.08f, 0.10f, 0.12f, 0.9f);

    // Renderer::DrawLine(target.x - 22.0f, target.y, target.x + 22.0f, target.y, 3.0f, 1.0f, 0.25f, 0.28f, 1.0f);
    // Renderer::DrawLine(target.x, target.y - 22.0f, target.x, target.y + 22.0f, 3.0f, 1.0f, 0.25f, 0.28f, 1.0f);
}
}
