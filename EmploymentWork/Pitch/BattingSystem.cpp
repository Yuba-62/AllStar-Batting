#include "Pitch/BattingSystem.h"

#include <algorithm>
#include <cmath>

#include "Core/Input.h"

namespace PitchScenes
{
    namespace
    {
        // ミートカーソルは1秒で55cm動く。60FPS以外でも同じ操作感になるよう秒基準
        constexpr float AIM_MOVE_SPEED_METERS_PER_SECOND = 0.55f;

        constexpr float SWING_DURATION_SECONDS = 0.44f;
        constexpr float IDEAL_CONTACT_PROGRESS = 0.50f;
        constexpr float CONTACT_PROGRESS_HALF_RANGE = 0.22f;

        // カーソル中心から11.5cm以内をバットの有効範囲として扱う
        constexpr float BAT_CONTACT_RADIUS_METERS = 0.115f;

        // タイミング打撃のカーソルも操作式と同じ元サイズ（一辺23cm）へ戻す。
        constexpr float TIMING_CURSOR_HALF_WIDTH_METERS = BAT_CONTACT_RADIUS_METERS;
        constexpr float TIMING_CURSOR_HALF_HEIGHT_METERS = BAT_CONTACT_RADIUS_METERS;

        constexpr float PI = 3.1415926535f;
        constexpr float RPM_TO_RADIANS_PER_SECOND = 2.0f * PI / 60.0f;

        // 打球の総回転数は全方向成分を合成した後で2500rpm以下へ収め、表示と物理の両方へ同じ上限を使う
        constexpr float MAX_BATTED_BALL_SPIN_RATE_RPM = 2500.0f;

        // 浮動小数点では完全な0比較が不安定なため、芯から2.5mm以内を「ど真ん中」として扱う
        constexpr float PERFECT_CORE_CONTACT_TOLERANCE_METERS = 0.0025f;

        // 理想インパクト進行度との差が1%以内なら、ボールがスイング軌道の中央を通った完全一致として扱う
        constexpr float PERFECT_SWING_PATH_PROGRESS_TOLERANCE = 0.01f;

        // タイミングによる左右の打球方向を従来の±50度から±70度へ広げ、明確なファウル方向も作れるようにする
        constexpr float MAX_SPRAY_ANGLE_DEGREES = 70.0f;

        // 9分割打撃の角度設定（度）。各マスの中心から端まで滑らかに変化する。
        constexpr float GRID_MAX_LAUNCH_DEG = 35.0f;    // 上端の仰角
        constexpr float GRID_MAX_SIDE_DEG = 10.0f;      // 左端・右端で正面から開く角度
        constexpr float GRID_CENTER_LAUNCH_DEG = 25.0f; // 中心の仰角
        constexpr float GRID_MIN_LAUNCH_DEG = 10.0f;     // 下端の仰角
        static_assert(GRID_MIN_LAUNCH_DEG <= GRID_CENTER_LAUNCH_DEG &&
            GRID_CENTER_LAUNCH_DEG <= GRID_MAX_LAUNCH_DEG && GRID_MAX_SIDE_DEG >= 0.0f);

        // Statcast軌道解析で扱われた実測打球の上端50度までに収め、極端な打ち上げ角を作らない
        constexpr float MIN_LAUNCH_ANGLE_DEGREES = -25.0f;
        constexpr float MAX_LAUNCH_ANGLE_DEGREES = 50.0f;

        // Xキーだけで打つタイミング打撃は、ランダムカーソルとの上下差を0～60度へ割り当てる。
        // 同じ高さを中間の30度とし、球が上なら角度を増やし、下なら角度を減らす。
        constexpr float TIMING_MIN_LAUNCH_ANGLE_DEGREES = 0.0f;
        constexpr float TIMING_CENTER_LAUNCH_ANGLE_DEGREES = 30.0f;
        constexpr float TIMING_MAX_LAUNCH_ANGLE_DEGREES = 60.0f;

        // カーソル上端・下端から外れた距離1cmにつき、打球角度をちょうど1度変化させる。
        // メートル単位の物理座標なので、1mあたり100度を掛ければ1cm=1度になる。
        constexpr float TIMING_LAUNCH_ANGLE_DEGREES_PER_METER = 100.0f;

        // 球の下を大きくこするほど角度と回転は増える一方、並進速度は失われる衝突実験の傾向を近似する
        constexpr float MAX_UNDERCUT_EXIT_SPEED_LOSS_RATIO = 0.30f;
        constexpr float UNDERCUT_SPEED_LOSS_EXPONENT = 1.35f;

        // 数mm程度の入力誤差で縦回転が急反転しないよう、上下の歯車効果に小さな中立範囲を設ける
        constexpr float VERTICAL_GEAR_EFFECT_DEAD_ZONE = 0.035f;

        // 投球の横回転成分は反発時にも比較的残るため、打球軸へ88%引き継ぐ
        constexpr float PITCH_BACKSPIN_GEAR_TRANSFER = 0.88f;

        // 投球のサイドスピンは衝突時に大きく失われるため、打球軸へ28%だけ引き継ぐ
        // 右打者・左打者という理由だけで横回転を足さず、実際の入射回転と当たり所だけを残す
        constexpr float PITCH_SIDESPIN_GEAR_TRANSFER = 0.28f;

        // 入射時のジャイロ回転そのものも少し残し、完全な横回転だけに固定されない打球を作る
        constexpr float PITCH_GYRO_TRANSFER = 0.20f;

        // 大谷翔平選手のStatcast実測値を基準にした打球速度
        // 2025年の最速120.0mphを53.64m/sへ換算し、芯の最大値として使う
        constexpr float OHTANI_MAX_EXIT_SPEED_METERS_PER_SECOND = 120.0f * 0.44704f;

        // 完全に芯を外した打球まで150km/hにすると不自然なので、最低値は約90km/hを残す
        // その間を非線形補間し、通常のミート品質では大谷選手の平均約153km/h付近へ入りやすくする
        constexpr float WEAK_CONTACT_EXIT_SPEED_METERS_PER_SECOND = 25.0f;
        constexpr float OHTANI_EXIT_SPEED_RESPONSE_EXPONENT = 0.65f;

        // 回転軸を作る時にゼロベクトルを正規化しないための共通処理
        Vector3 NormalizeOrFallback(const Vector3& value, const Vector3& fallback)
        {
            const float lengthSquared = LengthSquared(value);
            if (lengthSquared <= 0.000001f)
            {
                return fallback;
            }
            return value / std::sqrt(lengthSquared);
        }
    }

    bool BattedBallJudge::IsFairAngle(float sprayAngleDegrees) noexcept
    {
        return std::fabs(sprayAngleDegrees) <= FAIR_HALF_ANGLE_DEGREES;
    }

    float BattedBallJudge::GetFenceDistanceMeters(float sprayAngleDegrees) noexcept
    {
        // 角度の絶対値を0～45度へ収め、センターから両翼までの距離を滑らかにつなぐ
        const float wingBlend = std::clamp(
            std::fabs(sprayAngleDegrees) / FAIR_HALF_ANGLE_DEGREES,
            0.0f,
            1.0f);
        return CENTER_FENCE_DISTANCE_METERS +
            (WING_FENCE_DISTANCE_METERS - CENTER_FENCE_DISTANCE_METERS) * wingBlend;
    }

    bool BattedBallJudge::IsHomeRunAtFence(
        float sprayAngleDegrees,
        float horizontalDistanceMeters,
        float heightMeters) noexcept
    {
        return IsFairAngle(sprayAngleDegrees) &&
            horizontalDistanceMeters >= GetFenceDistanceMeters(sprayAngleDegrees) &&
            heightMeters >= FENCE_HEIGHT_METERS;
    }

    BattedBallOutcome BattedBallJudge::JudgeLanding(
        float sprayAngleDegrees,
        bool clearedHomeRunFence) noexcept
    {
        if (clearedHomeRunFence && IsFairAngle(sprayAngleDegrees))
        {
            return BattedBallOutcome::HomeRun;
        }
        return IsFairAngle(sprayAngleDegrees)
            ? BattedBallOutcome::Fair
            : BattedBallOutcome::Foul;
    }

    const char* BattedBallJudge::GetOutcomeLabel(BattedBallOutcome outcome) noexcept
    {
        switch (outcome)
        {
        case BattedBallOutcome::Fair:     return "フェア";
        case BattedBallOutcome::Foul:     return "ファウル";
        case BattedBallOutcome::HomeRun:  return "ホームラン";
        case BattedBallOutcome::None:
        default:                          return "";
        }
    }

    void BattingSystem::Configure(
        float strikeZoneHalfWidth,
        float strikeZoneBottom,
        float strikeZoneTop,
        float contactPlaneZ,
        BattingControlMode controlMode)
    {
        m_strikeZoneHalfWidth = (std::max)(strikeZoneHalfWidth, 0.01f);
        m_strikeZoneBottom = strikeZoneBottom;
        m_strikeZoneTop = (std::max)(strikeZoneTop, strikeZoneBottom + 0.01f);
        m_contactPlaneZ = contactPlaneZ;
        m_controlMode = controlMode;
        Reset();
    }

    void BattingSystem::Reset()
    {
        m_aimX = 0.0f;
        m_aimY = (m_strikeZoneBottom + m_strikeZoneTop) * 0.5f;
        BeginPitch();
    }

    void BattingSystem::BeginPitch()
    {
        m_swingTimerSeconds = 0.0f;
        m_hitStopRemainingSeconds = 0.0f;
        m_isSwinging = false;
        m_swingUsedThisPitch = false;
        m_result = BattingResult::Ready;
        m_lastExitSpeedKmh = 0.0f;
        m_lastLaunchAngleDegrees = 0.0f;
        m_lastSprayAngleDegrees = 0.0f;
        m_lastTimingOffset = 0.0f;
        m_lastContactQuality = 0.0f;
        m_lastSpinRateRpm = 0.0f;
        m_lastSpinAxisDegrees = 0.0f;
    }

    void BattingSystem::UpdateInput(float deltaTime, bool canStartSwing, bool keyboardAim)
    {
        const float safeDeltaTime = (std::max)(deltaTime, 0.0f);
        const float moveDistance = AIM_MOVE_SPEED_METERS_PER_SECOND * safeDeltaTime;

        if (UsesMeetCursor() && keyboardAim)
        {
            if (Input::IsKeyDown('J')) { m_aimX -= moveDistance; }
            if (Input::IsKeyDown('L')) { m_aimX += moveDistance; }
            if (Input::IsKeyDown('I')) { m_aimY += moveDistance; }
            if (Input::IsKeyDown('K')) { m_aimY -= moveDistance; }

            // カーソル中心をストライクゾーン内へ収め、画面外へ見失わないようにする
            m_aimX = std::clamp(m_aimX, -m_strikeZoneHalfWidth, m_strikeZoneHalfWidth);
            m_aimY = std::clamp(m_aimY, m_strikeZoneBottom, m_strikeZoneTop);
        }

        if (m_controlMode != BattingControlMode::NineGrid && canStartSwing && !m_swingUsedThisPitch &&
            (Input::IsKeyPressed('X') || Input::IsKeyPressed(VK_LBUTTON)))
        {
            m_swingTimerSeconds = 0.0f;
            m_isSwinging = true;
            m_swingUsedThisPitch = true;
            m_result = BattingResult::Swinging;
        }
    }

    void BattingSystem::Update(float simulationDeltaTime, float realDeltaTime)
    {
        // ヒットストップ中は投球/打球のシミュレーション時間を進めない
        // 解除だけは実時間で数え、スローモーションONでも停止時間が長くなりすぎないようにする
        if (m_hitStopRemainingSeconds > 0.0f)
        {
            m_hitStopRemainingSeconds = (std::max)(
                m_hitStopRemainingSeconds - (std::max)(realDeltaTime, 0.0f),
                0.0f);
            return;
        }

        if (!m_isSwinging)
        {
            return;
        }

        m_swingTimerSeconds += (std::max)(simulationDeltaTime, 0.0f);
        if (m_swingTimerSeconds >= SWING_DURATION_SECONDS)
        {
            m_swingTimerSeconds = SWING_DURATION_SECONDS;
            m_isSwinging = false;

            if (m_result == BattingResult::Swinging)
            {
                m_result = BattingResult::SwingAndMiss;
            }
        }
    }

    void BattingSystem::UpdateAutomaticSwing(float secondsUntilContact)
    {
        if (m_controlMode != BattingControlMode::NineGrid ||
            m_result == BattingResult::Fair || m_result == BattingResult::Foul ||
            m_result == BattingResult::SwingAndMiss) return;
        const float swingTime = SWING_DURATION_SECONDS * IDEAL_CONTACT_PROGRESS - secondsUntilContact;
        if (swingTime < 0.0f) return;
        m_swingUsedThisPitch = true;
        m_isSwinging = true;
        m_result = BattingResult::Swinging;
        m_swingTimerSeconds = std::clamp(swingTime, 0.0f, SWING_DURATION_SECONDS);
    }

    void BattingSystem::CancelAutomaticSwing()
    {
        // 打撃面の手前で「見送る」を選んだときだけ、予約済みのスイングを取り消す。
        m_swingTimerSeconds = 0.0f;
        m_isSwinging = false;
        m_swingUsedThisPitch = false;
        m_result = BattingResult::Ready;
    }

    BattingContactResult BattingSystem::TryHitBall(
        const Vector3& previousBallPosition,
        const Vector3& currentBallPosition,
        float ballRadius,
        bool rightHandedBatter,
        const Vector3& incomingAngularVelocity,
        const Vector3& strikeZoneCrossingPosition)
    {
        BattingContactResult contact = {};
        if (!m_isSwinging || m_result != BattingResult::Swinging)
        {
            return contact;
        }

        const float swingProgress = GetSwingProgress();
        // 9分割は打撃面を横切る瞬間に自動で合わせる。フレーム末尾の時刻差を誤差にしない。
        const float timingFromCenter = m_controlMode == BattingControlMode::NineGrid
            ? 0.0f : swingProgress - IDEAL_CONTACT_PROGRESS;
        if (std::fabs(timingFromCenter) > CONTACT_PROGRESS_HALF_RANGE)
        {
            return contact;
        }

        // どちらも線分補間するため、高速な球が1フレームで打撃面を通り抜けても判定できる
        float segmentRatio = 0.0f;
        const float contactRadius = BAT_CONTACT_RADIUS_METERS + (std::max)(ballRadius, 0.0f);
        Vector3 aimPosition = GetAimPosition();
        Vector3 closestBallPosition = {};
        float spatialDistance = 0.0f;
        float gridOffsetX = 0.0f, gridOffsetY = 0.0f;

        if (m_controlMode == BattingControlMode::NineGrid)
        {
            if (previousBallPosition.z > m_contactPlaneZ || currentBallPosition.z < m_contactPlaneZ)
                return contact;
            const float deltaZ = currentBallPosition.z - previousBallPosition.z;
            if (deltaZ <= 0.000001f) return contact;
            segmentRatio = std::clamp((m_contactPlaneZ - previousBallPosition.z) / deltaZ, 0.0f, 1.0f);
            closestBallPosition = previousBallPosition + (currentBallPosition - previousBallPosition) * segmentRatio;
            // 画面の9枠と同じゾーン面で判定。別の枠の球へ照準を自動追尾させない。
            const Vector3 half = GetAimHalfExtents();
            const float dx = std::fabs(strikeZoneCrossingPosition.x - aimPosition.x);
            const float dy = std::fabs(strikeZoneCrossingPosition.y - aimPosition.y);
            // 球種が一致したクリック打撃では距離は空振りではなく打球の狙いへ反映する。
            // 打者から見た画面右はワールド-X。打球も球と同じ側へ飛ばす。
            gridOffsetX = std::clamp((strikeZoneCrossingPosition.x - aimPosition.x) / half.x, -1.0f, 1.0f);
            gridOffsetY = std::clamp((strikeZoneCrossingPosition.y - aimPosition.y) / half.y, -1.0f, 1.0f);
            spatialDistance = (std::max)(dx / half.x, dy / half.y) * m_strikeZoneHalfWidth;
        }
        else if (UsesMeetCursor())
        {
            closestBallPosition = GetClosestPointOnSegment(
                previousBallPosition,
                currentBallPosition,
                aimPosition,
                segmentRatio);
            spatialDistance = std::sqrt(LengthSquared(closestBallPosition - aimPosition));
            if (spatialDistance > contactRadius)
            {
                return contact;
            }
        }
        else
        {
            // タイミング打撃はX/Yの距離だけでは空振りにせず、従来どおりXキーのタイミングで接触させる。
            // ただしミートカーソルは球へ強制移動せず、今打席に抽選した位置との差を打球品質へ使う。
            const bool crossedContactPlane =
                previousBallPosition.z <= m_contactPlaneZ &&
                currentBallPosition.z >= m_contactPlaneZ;
            if (!crossedContactPlane)
            {
                return contact;
            }

            const float deltaZ = currentBallPosition.z - previousBallPosition.z;
            segmentRatio = (std::fabs(deltaZ) > 0.00001f)
                ? std::clamp((m_contactPlaneZ - previousBallPosition.z) / deltaZ, 0.0f, 1.0f)
                : 0.0f;
            closestBallPosition =
                previousBallPosition + (currentBallPosition - previousBallPosition) * segmentRatio;
            closestBallPosition.z = m_contactPlaneZ;

            // 打点はゾーン面より35cm手前なので、低い球はここからホームまでにさらに落下します。
            // 事前計算した実際のゾーン通過位置で判定し、下線より下のボール球へ自動ミートさせません。
            if (!IsBallInsideStrikeZone(strikeZoneCrossingPosition, ballRadius))
            {
                return contact;
            }

            // 打点面とゾーン面はZ位置が異なるため、ホーム上で確定した球のXだけを速度評価へ使う。
            // 枠内ならホームラン級の最大品質を保ち、左右の枠外へ外れた距離だけ速度を落とす。
            const float cursorDeltaX = strikeZoneCrossingPosition.x - aimPosition.x;
            spatialDistance = (std::max)(
                std::fabs(cursorDeltaX) - TIMING_CURSOR_HALF_WIDTH_METERS,
                0.0f);
        }

        // タイミング打撃では、左右の枠外へストライクゾーン半幅ぶん外れると最低品質になるよう減衰させる。
        // 枠内ではspatialDistanceが0なので品質1となり、大谷選手級の最大打球速度をそのまま使える。
        const float spatialQualityRadius = UsesMeetCursor()
            ? contactRadius
            : (std::max)(m_strikeZoneHalfWidth, 0.001f);
        const float spatialQuality = Saturate(
            1.0f - spatialDistance / spatialQualityRadius);
        const float timingQuality = Saturate(1.0f - std::fabs(timingFromCenter) / CONTACT_PROGRESS_HALF_RANGE);

        // タイミング打撃は左右位置だけで速度品質を決める。Xキーのタイミングは打球方向と接触可否へ従来どおり使う。
        // これにより枠内へ入った球は必ずホームラン級の速度になり、左右へ外れるほど滑らかに遅くなる。
        const float contactQuality = UsesMeetCursor()
            ? spatialQuality * 0.65f + timingQuality * 0.35f
            : spatialQuality;

        const float normalizedTiming = std::clamp(
            timingFromCenter / CONTACT_PROGRESS_HALF_RANGE,
            -1.0f,
            1.0f);
        const float batterSideSign = rightHandedBatter ? 1.0f : -1.0f;

        // 遅い・早いタイミングで左右最大70度まで飛ばし、±45度のフェア範囲より外側にも十分な幅を持たせる
        // フェア／ファウル境界自体はBattedBallJudgeの±45度から変更しない
        const float sprayAngleDegrees = m_controlMode == BattingControlMode::NineGrid
            ? gridOffsetX * GRID_MAX_SIDE_DEG
            : normalizedTiming * MAX_SPRAY_ANGLE_DEGREES * batterSideSign;

        // ミートカーソル版は実際の接触点、タイミング打撃はホーム上の球位置を使う。
        // verticalImpactが正（球がカーソルより上）ならバットが球の下へ当たるためバックスピン、
        // 負（球がカーソルより下）ならバットが球の上へ当たるためトップスピンになる。
        const Vector3 spinContactPosition = UsesMeetCursor()
            ? closestBallPosition
            : strikeZoneCrossingPosition;
        // タイミング打撃は元サイズへ戻した枠の半幅・半高さを±1の基準にする。
        const float verticalImpactRange = UsesMeetCursor()
            ? contactRadius
            : TIMING_CURSOR_HALF_HEIGHT_METERS;
        const float horizontalImpactRange = UsesMeetCursor()
            ? contactRadius
            : TIMING_CURSOR_HALF_WIDTH_METERS;
        const float verticalImpact = std::clamp(
            (spinContactPosition.y - aimPosition.y) / verticalImpactRange,
            -1.0f,
            1.0f);

        const float horizontalImpact = std::clamp(
            (spinContactPosition.x - aimPosition.x) / horizontalImpactRange,
            -1.0f,
            1.0f);
        // 操作式ミートカーソル版は従来の実測範囲を維持する。
        // タイミング打撃は球の中心が枠内ならホームラン向けの30度に固定する。
        // 枠の上へ1cm外れるごとに+1度、下へ1cm外れるごとに-1度変化させ、最終範囲は0～60度へ収める。
        const float timingVerticalDeltaMeters = spinContactPosition.y - aimPosition.y;
        const float timingVerticalOutsideMeters = (std::max)(
            std::fabs(timingVerticalDeltaMeters) - TIMING_CURSOR_HALF_HEIGHT_METERS,
            0.0f);
        const float timingLaunchAngleOffsetDegrees = std::copysign(
            timingVerticalOutsideMeters * TIMING_LAUNCH_ANGLE_DEGREES_PER_METER,
            timingVerticalDeltaMeters);
        const float launchAngleDegrees = m_controlMode == BattingControlMode::NineGrid
            ? GRID_CENTER_LAUNCH_DEG + gridOffsetY * (gridOffsetY >= 0.0f
                ? GRID_MAX_LAUNCH_DEG - GRID_CENTER_LAUNCH_DEG
                : GRID_CENTER_LAUNCH_DEG - GRID_MIN_LAUNCH_DEG)
            : UsesMeetCursor()
            ? std::clamp(
                8.0f + verticalImpact * 42.0f + contactQuality * 9.0f,
                MIN_LAUNCH_ANGLE_DEGREES,
                MAX_LAUNCH_ANGLE_DEGREES)
            : std::clamp(
                TIMING_CENTER_LAUNCH_ANGLE_DEGREES +
                    timingLaunchAngleOffsetDegrees,
                TIMING_MIN_LAUNCH_ANGLE_DEGREES,
                TIMING_MAX_LAUNCH_ANGLE_DEGREES);

        // 大谷選手級の打球速度へ合わせる。芯なら最速120.0mph（約193km/h）
        // 0.65乗のカーブにより、品質50%前後でも平均打球速度94.9mph（約153km/h）へ近づける
        const float ohtaniQualityResponse = std::pow(
            Saturate(contactQuality),
            OHTANI_EXIT_SPEED_RESPONSE_EXPONENT);
        float exitSpeedMetersPerSecond =
            WEAK_CONTACT_EXIT_SPEED_METERS_PER_SECOND +
            (OHTANI_MAX_EXIT_SPEED_METERS_PER_SECOND - WEAK_CONTACT_EXIT_SPEED_METERS_PER_SECOND) *
                ohtaniQualityResponse;

        // 操作式ミートカーソル版だけは、球の下をこすった時の並進速度損失を従来どおり適用する。
        // タイミング打撃は速度を左右差だけで決める仕様なので、上下位置によって最大初速が落ちないよう除外する。
        const float undercutAmount = UsesMeetCursor()
            ? (std::max)(verticalImpact, 0.0f)
            : 0.0f;
        const float undercutExitSpeedLoss =
            MAX_UNDERCUT_EXIT_SPEED_LOSS_RATIO *
            std::pow(undercutAmount, UNDERCUT_SPEED_LOSS_EXPONENT);
        exitSpeedMetersPerSecond *= 1.0f - undercutExitSpeedLoss;
        // ファウルラインは着地時の大表示と同じ±45度を使う
        const bool isFoul = !BattedBallJudge::IsFairAngle(sprayAngleDegrees);
        if (isFoul)
        {
            exitSpeedMetersPerSecond *= 0.82f;
        }

        const float sprayRadians = sprayAngleDegrees * PI / 180.0f;
        const float launchRadians = launchAngleDegrees * PI / 180.0f;
        const float horizontalSpeed = exitSpeedMetersPerSecond * std::cos(launchRadians);

        const Vector3 outgoingVelocity = {
            std::sin(sprayRadians) * horizontalSpeed,
            std::sin(launchRadians) * exitSpeedMetersPerSecond,
            -std::cos(sprayRadians) * horizontalSpeed,
        };

        // 打球方向、上方向、それらに直角な方向で直交座標を作るため、左右へ飛んだ打球でも回転軸が追従する
        const Vector3 travelDirection = NormalizeOrFallback(outgoingVelocity, { 0.0f, 0.0f, -1.0f });
        const Vector3 horizontalTravelDirection = NormalizeOrFallback(
            { travelDirection.x, 0.0f, travelDirection.z },
            { 0.0f, 0.0f, -1.0f });
        const Vector3 worldUp = { 0.0f, 1.0f, 0.0f };

        // この軸へ正回転を与えると、マグヌス力が上向きになるためバックスピンになる
        const Vector3 backspinAxis = NormalizeOrFallback(
            Cross(horizontalTravelDirection, worldUp),
            { 1.0f, 0.0f, 0.0f });

        const Vector3 sidespinAxis = NormalizeOrFallback(
            Cross(backspinAxis, travelDirection),
            worldUp);

        // rad/sで渡された投球角速度をrpmベクトルへ戻し、打球側の3軸へ射影できる形にする
        const Vector3 incomingSpinRpmVector =
            incomingAngularVelocity / RPM_TO_RADIANS_PER_SECOND;

        // 円柱バットの上下接触による歯車効果を作る
        // 球より下へ当たれば正のバックスピン、上へ当たれば負のトップスピンを必ず与える
        float batVerticalGearSpinRpm = 0.0f;
        const float absoluteVerticalImpact = std::fabs(verticalImpact);
        // 操作式カーソルは微入力で回転が反転しないよう中立域を残す。
        // タイミング打撃は上下関係をそのまま回転方向へ反映するため、中立域を0にして符号を保証する。
        const float verticalGearEffectDeadZone = UsesMeetCursor()
            ? VERTICAL_GEAR_EFFECT_DEAD_ZONE
            : 0.0f;
        if (absoluteVerticalImpact > verticalGearEffectDeadZone)
        {
            const float normalizedVerticalGearContact = std::clamp(
                (absoluteVerticalImpact - verticalGearEffectDeadZone) /
                    (1.0f - verticalGearEffectDeadZone),
                0.0f,
                1.0f);
            const float verticalGearSpinMagnitudeRpm =
                2800.0f +
                normalizedVerticalGearContact * (1000.0f + contactQuality * 500.0f);
            batVerticalGearSpinRpm = std::copysign(
                verticalGearSpinMagnitudeRpm,
                verticalImpact);
        }

        // 投球と打球では進行方向が反転するため、同じワールド回転軸を引き継ぐだけで回転種類が逆になる
        // カーブ系のトップスピンは強いバックスピンへ、ストレート系のバックスピンはトップスピンへ変換される
        const float pitchTransferredBackspinRpm =
            Dot(incomingSpinRpmVector, backspinAxis) * PITCH_BACKSPIN_GEAR_TRANSFER;
        const float rawBackspinRpm = std::clamp(
            batVerticalGearSpinRpm + pitchTransferredBackspinRpm,
            -5200.0f,
            5200.0f);

        // バットの左右どちらへ当たったかも円柱面の歯車効果としてサイドスピンへ加える
        // 固定スライスを廃止したため、芯付近ならこの成分は0になり横回転しすぎない
        const float horizontalContactGearSpinRpm =
            -horizontalImpact * (1050.0f + contactQuality * 250.0f);

        // スライダー・シュート・ツーシーム・スイーパーなどが持つ横回転を、打球方向基準の横回転へ移す
        const float pitchTransferredSidespinRpm =
            Dot(incomingSpinRpmVector, sidespinAxis) * PITCH_SIDESPIN_GEAR_TRANSFER;

        // 打者の左右を理由にしたスライス回転は加えず、接触位置と投球の実横回転だけを合成する
        const float rawSidespinRpm = std::clamp(
            horizontalContactGearSpinRpm + pitchTransferredSidespinRpm,
            -2600.0f,
            2600.0f);

        // 芯を外した接触で生まれるジャイロ成分へ、投球のジャイロ軸を少量だけ引き継ぐ
        const float batGyroSpinRpm =
            (1.0f - contactQuality) * 500.0f + std::fabs(normalizedTiming) * 250.0f;
        const float pitchTransferredGyroRpm =
            Dot(incomingSpinRpmVector, travelDirection) * PITCH_GYRO_TRANSFER;
        const float rawGyroSpinRpm = std::clamp(
            batGyroSpinRpm + pitchTransferredGyroRpm,
            -1800.0f,
            1800.0f);

        const float rawTotalSpinRpm = std::sqrt(
            rawBackspinRpm * rawBackspinRpm +
            rawSidespinRpm * rawSidespinRpm +
            rawGyroSpinRpm * rawGyroSpinRpm);

        // 芯位置はX/Yの実距離、軌道一致は理想インパクト時刻との差で判定する。
        // 両方を同時に満たす完全衝突では、投球由来の回転も含めて打球を0rpmにする。
        const float coreOffsetMeters = std::sqrt(
            (spinContactPosition.x - aimPosition.x) * (spinContactPosition.x - aimPosition.x) +
            (spinContactPosition.y - aimPosition.y) * (spinContactPosition.y - aimPosition.y));
        const bool isPerfectCoreContact =
            coreOffsetMeters <= PERFECT_CORE_CONTACT_TOLERANCE_METERS;
        const bool doesSwingPathMatchBallPath =
            std::fabs(timingFromCenter) <= PERFECT_SWING_PATH_PROGRESS_TOLERANCE;
        const bool isPerfectZeroSpinContact =
            isPerfectCoreContact && doesSwingPathMatchBallPath;

        // 通常打球は3軸を同じ倍率で縮めるため回転軸を保ったまま2500rpmへ制限する。
        // 完全一致時だけ倍率を0にし、物理・3D回転・HUD表示のすべてを厳密に0へ揃える。
        const float spinLimitScale = isPerfectZeroSpinContact
            ? 0.0f
            : ((rawTotalSpinRpm > MAX_BATTED_BALL_SPIN_RATE_RPM)
                ? MAX_BATTED_BALL_SPIN_RATE_RPM / rawTotalSpinRpm
                : 1.0f);
        const float backspinRpm = rawBackspinRpm * spinLimitScale;
        const float sidespinRpm = rawSidespinRpm * spinLimitScale;
        const float gyroSpinRpm = rawGyroSpinRpm * spinLimitScale;
        const float transverseSpinRpm = std::sqrt(
            backspinRpm * backspinRpm + sidespinRpm * sidespinRpm);
        const float totalSpinRpm = std::sqrt(
            transverseSpinRpm * transverseSpinRpm + gyroSpinRpm * gyroSpinRpm);
        const float spinEfficiency = (totalSpinRpm > 0.0001f)
            ? std::clamp(transverseSpinRpm / totalSpinRpm, 0.0f, 1.0f)
            : 0.0f;

        // 各rpmをrad/sへ変換して合成する。BallPhysicsと3Dモデル描画がこの同じベクトルを参照する
        const Vector3 outgoingAngularVelocity =
            backspinAxis * (backspinRpm * RPM_TO_RADIANS_PER_SECOND) +
            sidespinAxis * (sidespinRpm * RPM_TO_RADIANS_PER_SECOND) +
            travelDirection * (gyroSpinRpm * RPM_TO_RADIANS_PER_SECOND);

        contact.madeContact = true;
        contact.isFoul = isFoul;
        contact.segmentRatio = segmentRatio;
        contact.contactPosition = closestBallPosition;
        contact.outgoingVelocity = outgoingVelocity;
        contact.outgoingAngularVelocity = outgoingAngularVelocity;
        contact.spinEfficiency = spinEfficiency;
        contact.exitSpeedKmh = exitSpeedMetersPerSecond * 3.6f;
        contact.launchAngleDegrees = launchAngleDegrees;
        contact.sprayAngleDegrees = sprayAngleDegrees;
        contact.spinRateRpm = totalSpinRpm;

        // 0度を純バックスピンとし、正負でサイドスピン方向の違いが分かる表示用角度
        contact.spinAxisDegrees = std::atan2(sidespinRpm, backspinRpm) * 180.0f / PI;
        contact.timingOffset = normalizedTiming;
        contact.contactQuality = contactQuality;

        StoreContactResult(contact);
        return contact;
    }

    void BattingSystem::RegisterPlateCrossing(
        const Vector3& previousBallPosition,
        const Vector3& currentBallPosition,
        float ballRadius,
        const Vector3& strikeZoneCrossingPosition)
    {
        if (m_result == BattingResult::Fair || m_result == BattingResult::Foul)
        {
            return;
        }

        const bool crossedForward =
            previousBallPosition.z <= m_contactPlaneZ &&
            currentBallPosition.z >= m_contactPlaneZ;
        if (!crossedForward)
        {
            return;
        }

        if (m_swingUsedThisPitch)
        {
            m_result = BattingResult::SwingAndMiss;
            return;
        }

        // 見逃しもタイミング打撃と同じ実ゾーン通過位置で判定し、低い球の結果表示をボールへ揃える
        m_result = IsBallInsideStrikeZone(strikeZoneCrossingPosition, ballRadius)
            ? BattingResult::TakenStrike
            : BattingResult::TakenBall;
    }

    bool BattingSystem::IsBallInsideStrikeZone(
        const Vector3& strikeZonePosition,
        float ballRadius) const noexcept
    {
        // 野球のストライク判定と同じく、ボール外周がゾーンの線へ少しでも触れていればストライクに含める
        const float safeBallRadius = (std::max)(ballRadius, 0.0f);
        const bool insideHorizontal =
            std::fabs(strikeZonePosition.x) <= m_strikeZoneHalfWidth + safeBallRadius;
        const bool insideVertical =
            strikeZonePosition.y >= m_strikeZoneBottom - safeBallRadius &&
            strikeZonePosition.y <= m_strikeZoneTop + safeBallRadius;
        return insideHorizontal && insideVertical;
    }

    Vector3 BattingSystem::GetAimPosition() const noexcept
    {
        return { m_aimX, m_aimY, m_contactPlaneZ };
    }

    Vector3 BattingSystem::GetAimHalfExtents() const noexcept
    {
        if (m_controlMode == BattingControlMode::NineGrid)
            return { m_strikeZoneHalfWidth / 3.0f, (m_strikeZoneTop - m_strikeZoneBottom) / 6.0f, 0.0f };
        // タイミング打撃も元の一辺23cmへ戻したため、両方式で同じ半幅・半高さを返す。
        // Zは平面カーソルでは使わない。
        return { BAT_CONTACT_RADIUS_METERS, BAT_CONTACT_RADIUS_METERS, 0.0f };
    }

    void BattingSystem::SetAimPosition(float aimX, float aimY) noexcept
    {
        // Scene側の乱数や将来の外部設定が範囲外でも、カーソル中心は必ずストライクゾーン内に置く。
        m_aimX = std::clamp(aimX, -m_strikeZoneHalfWidth, m_strikeZoneHalfWidth);
        m_aimY = std::clamp(aimY, m_strikeZoneBottom, m_strikeZoneTop);
    }

    float BattingSystem::GetSwingProgress() const noexcept
    {
        if (!m_swingUsedThisPitch)
        {
            return 0.0f;
        }
        return Saturate(m_swingTimerSeconds / SWING_DURATION_SECONDS);
    }

    bool BattingSystem::IsHitStopActive() const noexcept
    {
        return m_hitStopRemainingSeconds > 0.0f;
    }

    BattingResult BattingSystem::GetResult() const noexcept
    {
        return m_result;
    }

    const char* BattingSystem::GetResultLabel() const noexcept
    {
        switch (m_result)
        {
        case BattingResult::Swinging:      return "スイング中";
        case BattingResult::Fair:          return "フェア";
        case BattingResult::Foul:          return "ファウル";
        case BattingResult::SwingAndMiss:  return "空振り";
        case BattingResult::TakenStrike:   return "見逃しストライク";
        case BattingResult::TakenBall:     return "ボール";
        case BattingResult::Ready:
        default:                           return "待機中";
        }
    }

    const char* BattingSystem::GetTimingLabel() const noexcept
    {
        if (m_result != BattingResult::Fair && m_result != BattingResult::Foul)
        {
            return "---";
        }
        if (m_lastTimingOffset > 0.16f) { return "早い"; }
        if (m_lastTimingOffset < -0.16f) { return "遅い"; }
        return "ジャスト";
    }

    float BattingSystem::GetExitSpeedKmh() const noexcept
    {
        return m_lastExitSpeedKmh;
    }

    float BattingSystem::GetLaunchAngleDegrees() const noexcept
    {
        return m_lastLaunchAngleDegrees;
    }

    float BattingSystem::GetContactQuality() const noexcept
    {
        return m_lastContactQuality;
    }

    float BattingSystem::GetSpinRateRpm() const noexcept
    {
        return m_lastSpinRateRpm;
    }

    float BattingSystem::GetSpinAxisDegrees() const noexcept
    {
        return m_lastSpinAxisDegrees;
    }

    void BattingSystem::OverrideLastContactBallistics(
        float exitSpeedKmh,
        float launchAngleDegrees) noexcept
    {
        // 接触成立後だけ値を更新し、投球前や空振り時のHUDへ架空の打球値を出さない
        if (m_result != BattingResult::Fair && m_result != BattingResult::Foul)
        {
            return;
        }

        m_lastExitSpeedKmh = (std::max)(exitSpeedKmh, 0.0f);
        m_lastLaunchAngleDegrees = launchAngleDegrees;
    }

    void BattingSystem::FinalizeLastContactFairFoul(bool isFoul) noexcept
    {
        // 打球が成立した投球だけを書き換え、見逃しや空振りの結果には触れません。
        if (m_result != BattingResult::Fair && m_result != BattingResult::Foul)
        {
            return;
        }

        // HUDとB/S/O計算が、最初の着地点で確定したフェア／ファウルと同じ結果を見るようにします。
        m_result = isFoul ? BattingResult::Foul : BattingResult::Fair;
    }

    BattingControlMode BattingSystem::GetControlMode() const noexcept
    {
        return m_controlMode;
    }

    bool BattingSystem::UsesMeetCursor() const noexcept
    {
        return m_controlMode == BattingControlMode::MeetCursor;
    }

    const char* BattingSystem::GetControlModeLabel() const noexcept
    {
        if (m_controlMode == BattingControlMode::NineGrid) return "9分割打撃";
        return UsesMeetCursor() ? "ミートカーソル" : "タイミング打撃";
    }

    void BattingSystem::StoreContactResult(const BattingContactResult& contact)
    {
        m_result = contact.isFoul ? BattingResult::Foul : BattingResult::Fair;
        m_lastExitSpeedKmh = contact.exitSpeedKmh;
        m_lastLaunchAngleDegrees = contact.launchAngleDegrees;
        m_lastSprayAngleDegrees = contact.sprayAngleDegrees;
        m_lastTimingOffset = contact.timingOffset;
        m_lastContactQuality = contact.contactQuality;
        m_lastSpinRateRpm = contact.spinRateRpm;
        m_lastSpinAxisDegrees = contact.spinAxisDegrees;

        m_hitStopRemainingSeconds = 0.045f + contact.contactQuality * 0.050f;
    }

    float BattingSystem::Saturate(float value)
    {
        return std::clamp(value, 0.0f, 1.0f);
    }

    Vector3 BattingSystem::GetClosestPointOnSegment(
        const Vector3& segmentStart,
        const Vector3& segmentEnd,
        const Vector3& point,
        float& outSegmentRatio)
    {
        const Vector3 segment = segmentEnd - segmentStart;
        const float lengthSquared = LengthSquared(segment);
        if (lengthSquared <= 0.000001f)
        {
            outSegmentRatio = 0.0f;
            return segmentStart;
        }

        outSegmentRatio = Saturate(Dot(point - segmentStart, segment) / lengthSquared);
        return segmentStart + segment * outSegmentRatio;
    }
}
