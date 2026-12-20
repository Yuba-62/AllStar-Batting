#include "Pitch/PitchWheel.h"
#include "Pitch/PitchDebugScene.h"
#include "Pitch/BattingCenter.h"
#include "Pitch/PitchTunnelTrajectory.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "Pitch/PitchVisualConstants.h"
#include "Pitch/PlayAudio.h"
#include "Pitch/StrikeoutAudio.h"
#include "Pitch/StrikeoutBoard.h"
#include "Pitch/PitchModeStrategy.h"

namespace PitchScenes
{
namespace
{
    struct PredictedBattedBallFlight
    {
        float apexHeightMeters = 0.0f;
        float landingDistanceMeters = 0.0f;
    };

    // 実際の打球更新と同じRK4・空力係数を使い、最初の接地までの最高点と水平飛距離を予測する
    PredictedBattedBallFlight PredictBattedBallFlight(
        const Vector3& contactPosition,
        const Vector3& battedBallOrigin,
        const Vector3& initialVelocity,
        const MagnusPhysicsParameters& parameters)
    {
        constexpr float PREDICTION_STEP_SECONDS = 1.0f / 120.0f;
        constexpr float MAX_PREDICTION_SECONDS = 20.0f;

        PhysicsState state = { contactPosition, initialVelocity };
        PredictedBattedBallFlight prediction = {};
        prediction.apexHeightMeters = contactPosition.y;

        const int maximumStepCount = static_cast<int>(
            MAX_PREDICTION_SECONDS / PREDICTION_STEP_SECONDS);
        for (int step = 0; step < maximumStepCount; ++step)
        {
            const PhysicsState previousState = state;
            state = BallPhysics::IntegrateRK4(state, parameters, PREDICTION_STEP_SECONDS);
            prediction.apexHeightMeters = (std::max)(
                prediction.apexHeightMeters,
                state.position.y);

            if (previousState.position.y > BASEBALL_REAL_RADIUS_METERS &&
                state.position.y <= BASEBALL_REAL_RADIUS_METERS &&
                state.velocity.y <= 0.0f)
            {
                // 接地面をまたいだ1ステップを線形補間し、フレーム幅による飛距離誤差を減らす
                const float deltaY = state.position.y - previousState.position.y;
                const float groundRatio = (std::fabs(deltaY) > 0.000001f)
                    ? std::clamp(
                        (BASEBALL_REAL_RADIUS_METERS - previousState.position.y) / deltaY,
                        0.0f,
                        1.0f)
                    : 1.0f;
                const Vector3 landingPosition = previousState.position +
                    (state.position - previousState.position) * groundRatio;
                const float landingOffsetX = landingPosition.x - battedBallOrigin.x;
                const float landingOffsetZ = landingPosition.z - battedBallOrigin.z;
                prediction.landingDistanceMeters = std::sqrt(
                    landingOffsetX * landingOffsetX + landingOffsetZ * landingOffsetZ);
                return prediction;
            }
        }

        // 極端な回転で20秒以内に接地しなくても、最終予測位置を安全側の飛距離として返す
        const float finalOffsetX = state.position.x - battedBallOrigin.x;
        const float finalOffsetZ = state.position.z - battedBallOrigin.z;
        prediction.landingDistanceMeters = std::sqrt(
            finalOffsetX * finalOffsetX + finalOffsetZ * finalOffsetZ);
        return prediction;
    }

    // 実測された最高到達点と最長本塁打を超える入力だけ、方向を保ちながら初速成分を縮める
    // 補正後も同じ空力計算で飛ばすため、飛行中に透明な天井や壁へぶつかる不自然な動きは発生しない
    Vector3 FitBattedBallVelocityToRecordedEnvelope(
        const Vector3& contactPosition,
        const Vector3& battedBallOrigin,
        const Vector3& requestedVelocity,
        const MagnusPhysicsParameters& parameters)
    {
        constexpr int MAXIMUM_FIT_PASSES = 8;
        constexpr float RECORD_SAFETY_RATIO = 0.995f;
        const float targetApexHeight =
            BattedBallJudge::MAX_RECORDED_BATTED_BALL_HEIGHT_METERS * RECORD_SAFETY_RATIO;
        const float targetLandingDistance =
            BattedBallJudge::MAX_RECORDED_HOME_RUN_DISTANCE_METERS * RECORD_SAFETY_RATIO;

        Vector3 fittedVelocity = requestedVelocity;
        for (int pass = 0; pass < MAXIMUM_FIT_PASSES; ++pass)
        {
            const PredictedBattedBallFlight prediction = PredictBattedBallFlight(
                contactPosition,
                battedBallOrigin,
                fittedVelocity,
                parameters);
            bool adjusted = false;

            if (prediction.apexHeightMeters > targetApexHeight && fittedVelocity.y > 0.0f)
            {
                // 高さは上向き初速のおおむね2乗に比例するため、平方根比で一度に過補正しない
                const float predictedRise = (std::max)(
                    prediction.apexHeightMeters - contactPosition.y,
                    0.001f);
                const float targetRise = (std::max)(
                    targetApexHeight - contactPosition.y,
                    0.001f);
                const float verticalScale = std::clamp(
                    std::sqrt(targetRise / predictedRise) * 0.995f,
                    0.50f,
                    1.0f);
                fittedVelocity.y *= verticalScale;
                adjusted = true;
            }

            if (prediction.landingDistanceMeters > targetLandingDistance)
            {
                // 飛距離も速度のおおむね2乗で変わるため、水平成分を平方根比で段階的に収める
                const float horizontalScale = std::clamp(
                    std::sqrt(targetLandingDistance / prediction.landingDistanceMeters) * 0.995f,
                    0.60f,
                    1.0f);
                fittedVelocity.x *= horizontalScale;
                fittedVelocity.z *= horizontalScale;
                adjusted = true;
            }

            if (!adjusted)
            {
                break;
            }
        }
        return fittedVelocity;
    }
}

void PitchDebugScene::PreparePitchWheelAngles()
{
    const int count=static_cast<int>(GetPitchSettingCount());
    m_pitchWheelHoverAmounts.assign(count,0.0f);
    m_pitchWheelHovered=-1;
    if (m_pitchWheelPlayer == m_playerIndex) return;
    m_pitchWheelPlayer = m_playerIndex;
    m_pitchWheelAngles.assign(count,-1.57079633f);
    int fast=0;
    for(int i=0;i<count;++i) if(std::strcmp(GetCurrentPitchSettings()[i].name,"FAST")==0){fast=i;break;}
    float speed=0;
    const auto reference=TraceTunnelPitch(m_playerIndex,fast,speed);
    for(int i=0;i<count;++i){
        if(i==fast || std::strstr(GetCurrentPitchSettings()[i].name,"FAST")) continue;
        const auto curve=TraceTunnelPitch(m_playerIndex,i,speed,&reference);
        const Vector3 delta=curve.back()-reference.back();
        // 捕手から見て右=-X、画面下=-Y。
        if(delta.x*delta.x+delta.y*delta.y>.000001f)
            m_pitchWheelAngles[i]=std::atan2(-delta.y,-delta.x);
    }
    // 実際の変化角を保持し、重なる球種だけ最小限ずらす（円周の継ぎ目も考慮）。
    constexpr float minimumGap=0.24f;
    for(int pass=0;pass<40;++pass) {
        for(int i=0;i<count;++i) for(int j=i+1;j<count;++j) {
            const float d=std::remainder(m_pitchWheelAngles[j]-m_pitchWheelAngles[i],6.2831853f);
            if(std::fabs(d)>=minimumGap) continue;
            const float correction=(minimumGap-std::fabs(d))*.5f*(d<0?-1.0f:1.0f);
            m_pitchWheelAngles[i]=std::remainder(m_pitchWheelAngles[i]-correction,6.2831853f);
            m_pitchWheelAngles[j]=std::remainder(m_pitchWheelAngles[j]+correction,6.2831853f);
        }
    }
}
void PitchDebugScene::PrepareNineGridMarker()
{
    // 実投球は書き換えず、ゾーン通過位置だけを描画用に保存する。
    m_nineGridActualArrival = GetTrajectoryPositionAtZ(STRIKE_ZONE_Z_METERS);
    m_nineGridStraightArrival = m_nineGridActualArrival;
    const auto isStraight = [](const PitchSetting& pitch)
    {
        return std::strcmp(pitch.name, "FAST") == 0 || std::strstr(pitch.name, "-FAST") != nullptr;
    };
    m_isNineGridStraightPitch = isStraight(GetCurrentPitchSetting());
    if (!m_isNineGridStraightPitch)
    {
        for (size_t i = 0; i < GetPitchSettingCount(); ++i)
        {
            if (!isStraight(GetCurrentPitchSettings()[i])) continue;
            float speed = 0.0f;
            const auto fast = TraceTunnelPitch(m_playerIndex, static_cast<int>(i), speed);
            const auto breaking = TraceTunnelPitch(m_playerIndex, m_pitchType, speed, &fast);
            const Vector3 delta = breaking.back() - fast.back();
            m_nineGridStraightArrival.x -= delta.x;
            m_nineGridStraightArrival.y -= delta.y;
            break;
        }
    }
}

PhysicsState PitchDebugScene::PrepareTunnelPitch(int player, int pitch,
    MagnusPhysicsParameters& parameters) const
{
    PitchDebugScene probe(m_assets, CreateManualPitchModeStrategy(), BattingControlMode::MeetCursor);
    probe.m_isPredictionOnly = true;
    probe.m_playerIndex = player;
    probe.ApplyCurrentPlayerThrowHand();
    probe.m_randomEngine.seed(2026);
    probe.m_pitchType = pitch;
    probe.RefreshKnucklePitchRandomness(probe.GetCurrentPitchSetting());
    probe.ResetRockPhysics();
    parameters = probe.m_rockParameters;
    return probe.m_rockState;
}

std::vector<Vector3> PitchDebugScene::TraceTunnelPitch(int player, int pitch, float& speed,
    const std::vector<Vector3>* reference) const
{
    MagnusPhysicsParameters parameters;
    const PhysicsState launch = PrepareTunnelPitch(player, pitch, parameters);
    speed = std::sqrt(LengthSquared(launch.velocity));
    const auto state = reference ? PitchTunnelTrajectory::Fit(reference->front(),
        PitchTunnelTrajectory::AtZ(*reference, PitchTunnelTrajectory::TunnelZ), speed, parameters)
        : launch;
    return PitchTunnelTrajectory::Trace(state, parameters, PitchTunnelTrajectory::HomeZ);
}

void PitchDebugScene::ResetRockPhysics()
{
    const PitchSetting& setting = GetCurrentPitchSetting();

    const Vector3 releasePosition = GetReleasePoint3D();

    // ストライクゾーン上の赤十字へ向かう初期方向を作る
    // ナックルだけは赤十字から最大15cm散らした位置を実到達目標にし、毎回ぴったり狙い通りに行かないようにする
    const Vector3 redCrossTargetPosition = GetRockTargetPoint3D();
    Vector3 strikeTargetPosition = IsZoneQuiz() ? redCrossTargetPosition : ApplyKnuckleAimScatter(setting, redCrossTargetPosition);
    // 自動投球はボール全体をゾーンに収め、手動投球は指定した距離まで外せる。
    const float inset = m_pitchMode->UsesRandomPitchSelection() && !IsZoneQuiz()
        ? BASEBALL_REAL_RADIUS_METERS + 0.01f : -MANUAL_PITCH_MARGIN_METERS;
    strikeTargetPosition.x = std::clamp(strikeTargetPosition.x,
        -STRIKE_ZONE_WIDTH_METERS*.5f+inset, STRIKE_ZONE_WIDTH_METERS*.5f-inset);
    strikeTargetPosition.y = std::clamp(strikeTargetPosition.y,
        (std::max)(BASEBALL_REAL_RADIUS_METERS, STRIKE_ZONE_BOTTOM_HEIGHT_METERS+inset), STRIKE_ZONE_TOP_HEIGHT_METERS-inset);
    Vector3 direction = strikeTargetPosition - releasePosition;
    const float directionLength = std::sqrt(LengthSquared(direction));
    if (directionLength > 0.0001f)
    {
        direction = direction / directionLength;
    }
    else
    {
        direction = { 0.0f, 0.0f, 1.0f };
    }

    // km/hをm/sへ変換した初速
    const float initialSpeedMetersPerSecond = GetPitchInitialSpeedKmh(setting) / 3.6f;

    // 狙い合わせはストライクゾーン面で行うため、この時間をSolveInitialVelocityForTargetへ渡す
    const float strikeZoneDuration = GetStrikeZoneTravelDurationSeconds(setting);

    // 実際の投球はストライクゾーンで止めず、キャッチャー面まで進めるため、この時間を軌道作成の基準にする
    const float catcherDuration = GetCatcherTravelDurationSeconds(setting);

    m_rockState.position = releasePosition;
    // 初期モデル角度を0度の基準にし、投球開始後に球種ごとのrpmぶんだけ実際の回転軸へ積算する
    m_rockSpinVisualAngleRadians = 0.0f;
    m_rockParameters = CreateMagnusParameters(setting);

    // ナックルだけ、投球ごとに初期縫い目姿勢を少し変える
    ApplyKnuckleWakeSeedForPitch(setting, m_rockParameters);

    // 初速の大きさはinitialSpeedKmhから作った値を保ったまま、リリース方向だけをRK4で探する
    // 前のように速度ベクトルへ直接補正を足すと、球速表示と実際の速さがズレて軌道も不自然になるため
    const Vector3 firstGuessVelocity = direction * initialSpeedMetersPerSecond * SCENE_UNITS_PER_REAL_METER;
    m_rockParameters = ApplyFinalSpeedTargetToParameters(
        setting,
        releasePosition,
        firstGuessVelocity,
        m_rockParameters,
        catcherDuration);
    m_pitchAngularVelocityAtRelease = m_rockParameters.angularVelocity;
    auto aimingParameters = m_rockParameters;
    if (m_isStrikeout)
    {
        m_strikeoutFlightEffectEnded = false;
        m_strikeoutVisualSpinRadiansPerSecond =
            std::sqrt(LengthSquared(m_pitchAngularVelocityAtRelease)) * STRIKEOUT_VISUAL_SPIN_SCALE;
        // 同じ初速の270度ストレートを照準の基準にする。実投球には選択球種の空力を使う。
        PitchSetting straight = setting;
        straight.name = "FAST";
        straight.physics.spinAxisDegrees = 270.0f;
        straight.physics.spinRateRpm = 2200.0f;
        straight.physics.spinEfficiency = 1.0f;
        straight.physics.dragCoefficient = 0.0f;
        aimingParameters = CreateMagnusParameters(straight);
        strikeTargetPosition = redCrossTargetPosition;
    }
    m_rockState.velocity = SolveInitialVelocityForTarget(
        releasePosition,
        strikeTargetPosition,
        firstGuessVelocity,
        aimingParameters,
        strikeZoneDuration);
    m_currentSpeedKmh = ConvertVelocityToKmh(m_rockState.velocity);
    m_predictedFinalSpeedKmh = m_currentSpeedKmh;

    // 空気抵抗や変化量で予定時間内に届かない球種でも、軌道を曲げずにキャッチャー面まで積分する
    // ストライクゾーン面の赤十字通過時間も同時に拾い、実際の投球終了時間はキャッチャー面の通過時間にする
    float reachedStrikeZoneTime = strikeZoneDuration;
    float reachedCatcherTime = catcherDuration;
    const float maxTrajectoryTime = (std::max)(catcherDuration * 3.0f, catcherDuration + 1.0f);
    m_rockTrajectory = BuildPitchTrajectoryWithoutCorrection(
        m_rockState,
        m_rockParameters,
        maxTrajectoryTime,
        1.0f / 120.0f,
        &reachedStrikeZoneTime,
        &reachedCatcherTime,
        &m_predictedFinalSpeedKmh);
    m_pitchDurationSeconds = reachedCatcherTime;
}

std::vector<TrajectoryPoint> PitchDebugScene::BuildPitchTrajectoryWithoutCorrection(
    const PhysicsState& initialState,
    const MagnusPhysicsParameters& parameters,
    float totalTime,
    float stepTime,
    float* reachedStrikeZoneTimeSeconds,
    float* reachedCatcherTimeSeconds,
    float* reachedCatcherSpeedKmh) const
{
    // 無限ループや0除算を避けるため、時間と刻み幅を安全な値へ丸める
    const float safeTotalTime = (std::max)(totalTime, 0.001f);
    const float safeStepTime = (std::max)(stepTime, 0.001f);

    // 軌道点の配列。最後にターゲット点を追加する補正はせず、RK4で進んだ位置だけを保存する
    std::vector<TrajectoryPoint> points;
    points.reserve(static_cast<size_t>(safeTotalTime / safeStepTime) + 2);

    // RK4で進める一時状態。実際のRock状態は変更しない
    PhysicsState state = initialState;
    points.push_back({ state.position });

    // ストライクゾーンは途中通過点なので、ここでは打ち切らず時刻だけ記録する
    bool hasRecordedStrikeZoneTime = false;
    float elapsedTime = 0.0f;
    while (elapsedTime < safeTotalTime)
    {
        const float remainingTime = safeTotalTime - elapsedTime;
        const float step = (safeStepTime < remainingTime) ? safeStepTime : remainingTime;
        const PhysicsState previousState = state;
        state = BallPhysics::IntegrateRK4(state, parameters, step);
        elapsedTime += step;

        // ストライクゾーン面を通過したら、その時刻だけを記録する
        if (!hasRecordedStrikeZoneTime && HasCrossedStrikeZonePlane(previousState.position, state.position))
        {
            const float crossingRatio = GetStrikeZoneCrossingRatio(previousState.position, state.position);
            if (reachedStrikeZoneTimeSeconds != nullptr)
            {
                *reachedStrikeZoneTimeSeconds = elapsedTime - step + step * crossingRatio;
            }
            hasRecordedStrikeZoneTime = true;
        }

        // キャッチャー面を通過したら、その位置を線形補間して最後の点にする
        // ここが実際の投球終了位置なので、ストライクゾーンではなくこの面で軌道を打ち切る
        if (HasCrossedCatcherPlane(previousState.position, state.position))
        {
            const float crossingRatio = GetCatcherCrossingRatio(previousState.position, state.position);
            points.push_back({ InterpolateToCatcherPlane(previousState.position, state.position, crossingRatio) });
            if (reachedCatcherSpeedKmh != nullptr)
            {
                const Vector3 catcherVelocity = previousState.velocity + (state.velocity - previousState.velocity) * crossingRatio;
                *reachedCatcherSpeedKmh = ConvertVelocityToKmh(catcherVelocity);
            }
            if (reachedCatcherTimeSeconds != nullptr)
            {
                *reachedCatcherTimeSeconds = elapsedTime - step + step * crossingRatio;
            }
            return points;
        }

        points.push_back({ state.position });
    }

    if (reachedStrikeZoneTimeSeconds != nullptr && !hasRecordedStrikeZoneTime)
    {
        *reachedStrikeZoneTimeSeconds = safeTotalTime;
    }
    if (reachedCatcherTimeSeconds != nullptr)
    {
        *reachedCatcherTimeSeconds = safeTotalTime;
    }
    if (reachedCatcherSpeedKmh != nullptr)
    {
        *reachedCatcherSpeedKmh = ConvertVelocityToKmh(state.velocity);
    }
    return points;
}

bool PitchDebugScene::HasCrossedZPlane(const Vector3& previousPosition, const Vector3& currentPosition, float targetZ) const
{
    return previousPosition.z < targetZ && currentPosition.z >= targetZ;
}

float PitchDebugScene::GetZPlaneCrossingRatio(const Vector3& previousPosition, const Vector3& currentPosition, float targetZ) const
{
    const float deltaZ = currentPosition.z - previousPosition.z;
    if (std::fabs(deltaZ) <= 0.00001f)
    {
        return 1.0f;
    }
    return std::clamp((targetZ - previousPosition.z) / deltaZ, 0.0f, 1.0f);
}

Vector3 PitchDebugScene::InterpolateToZPlane(const Vector3& previousPosition, const Vector3& currentPosition, float crossingRatio, float targetZ) const
{
    Vector3 position = previousPosition + (currentPosition - previousPosition) * crossingRatio;
    position.z = targetZ;
    return position;
}

bool PitchDebugScene::HasCrossedStrikeZonePlane(const Vector3& previousPosition, const Vector3& currentPosition) const
{
    return HasCrossedZPlane(previousPosition, currentPosition, STRIKE_ZONE_Z_METERS);
}

float PitchDebugScene::GetStrikeZoneCrossingRatio(const Vector3& previousPosition, const Vector3& currentPosition) const
{
    return GetZPlaneCrossingRatio(previousPosition, currentPosition, STRIKE_ZONE_Z_METERS);
}

Vector3 PitchDebugScene::InterpolateToStrikeZonePlane(const Vector3& previousPosition, const Vector3& currentPosition, float crossingRatio) const
{
    return InterpolateToZPlane(previousPosition, currentPosition, crossingRatio, STRIKE_ZONE_Z_METERS);
}

bool PitchDebugScene::HasCrossedCatcherPlane(const Vector3& previousPosition, const Vector3& currentPosition) const
{
    return HasCrossedZPlane(previousPosition, currentPosition, CATCHER_Z_METERS);
}

float PitchDebugScene::GetCatcherCrossingRatio(const Vector3& previousPosition, const Vector3& currentPosition) const
{
    return GetZPlaneCrossingRatio(previousPosition, currentPosition, CATCHER_Z_METERS);
}

Vector3 PitchDebugScene::InterpolateToCatcherPlane(const Vector3& previousPosition, const Vector3& currentPosition, float crossingRatio) const
{
    return InterpolateToZPlane(previousPosition, currentPosition, crossingRatio, CATCHER_Z_METERS);
}

Vector3 PitchDebugScene::SimulateStrikeZoneArrivalPosition(const Vector3& releasePosition, const Vector3& initialVelocity, const MagnusPhysicsParameters& parameters, float duration) const
{
    PhysicsState simulatedState = {};
    simulatedState.position = releasePosition;
    simulatedState.velocity = initialVelocity;

    // 細かい時間刻みでRK4積分することで、ストライクゾーン面の通過位置を安定して求める
    constexpr float STEP_TIME = 1.0f / 120.0f;

    // 遅い球・空気抵抗が強い球でも面に届くまで試算できるよう、目安時間より長めに見
    const float maxSimulationTime = (std::max)(duration * 3.0f, duration + 1.0f);
    float elapsedTime = 0.0f;
    while (elapsedTime < maxSimulationTime)
    {
        const float remainingTime = maxSimulationTime - elapsedTime;
        const float step = (STEP_TIME < remainingTime) ? STEP_TIME : remainingTime;
        const PhysicsState previousState = simulatedState;
        simulatedState = BallPhysics::IntegrateRK4(simulatedState, parameters, step);
        elapsedTime += step;

        // ストライクゾーン面をまたいだ瞬間だけを線形補間して返す
        if (HasCrossedStrikeZonePlane(previousState.position, simulatedState.position))
        {
            const float crossingRatio = GetStrikeZoneCrossingRatio(previousState.position, simulatedState.position);
            return InterpolateToStrikeZonePlane(previousState.position, simulatedState.position, crossingRatio);
        }
    }

    // 万一ストライクゾーン面まで届かなかった場合は、最後に試算した位置を返す
    // 固定球速の方向調整で使うため、速度の大きさを増やすような補正はここでは行わない
    return simulatedState.position;
}

Vector3 PitchDebugScene::SolveInitialVelocityForTarget(const Vector3& releasePosition, const Vector3& targetPosition, const Vector3& firstGuessVelocity, const MagnusPhysicsParameters& parameters, float duration) const
{
    const float fixedSpeed = std::sqrt(LengthSquared(firstGuessVelocity));
    if (fixedSpeed <= 0.001f)
    {
        return firstGuessVelocity;
    }

    Vector3 compensatedTarget = targetPosition;
    Vector3 solvedVelocity = firstGuessVelocity;

    // RK4で通過点を試算し、ズレを仮ターゲットへ戻す処理を数回繰り返す
    constexpr int SOLVE_ITERATION_COUNT = 14;
    constexpr float TARGET_ERROR_TOLERANCE = 0.003f;
    constexpr float COMPENSATION_GAIN = 0.90f;
    for (int i = 0; i < SOLVE_ITERATION_COUNT; ++i)
    {
        Vector3 direction = compensatedTarget - releasePosition;
        const float directionLength = std::sqrt(LengthSquared(direction));
        if (directionLength > 0.0001f)
        {
            direction = direction / directionLength;
        }
        else
        {
            direction = { 0.0f, 0.0f, 1.0f };
        }

        solvedVelocity = direction * fixedSpeed;

        const Vector3 arrivalPosition = SimulateStrikeZoneArrivalPosition(releasePosition, solvedVelocity, parameters, duration);
        const Vector3 error = targetPosition - arrivalPosition;
        const Vector3 screenPlaneError = { error.x, error.y, 0.0f };
        if (LengthSquared(screenPlaneError) <= TARGET_ERROR_TOLERANCE * TARGET_ERROR_TOLERANCE)
        {
            break;
        }

        compensatedTarget += screenPlaneError * COMPENSATION_GAIN;
        compensatedTarget.z = targetPosition.z;
    }

    return solvedVelocity;
}

void PitchDebugScene::AdvancePitchSpin(float physicsSeconds)
{
    const float radiansPerSecond = std::sqrt(LengthSquared(m_rockParameters.angularVelocity));
    m_rockSpinVisualAngleRadians += radiansPerSecond * physicsSeconds;
}

void PitchDebugScene::CapturePitchRenderPose(float deltaTime)
{
    m_previousPitchPosition = m_rockState.position;
    m_previousPitchSpin = m_rockSpinVisualAngleRadians;
    m_pitchRenderStep = deltaTime;
}

void PitchDebugScene::UpdateStrikeoutBall(float deltaTime)
{
    CapturePitchRenderPose(deltaTime);
    constexpr float radius = BASEBALL_REAL_RADIUS_METERS;
    constexpr float trailSampleSpacing = 0.30f;
    const float releaseZ = GetReleasePoint3D().z;
    const float effectStartZ = releaseZ +
        (STRIKE_ZONE_Z_METERS - releaseZ) * STRIKEOUT_EFFECT_START_RATIO;
    // 静止直前の微小な反発を除き、それぞれの面に当たった時点で鳴らす。
    constexpr float minAudibleImpactSpeed = .85f;
    float remaining = std::clamp(deltaTime, 0.0f, .1f);
    while (remaining > .00001f)
    {
        const float step = (std::min)(remaining, 1.0f/480.0f);
        remaining -= step;
        m_rockSpinVisualAngleRadians += m_strikeoutVisualSpinRadiansPerSecond * step;
        const Vector3 previous = m_rockState.position;
        m_rockState = BallPhysics::IntegrateRK4(m_rockState,m_rockParameters,step);
        auto& position = m_rockState.position;
        auto& velocity = m_rockState.velocity;
        const auto bounce = [&](const Vector3& normal, float restitution, float grip,
            StrikeoutAudio::Surface surface) {
            m_strikeoutFlightEffectEnded = true;
            const float incoming = Dot(velocity,normal);
            if (incoming >= 0) return;
            velocity = (velocity-normal*incoming)*grip-normal*(incoming*restitution);
            // 反発後はマグヌス効果を切り、縫い目の回転は接触面に応じて減速させる。
            m_rockParameters.angularVelocity = {};
            m_strikeoutVisualSpinRadiansPerSecond *= grip;
            if (m_soundEnabled && (-incoming > minAudibleImpactSpeed || surface == StrikeoutAudio::Surface::PanelHit))
                StrikeoutAudio::Play(surface);
        };
        // 地面に先に当たる場合は、地面より先の軌道を看板の判定に使わない。
        Vector3 boardSweepEnd = position;
        if (previous.y >= radius && position.y < radius)
        {
            const float fraction = (previous.y-radius)/(previous.y-position.y);
            boardSweepEnd = previous+(position-previous)*fraction;
        }
        const auto contact = StrikeoutBoard::FindContact(previous,boardSweepEnd,
            STRIKE_ZONE_Z_METERS,radius,m_strikeoutHit);
        if (contact.hit)
        {
            position = contact.center + contact.normal*.001f;
            const bool scored = ScoreStrikeoutPanels(contact.panelMask);
            bounce(contact.normal,.36f,.82f,
                scored ? StrikeoutAudio::Surface::PanelHit : StrikeoutAudio::Surface::Board);
        }
        Vector3 normal{};
        if (BattingCenter::ClipToNet(previous,position,STRIKE_ZONE_Z_METERS,radius,&normal))
        {
            m_centerActivity.HitNet(position-Vector3{0,0,STRIKE_ZONE_Z_METERS},normal,velocity);
            position = position + normal*.001f;
            bounce(normal,BattingCenter::NET_RESTITUTION_INITIAL,.60f,StrikeoutAudio::Surface::Net);
        }
        if (position.y < radius)
        {
            position.y = radius;
            bounce({0,1,0},.48f,.92f,StrikeoutAudio::Surface::Ground);
        }
        // 最初の接触かパネル面の通過まで、実際に通った座標を残す。
        m_strikeoutFlightEffectEnded = m_strikeoutFlightEffectEnded || position.z >= STRIKE_ZONE_Z_METERS;
        if (!m_strikeoutFlightEffectEnded && position.z >= effectStartZ && (m_pitchEffectTrail.empty() ||
            LengthSquared(position - m_pitchEffectTrail.back()) >= trailSampleSpacing * trailSampleSpacing))
        {
            m_pitchEffectTrail.push_back(position);
        }
        m_pitchTimer += step;
    }
    if (m_strikeoutFlightEffectEnded) m_pitchEffectTrail.clear();
    const bool cleared = HasClearedStrikeoutBoard();
    // 最後のパネルは点滅を見せてから、投球記録を確定して終了へ進む。
    const bool pitchFinished = cleared ? m_strikeoutFlashTime <= 0.0f : m_pitchTimer >= 2.6f;
    if (!pitchFinished) return;
    m_isPitching = false;
    m_isWaitingAfterPitch = true;
    CenterStrikeoutAim();
    if (m_isPractice)
    {
        if (cleared) m_strikeoutHit.fill(false);
        ResetPitch();
        return;
    }
    constexpr const char* labels[] = {"1番","2番","3番","4番","5番","6番","7番","8番","9番"};
    std::string result;
    for (int i = 0; i < StrikeoutBoard::PanelCount; ++i)
    {
        if (!(m_strikeoutPanelMask & (1u << i))) continue;
        if (!result.empty()) result += "・";
        result += labels[i];
    }
    if (result.empty()) result = "得点なし";
    m_completedPitchHistory.push_back({GetCurrentPitchSetting().name,result,m_strikeoutPitchPoints});
    if (cleared || m_matchPitchNumber >= STRIKEOUT_PITCH_LIMIT)
    {
        m_isAtBatEndActive = true;
        m_atBatEndTimer = 0;
    }
}

void PitchDebugScene::UpdateRockPhysics(float deltaTime)
{
    if (!m_isPitching)
    {
        return;
    }

    CapturePitchRenderPose(deltaTime);
    // 投球の残り時間。予測軌道で計算したキャッチャー到達時間を使う
    const float pitchDuration = (std::max)(m_pitchDurationSeconds, 0.001f);
    const float remainingTime = pitchDuration - m_pitchTimer;
    if (remainingTime <= 0.0f)
    {
        m_isPitching = false;
        if (m_soundEnabled && !m_isPredictionOnly) PlayAudio::Catch(GetCurrentPitchSetting().name);
        BeginPitchArrivalWait();
        return;
    }

    // このフレームで実際に物理計算へ使う秒数
    // リリース観察とMキーのスローは、軌道計算式や球速を変えず進行時間だけを小さくする。
    const float playbackDeltaTime = (std::max)(deltaTime, 0.0f) * GetPitchPlaybackScale();
    const float physicsStep = (playbackDeltaTime < remainingTime) ? playbackDeltaTime : remainingTime;
    // スロー倍率を除いた実経過時間。リリースした最初のフレームも数える。
    const float realStep = physicsStep / (std::max)(GetPitchPlaybackScale(), 0.000001f);
    // 球種選択を表示している時間から打ち分けを計る。
    const float wheelStep = (std::max)(0.0f, realStep - m_pitchSpinCloseUpRemainingSeconds);
    m_wheelElapsed += wheelStep;
    float actualAdvancedTime = physicsStep;
    const PhysicsState previousState = m_rockState;
    m_rockState = BallPhysics::IntegrateRK4(m_rockState, m_rockParameters, physicsStep);
    m_pitchTimer += physicsStep;
    m_currentSpeedKmh = ConvertVelocityToKmh(m_rockState.velocity);

    // 投球中のボール線分と、現在のミートカーソル/スイング時間を照合する
    // 見送り確定ではスイングを予約せず、通常のボール／見逃しストライク判定へ進む。
    if (m_nineGridChoice == NineGridChoice::Swing)
    {
        const bool wasReady = m_battingSystem.GetResult() == BattingResult::Ready;
        m_battingSystem.UpdateAutomaticSwing(m_autoSwingContactTimeSeconds - m_pitchTimer);
        if (wasReady && m_battingSystem.GetResult() == BattingResult::Swinging && m_soundEnabled)
            PlayAudio::Cue(false);
    }
    // 点同士ではなく線分で判定するため、150km/hを超える球でもフレーム間のすり抜けを防げ
    // タイミング打撃へは実際のストライクゾーン面における予測位置も渡し、手前の高さでボール球を誤判定しない
    const Vector3 strikeZoneCrossingPosition =
        GetTrajectoryPositionAtZ(STRIKE_ZONE_Z_METERS);
    const bool pitchMatches = m_battingControlMode != BattingControlMode::NineGrid ||
        (m_nineGridChoice == NineGridChoice::Swing &&
        std::strcmp(GetCurrentPitchSettings()[m_selectedBattingPitch].name, GetCurrentPitchSetting().name)==0);
    const BattingContactResult battingContact = !pitchMatches ? BattingContactResult{} : m_battingSystem.TryHitBall(
        previousState.position,
        m_rockState.position,
        BASEBALL_REAL_RADIUS_METERS,
        IsRightHandedBatter(),
        // 投球時の回転軸と回転数を渡し、バットとの歯車効果で打球回転へ変換する
        m_rockParameters.angularVelocity,
        strikeZoneCrossingPosition);
    if (battingContact.madeContact)
    {
        // ゾーン到達がフレーム途中でも、その瞬間までの時間で判定する。
        m_wheelElapsed -= (std::min)(wheelStep, realStep * (1.0f - battingContact.segmentRatio));
        actualAdvancedTime = physicsStep * battingContact.segmentRatio;
        m_pitchTimer -= physicsStep - actualAdvancedTime;
        BeginBattedBallFlight(battingContact);
    }
    else
    {
        // 接触しないまま打撃面を通過した球は、空振り/見逃しストライク/ボールへ分類する
        m_battingSystem.RegisterPlateCrossing(
            previousState.position,
            m_rockState.position,
            BASEBALL_REAL_RADIUS_METERS,
            strikeZoneCrossingPosition);
    }

    // ストライクゾーンは途中通過点なので、そこで止めずに捕手まで飛ばす
    if (!battingContact.madeContact &&
        HasCrossedCatcherPlane(previousState.position, m_rockState.position))
    {
        const float crossingRatio = GetCatcherCrossingRatio(previousState.position, m_rockState.position);
        actualAdvancedTime = physicsStep * crossingRatio;
        m_rockState.position = InterpolateToCatcherPlane(previousState.position, m_rockState.position, crossingRatio);
        m_rockState.velocity = previousState.velocity + (m_rockState.velocity - previousState.velocity) * crossingRatio;
        m_currentSpeedKmh = ConvertVelocityToKmh(m_rockState.velocity);
        m_predictedFinalSpeedKmh = m_currentSpeedKmh;
        m_pitchTimer = pitchDuration;
        m_isPitching = false;
        if (m_soundEnabled && !m_isPredictionOnly) PlayAudio::Catch(GetCurrentPitchSetting().name);
        BeginPitchArrivalWait();
    }

    AdvancePitchSpin(actualAdvancedTime);

    // 実際に進んだ物理時間と補正後の位置を保存し、捕球・接触位置まで本番どおりリプレイする
    RecordReplaySample(actualAdvancedTime, m_isBattedBallFlying);
    if (m_isPitching)
    {
        m_pitchEffectTrail.push_back(m_rockState.position);
        if (m_pitchEffectTrail.size() > 24) m_pitchEffectTrail.erase(m_pitchEffectTrail.begin());
    }
}

void PitchDebugScene::BeginBattedBallFlight(const BattingContactResult& contact)
{
    m_contactFeedbackAge = 0.0f;
    m_contactFeedbackPosition = contact.contactPosition;
    // バットへ当たった瞬間からは攻略結果として、投手の狙い位置と投げた球種を確認できるようにする
    // 自動投球以外では公開条件を常に満たすため、このフラグを立てても従来表示への影響はありません。
    m_isAutoPitchResultRevealed = true;

    // 新しい打球では、本塁の尖った角を飛距離とフェンス判定の原点にする
    // 描画したフェンスも同じSTRIKE_ZONE_Z_METERS基準なので、打点が本塁手前でも約35cmずれない
    ClearBattedBallOutcome();
    m_hasBattedBallFollowCamera = true;
    m_nextNetRestitution = BattingCenter::NET_RESTITUTION_INITIAL;
    m_battedBallOrigin = { 0.0f, 0.0f, STRIKE_ZONE_Z_METERS };
    m_battedBallSprayAngleDegrees = contact.sprayAngleDegrees;
    // 接触角度はHUD用の仮結果だけに使い、最終的なFAIR/FOULは白線を含む最初の着地点で決める
    // これにより回転で白線の内側へ戻った打球を、接触角度だけでファウルへ固定しません。

    // 投球速度を接触計算で作った打球初速へ差し替える
    m_rockState.position = contact.contactPosition;
    m_rockState.velocity = contact.outgoingVelocity;
    m_currentSpeedKmh = contact.exitSpeedKmh;
    m_isPitching = false;
    m_isBattedBallFlying = true;
    m_isWaitingAfterPitch = false;
    m_battedBallFlightTimer = 0.0f;
    m_isBattedBallTrailVisible = true;
    m_battedBallTrail.clear();
    m_battedBallTrail.push_back(contact.contactPosition);

    // 打球にも重力、速度依存の空気抵抗、接触位置から生まれた回転によるマグヌス力を適用する
    // SSWやナックル効果は投球固有なので、既定値0のまま使わない
    m_battedBallParameters = MagnusPhysicsParameters{};
    m_battedBallParameters.mass = 0.145f;
    m_battedBallParameters.radius = BASEBALL_REAL_RADIUS_METERS;
    m_battedBallParameters.gravity = { 0.0f, -9.8f, 0.0f };
    m_battedBallParameters.airDensity = 1.225f;
    m_battedBallParameters.dragCoefficient = 0.0f;
    // 投球用の速度別近似ではなく、Statcast打球軌道から求めた回転依存Cd・Cl式へ切り替える
    m_battedBallParameters.useMeasuredBattedBallAerodynamics = true;
    m_battedBallParameters.maxLiftCoefficient = 0.35f;

    // 固定1800rpmではなく、円柱状バットの上下・左右の当たり所とタイミングから作った回転を使う
    // バックスピン、トップスピン、サイドスピン、ジャイロ成分を1本の角速度ベクトルとして物理へ渡す
    m_battedBallParameters.spinEfficiency = contact.spinEfficiency;
    m_battedBallParameters.angularVelocity = contact.outgoingAngularVelocity;

    // 同じRK4で着地点と最高点を先読みし、実測記録を越える極端な入力だけ発射前に滑らかに補正する
    // 飛行途中で座標を切る方式ではないため、最高点から落下へ移る放物線の連続性を保てる
    m_rockState.velocity = FitBattedBallVelocityToRecordedEnvelope(
        m_rockState.position,
        m_battedBallOrigin,
        m_rockState.velocity,
        m_battedBallParameters);
    if (m_battingControlMode == BattingControlMode::NineGrid)
    {
        const auto& homeRun = BattingCenter::Targets()[0];
        const Vector3 arrival = contact.contactPosition;
        const int arrivalColumn=std::clamp(static_cast<int>((STRIKE_ZONE_WIDTH_METERS*.5f-arrival.x)/(STRIKE_ZONE_WIDTH_METERS/3.0f)),0,2);
        const int arrivalRow=std::clamp(static_cast<int>((STRIKE_ZONE_TOP_HEIGHT_METERS-arrival.y)/(STRIKE_ZONE_HEIGHT_METERS/3.0f)),0,2);
        const float dx=static_cast<float>(m_nineGridColumn-arrivalColumn);
        const float dy=static_cast<float>(m_nineGridRow-arrivalRow);
        float error=std::clamp(std::sqrt((dx*dx+dy*dy)/8.0f),0.0f,1.0f);
        if (m_isRealSpeedMode)
        {
            // 枠番号ではなく、白点の到達位置と実際のクリック座標を比較する。
            const Vector3 aim = m_battingSystem.GetAimPosition();
            const auto layout = PitchWheel::Get(1280.0f, 720.0f);
            const float pixelX = (aim.x - arrival.x) / (STRIKE_ZONE_WIDTH_METERS * .5f) * layout.halfW();
            const float pixelY = (aim.y - arrival.y) / (STRIKE_ZONE_HEIGHT_METERS * .5f) * layout.halfH();
            const float distance = std::sqrt(pixelX * pixelX + pixelY * pixelY);
            error = std::clamp((distance - REAL_SPEED_PERFECT_RADIUS_PIXELS) / layout.halfH(), 0.0f, 1.0f);
        }
        const auto& hit=BattingCenter::Targets()[3];
        const float minimumHeight=(std::max)(BASEBALL_REAL_RADIUS_METERS,hit.y-hit.height*.5f);
        // リアルスピード版は初心者ON/OFFともクリック時刻で打ち分ける。
        // 通常版の初心者モードは従来どおり正面へ合わせる。
        const float timing = m_isRealSpeedMode
            ? PitchWheel::RealSpeedTiming::Evaluate(m_wheelClickTime, m_wheelElapsed)
            : (m_isBeginnerMode ? 0.0f : PitchWheel::Timing(m_wheelClickTime, m_wheelElapsed));
        const float sideOffset = m_isRealSpeedMode
            ? PitchWheel::RealSpeedTiming::MAX_SIDE_OFFSET_METERS : PitchWheel::MAX_SIDE_OFFSET_METERS;
        // 捕手から見た右は-X。右打者は早いと左、左打者は早いと右へ引っ張る。
        const float batterSign = IsRightHandedBatter() ? 1.0f : -1.0f;
        const Vector3 target{homeRun.x-timing*batterSign*sideOffset,
            homeRun.y*(1.0f-error)+minimumHeight*error,
            STRIKE_ZONE_Z_METERS-BattingCenter::FRONT+BASEBALL_REAL_RADIUS_METERS};
        m_battedBallParameters.angularVelocity={};
        m_battedBallParameters.spinEfficiency=0.0f;
        const Vector3 start=m_rockState.position;
        constexpr float flight=1.25f;
        Vector3 velocity=(target-start)/flight;
        velocity.y+=9.8f*flight*.5f;
        // 本編と同じ空力で奥面の通過点を反復補正する。
        for(int iteration=0;iteration<24;++iteration){
            PhysicsState state{start,velocity};
            for(int step=0;step<1440 && state.position.z>target.z;++step){
                const PhysicsState previous=state;
                state=BallPhysics::IntegrateRK4(state,m_battedBallParameters,1.0f/480.0f);
                if(state.position.z<=target.z){
                    const float ratio=(target.z-previous.position.z)/(state.position.z-previous.position.z);
                    state.position=previous.position+(state.position-previous.position)*ratio;
                    break;
                }
            }
            const Vector3 delta=target-state.position;
            if(delta.x*delta.x+delta.y*delta.y<0.0001f) break;
            velocity.x+=delta.x/flight*.8f;
            velocity.y+=delta.y/flight*.8f;
        }
        m_rockState.velocity=velocity;
        m_battedBallSprayAngleDegrees=std::atan2(velocity.x,-velocity.z)*180.0f/3.14159265f;
    }
    m_currentSpeedKmh = ConvertVelocityToKmh(m_rockState.velocity);
    const float fittedHorizontalSpeed = std::sqrt(
        m_rockState.velocity.x * m_rockState.velocity.x +
        m_rockState.velocity.z * m_rockState.velocity.z);
    constexpr float RADIANS_TO_DEGREES = 180.0f / 3.1415926535f;
    const float fittedLaunchAngleDegrees =
        std::atan2(m_rockState.velocity.y, fittedHorizontalSpeed) * RADIANS_TO_DEGREES;
    m_battingSystem.OverrideLastContactBallistics(
        m_currentSpeedKmh,
        fittedLaunchAngleDegrees);
    // 初速補正後の軌道で判定する。得点は実際のフェンス通過まで加算しない。
    // 打球音だけを軌道予測で選ぶ。ホームラン演出と得点は実際のフェンス通過後。
    if (m_soundEnabled && !m_isPredictionOnly) PlayAudio::Contact(PredictConfidentHomeRun());
}

bool PitchDebugScene::PredictConfidentHomeRun() const
{
    // 描画・入力・音を持たない一時シーンに、接触直後の打球状態だけを渡す。
    // 本番のUpdateBattedBallを使い、マシン・守備壁・地面・フェンスの判定順も一致させる。
    PitchDebugScene probe(m_assets, CreateManualPitchModeStrategy(), m_battingControlMode);
    probe.m_pitchingMachineVisible = m_pitchingMachineVisible;
    probe.m_isPredictionOnly = true;
    probe.m_soundEnabled = false;
    probe.m_playerIndex = m_playerIndex;
    probe.m_pitchType = m_pitchType;
    probe.m_pitcherThrowHand = m_pitcherThrowHand;
    probe.m_rockState = m_rockState;
    probe.m_battedBallParameters = m_battedBallParameters;
    probe.m_battedBallOrigin = m_battedBallOrigin;
    probe.m_isBattedBallFlying = true;
    // 打球音の選択用。本番と同じ判定を使い、追加の高さ・角度マージンは設けない。
    for (int step = 0; step < 1440; ++step)
    {
        probe.UpdateBattedBall(1.0f / 120.0f);
        if (probe.m_realBaseballBoardResult == RealBaseballBoardResult::HomeRun) return true;
        if (probe.m_hasBattedBallTouchedGround || !probe.m_isBattedBallFlying ||
            probe.m_realBaseballBoardResult != RealBaseballBoardResult::None) return false;
    }
    return false;
}

void PitchDebugScene::StartHomeRunCelebration(bool atContact)
{
    if (m_isPredictionOnly || m_homeRunCelebrationStarted) return;
    m_homeRunCelebrationStarted = true;
    m_homeRunCalledAtContact = atContact;
    m_homeRunCelebrationAge = 0.0f;
    m_homeRunReplayEventTime = m_replayRecordingTimeSeconds;
    if (m_soundEnabled)
    {
        if (atContact) PlayAudio::HomeRun();
        else PlayAudio::Result(PlayAudio::Verdict::HomeRun);
    }
}

void PitchDebugScene::UpdateBattedBall(float deltaTime)
{
    if (!m_isBattedBallFlying || m_battingSystem.IsHitStopActive())
    {
        return;
    }

    // 打球はHUDへ表示したkm/hと画面上の移動速度を一致させるため、常に実時間で進める
    // Mキーの5%スローは投球とスイング確認だけへ適用し、接触した瞬間から通常速度へ戻す
    float remainingTime = (std::max)(deltaTime, 0.0f);
    float replayAdvancedTime = 0.0f;
    // ファウルは最初の接地でボールデッドになるため、停止まで待たずこの更新の末尾で即リプレイへ入る
    bool shouldBeginImmediateFoulReplay = false;

    // RK4と衝突判定の1回分を最大1/120秒に抑え、速いライナーでも地面やフェンスをすり抜けにくくする
    constexpr float MAX_PHYSICS_STEP_SECONDS = 1.0f / 120.0f;
    // バウンド後の転がりまで追跡するため、従来の飛行だけの上限より長く取る
    constexpr float MAX_BATTED_BALL_FLIGHT_SECONDS = 20.0f;
    constexpr float MAX_BATTED_BALL_DISTANCE_METERS = 250.0f;
    constexpr float TRAIL_POINT_INTERVAL_METERS = 0.18f;

    // 地面へ落ちた速度の28%だけを上向きへ返し、高い連続バウンドを抑えて早めに転がりへ移す
    constexpr float GROUND_RESTITUTION = 0.28f;
    // 芝や土との接触で水平方向も失速するため、バウンド1回ごとに速度を82%へ落とす
    constexpr float GROUND_TANGENTIAL_DAMPING = 0.82f;
    constexpr float MINIMUM_BOUNCE_SPEED_METERS_PER_SECOND = 1.35f;
    // 転がり中は1秒あたり4.2m/sずつ減速し、完全停止に近い速度で更新を終える
    constexpr float ROLLING_DECELERATION_METERS_PER_SECOND_SQUARED = 4.2f;
    constexpr float ROLLING_STOP_SPEED_METERS_PER_SECOND = 0.35f;

    while (remainingTime > 0.000001f && m_isBattedBallFlying)
    {
        const float physicsStep = (std::min)(remainingTime, MAX_PHYSICS_STEP_SECONDS);
        const PhysicsState previousState = m_rockState;

        if (m_isBattedBallRolling)
        {
            // 転がり中にRK4の重力を使うと毎フレーム地面へ潜るため、水平速度だけで位置を進める
            m_rockState.position += m_rockState.velocity * physicsStep;
            m_rockState.position.y = BASEBALL_REAL_RADIUS_METERS;
        }
        else
        {
            // 空中とバウンド中は、従来どおり空気抵抗・重力・回転を含むRK4で進める
            m_rockState = BallPhysics::IntegrateRK4(
                m_rockState,
                m_battedBallParameters,
                physicsStep);
        }
        m_battedBallFlightTimer += physicsStep;
        replayAdvancedTime += physicsStep;
        remainingTime -= physicsStep;

        // 投手位置のピッチングマシンは守備壁より本塁側にあるため、最初に接触判定する
        // 最初の接地後にファウルが固定された打球だけは、マシンへ触れてもアウトへ上書きしない
        if (ResolvePitchingMachineCollision(
            previousState.position,
            m_rockState.position,
            m_rockState.velocity))
        {
            break;
        }

        // 地面より先にフェンスを解決する。同じステップで両方へ触れた時も、壁に当たった速度で地面へ進める
        ResolveBattedBallFenceCollision(
            previousState.position,
            m_rockState.position,
            m_rockState.velocity,
            replayAdvancedTime);

        if (!m_isBattedBallFlying) break;

        if (!m_isBattedBallRolling &&
            m_rockState.position.y <= BASEBALL_REAL_RADIUS_METERS &&
            m_rockState.velocity.y <= 0.0f)
        {
            const float deltaY = m_rockState.position.y - previousState.position.y;
            const float groundRatio = (previousState.position.y > BASEBALL_REAL_RADIUS_METERS &&
                std::fabs(deltaY) > 0.00001f)
                ? std::clamp(
                    (BASEBALL_REAL_RADIUS_METERS - previousState.position.y) / deltaY,
                    0.0f,
                    1.0f)
                : 1.0f;
            m_rockState.position = previousState.position +
                (m_rockState.position - previousState.position) * groundRatio;
            m_rockState.position.y = BASEBALL_REAL_RADIUS_METERS;

            // 判定表示は最初に地面へ触れた瞬間だけ確定し、以後のバウンドでは着地点を書き換えない
            if (!m_hasBattedBallTouchedGround)
            {
                m_hasBattedBallTouchedGround = true;
                FinalizeBattedBallOutcome();

                if (m_battedBallOutcome == BattedBallOutcome::Foul)
                {
                    // 接地点を最終サンプルとして残してからリプレイするため、ここでは状態だけ止めて末尾まで進める
                    m_rockState.velocity = {};
                    m_battedBallParameters.angularVelocity = {};
                    m_isBattedBallFlying = false;
                    m_isBattedBallRolling = false;
                    if (m_battedBallTrail.empty() ||
                        LengthSquared(m_rockState.position - m_battedBallTrail.back()) >=
                            TRAIL_POINT_INTERVAL_METERS * TRAIL_POINT_INTERVAL_METERS)
                    {
                        m_battedBallTrail.push_back(m_rockState.position);
                    }
                    shouldBeginImmediateFoulReplay = true;
                    break;
                }
            }

            const float impactSpeed = -m_rockState.velocity.y;
            if (impactSpeed >= MINIMUM_BOUNCE_SPEED_METERS_PER_SECOND)
            {
                // 地面の法線方向は反発、接線方向は摩擦で減衰させ、跳ね返る打球を作る
                m_rockState.velocity.y = impactSpeed * GROUND_RESTITUTION;
                m_rockState.velocity.x *= GROUND_TANGENTIAL_DAMPING;
                m_rockState.velocity.z *= GROUND_TANGENTIAL_DAMPING;
                m_battedBallParameters.angularVelocity *= 0.90f;
            }
            else
            {
                m_isBattedBallRolling = true;
                m_rockState.velocity.y = 0.0f;
                m_rockState.velocity.x *= GROUND_TANGENTIAL_DAMPING;
                m_rockState.velocity.z *= GROUND_TANGENTIAL_DAMPING;
            }
        }

        if (m_isBattedBallRolling)
        {
            const float horizontalSpeed = std::sqrt(
                m_rockState.velocity.x * m_rockState.velocity.x +
                m_rockState.velocity.z * m_rockState.velocity.z);
            const float reducedSpeed = (std::max)(
                horizontalSpeed -
                    ROLLING_DECELERATION_METERS_PER_SECOND_SQUARED * physicsStep,
                0.0f);

            if (reducedSpeed <= ROLLING_STOP_SPEED_METERS_PER_SECOND ||
                horizontalSpeed <= 0.0001f)
            {
                // 走者と得点を更新してから、次の投球へ戻る待機を始める
                m_rockState.velocity = {};
                m_battedBallParameters.angularVelocity = {};
                m_isBattedBallFlying = false;
                FinalizeRealBaseballBoardResultAtStop();
                BeginPitchArrivalWait();
            }
            else
            {
                const float speedRatio = reducedSpeed / horizontalSpeed;
                m_rockState.velocity.x *= speedRatio;
                m_rockState.velocity.z *= speedRatio;

                // 滑らず転がる球の角速度は「上方向×進行速度÷半径」なので、縫い目も移動に合わせて回す
                const Vector3 horizontalVelocity = {
                    m_rockState.velocity.x,
                    0.0f,
                    m_rockState.velocity.z,
                };
                m_battedBallParameters.angularVelocity =
                    Cross({ 0.0f, 1.0f, 0.0f }, horizontalVelocity) /
                    BASEBALL_REAL_RADIUS_METERS;
            }
        }

        if (m_battedBallTrail.empty() ||
            LengthSquared(m_rockState.position - m_battedBallTrail.back()) >=
                TRAIL_POINT_INTERVAL_METERS * TRAIL_POINT_INTERVAL_METERS)
        {
            m_battedBallTrail.push_back(m_rockState.position);
        }

        const bool exceededTime =
            m_battedBallFlightTimer >= MAX_BATTED_BALL_FLIGHT_SECONDS;
        const bool exceededDistance =
            std::fabs(m_rockState.position.x) >= MAX_BATTED_BALL_DISTANCE_METERS ||
            std::fabs(m_rockState.position.z - STRIKE_ZONE_Z_METERS) >= MAX_BATTED_BALL_DISTANCE_METERS;
        if (m_isBattedBallFlying && (exceededTime || exceededDistance))
        {
            // 安全弁で終了する場合も現在位置を停止地点として扱い、得点計算を失わないようにする
            m_rockState.velocity = {};
            m_isBattedBallFlying = false;
            if (m_battedBallOutcome == BattedBallOutcome::None)
            {
                FinalizeBattedBallOutcome();
            }
            FinalizeRealBaseballBoardResultAtStop();
            BeginPitchArrivalWait();
        }
    }

    m_currentSpeedKmh = ConvertVelocityToKmh(m_rockState.velocity);

    // 打球中も縫い目が止まって見えないよう、接触で決まった総回転数を表示モデルへ積算する
    // 固定1800rpmを使わないため、こすった打球と芯の打球で見た目の回転速度も変わる
    const float spinRadiansPerSecond = std::sqrt(
        LengthSquared(m_battedBallParameters.angularVelocity));
    // 物理移動と同じ実時間で回し、速い打球だけ移動が遅いという見た目の不一致を防ぐ
    const float advancedTime = (std::max)(deltaTime, 0.0f);
    m_rockSpinVisualAngleRadians += spinRadiansPerSecond * advancedTime;

    // バウンド・転がり・フェンス反射を解決した後の状態を保存し、リプレイでも同じ打球挙動を使う
    if (!m_isBattedBallFlying && !m_isPredictionOnly &&
        m_rockState.position.y <= BASEBALL_REAL_RADIUS_METERS + .001f)
    {
        m_centerActivity.StoreGroundBall({m_rockState.position.x, BASEBALL_REAL_RADIUS_METERS,
            m_rockState.position.z - STRIKE_ZONE_Z_METERS}, true);
    }
    RecordReplaySample(replayAdvancedTime, true);

    if (shouldBeginImmediateFoulReplay)
    {
        // ファウルのカウント処理と球種公開を済ませ、結果表示用の待ち時間を挟まずその場で再生を始める
        BeginPitchArrivalWait();
        if (!m_isLadder && !m_isPractice && (!m_pitchMode->UsesRandomPitchSelection() || m_matchPitchNumber < MATCH_PITCH_LIMIT))
            BeginReplay();
    }
}

float PitchDebugScene::GetBattedBallHorizontalDistance(const Vector3& position) const
{
    const float deltaX = position.x - m_battedBallOrigin.x;
    const float deltaZ = position.z - m_battedBallOrigin.z;
    return std::sqrt(deltaX * deltaX + deltaZ * deltaZ);
}

bool PitchDebugScene::ResolvePitchingMachineCollision(
    const Vector3& previousPosition,
    Vector3& currentPosition,
    Vector3& currentVelocity)
{
    if (!m_pitchingMachineVisible) return false;
    const Vector3 releasePoint = GetReleasePoint3D();
    const float ballRadius = BASEBALL_REAL_RADIUS_METERS;
    const float machineHalfSide = PITCHING_MACHINE_SIDE_METERS * 0.5f;
    const float machineBottomY = BaseballFieldDimensions::PITCHER_MOUND_HEIGHT_METERS;
    const Vector3 machineCenter = {
        0.0f,
        machineBottomY + machineHalfSide,
        releasePoint.z - machineHalfSide,
    };

    // 球中心の移動線分を使えるよう、四角い本体の各面をボール半径ぶん外側へ広げる
    // 地面物理はマウンドの盛り上がりを持たないため、下端だけ地面まで延ばしてゴロのすり抜けも防ぐ
    const Vector3 collisionMinimum = {
        machineCenter.x - machineHalfSide - ballRadius,
        -ballRadius,
        machineCenter.z - machineHalfSide - ballRadius,
    };
    const Vector3 collisionMaximum = {
        machineCenter.x + machineHalfSide + ballRadius,
        machineBottomY + PITCHING_MACHINE_SIDE_METERS + ballRadius,
        releasePoint.z + PITCHING_MACHINE_FRONT_PANEL_DEPTH_METERS + ballRadius,
    };

    const Vector3 movement = currentPosition - previousPosition;
    float entryRatio = 0.0f;
    float exitRatio = 1.0f;
    const auto clipAxis = [&](float start, float delta, float minimum, float maximum)
    {
        if (std::fabs(delta) <= 0.000001f)
        {
            return start >= minimum && start <= maximum;
        }

        float first = (minimum - start) / delta;
        float second = (maximum - start) / delta;
        if (first > second)
        {
            std::swap(first, second);
        }
        entryRatio = (std::max)(entryRatio, first);
        exitRatio = (std::min)(exitRatio, second);
        return entryRatio <= exitRatio;
    };

    // 3軸すべてで重なる時間帯がある時だけ、線分が立方体へ進入したと判断する
    if (!clipAxis(previousPosition.x, movement.x, collisionMinimum.x, collisionMaximum.x) ||
        !clipAxis(previousPosition.y, movement.y, collisionMinimum.y, collisionMaximum.y) ||
        !clipAxis(previousPosition.z, movement.z, collisionMinimum.z, collisionMaximum.z) ||
        entryRatio < 0.0f || entryRatio > 1.0f)
    {
        return false;
    }

    // 接触点でボールと回転を止め、軌道とリプレイにも同じ衝突位置を残す
    currentPosition = previousPosition + movement * entryRatio;
    currentVelocity = {};
    m_battedBallParameters.angularVelocity = {};
    m_isBattedBallFlying = false;
    m_isBattedBallRolling = false;
    m_battedBallTrail.push_back(currentPosition);

    if (m_isBattedBallFoulLocked)
    {
        // 一度白線の外へ接地したファウルは、後からマシンへ触れてもアウトで覆さない
        FinalizeBattedBallOutcome();
    }
    else
    {
        // マシンは左右の白線内にあるため、地面より先に触れた時点でフェア打球として確定する
        ResolveBattedBallFairFoul(false);
        ApplyRealBaseballBoardResult(RealBaseballBoardResult::Out);
    }

    BeginPitchArrivalWait();
    return true;
}

bool PitchDebugScene::ResolveRealBaseballBoardDefenderCollision(
    const Vector3& previousPosition,
    Vector3& currentPosition,
    Vector3& currentVelocity)
{
    float earliestContactRatio = 2.0f;

    for (const RealBaseballBoardDefenderWall& wall :
        RealBaseballBoardRules::GetDefenderWalls())
    {
        const auto toWallLocal = [&](const Vector3& worldPosition)
        {
            const float fieldX = worldPosition.x;
            const float fieldForward = STRIKE_ZONE_Z_METERS - worldPosition.z;
            const float deltaX = fieldX - wall.centerX;
            const float deltaForward = fieldForward - wall.centerForward;
            const float cosine = std::cos(wall.rotationRadians);
            const float sine = std::sin(wall.rotationRadians);
            return Vec2{
                deltaX * cosine + deltaForward * sine,
                -deltaX * sine + deltaForward * cosine,
            };
        };

        const Vec2 localStart = toWallLocal(previousPosition);
        const Vec2 localEnd = toWallLocal(currentPosition);
        const Vec2 localDelta = {
            localEnd.x - localStart.x,
            localEnd.y - localStart.y,
        };

        // 球の半径ぶん壁の矩形を広げ、球中心の線分と広げた矩形の交差として判定する
        const float halfWidth = wall.width * 0.5f + BASEBALL_REAL_RADIUS_METERS;
        const float halfDepth = wall.depth * 0.5f + BASEBALL_REAL_RADIUS_METERS;
        float entryRatio = 0.0f;
        float exitRatio = 1.0f;
        const auto clipAxis = [&](float start, float delta, float minimum, float maximum)
        {
            if (std::fabs(delta) <= 0.000001f)
            {
                return start >= minimum && start <= maximum;
            }

            float first = (minimum - start) / delta;
            float second = (maximum - start) / delta;
            if (first > second)
            {
                std::swap(first, second);
            }
            entryRatio = (std::max)(entryRatio, first);
            exitRatio = (std::min)(exitRatio, second);
            return entryRatio <= exitRatio;
        };

        if (!clipAxis(localStart.x, localDelta.x, -halfWidth, halfWidth) ||
            !clipAxis(localStart.y, localDelta.y, -halfDepth, halfDepth) ||
            entryRatio < 0.0f || entryRatio > 1.0f)
        {
            continue;
        }

        // 水平線分が壁へ入る時刻の高さを調べ、壁上端を越えたフライはアウトにしない
        const float contactY = previousPosition.y +
            (currentPosition.y - previousPosition.y) * entryRatio;
        if (contactY < -BASEBALL_REAL_RADIUS_METERS ||
            contactY > wall.height + BASEBALL_REAL_RADIUS_METERS)
        {
            continue;
        }

        earliestContactRatio = (std::min)(earliestContactRatio, entryRatio);
    }

    if (earliestContactRatio > 1.0f)
    {
        return false;
    }

    // 接触点を軌道末尾にも追加するため、リプレイで壁の手前にボールが浮いて止まらない
    currentPosition = previousPosition +
        (currentPosition - previousPosition) * earliestContactRatio;
    currentVelocity = {};
    m_battedBallParameters.angularVelocity = {};
    m_isBattedBallFlying = false;
    m_isBattedBallRolling = false;
    m_battedBallTrail.push_back(currentPosition);
    if (m_isBattedBallFoulLocked)
    {
        // 一度白線の外へ接地したファウルは、守備壁へ当たってもアウトへ変更しない
        FinalizeBattedBallOutcome();
    }
    else
    {
        // 7枚の守備壁は全て白線内にあるため、地面より先に触れた時点でフェアとして確定する
        ResolveBattedBallFairFoul(false);
        ApplyRealBaseballBoardResult(RealBaseballBoardResult::Out);
    }
    BeginPitchArrivalWait();
    return true;
}

void PitchDebugScene::ResolveBattedBallFenceCollision(
    const Vector3& previousPosition,
    Vector3& currentPosition,
    Vector3& currentVelocity,
    float replayAdvancedTime)
{
    Vector3 normal{};
    if (!BattingCenter::ClipToNet(previousPosition, currentPosition,
        STRIKE_ZONE_Z_METERS, BASEBALL_REAL_RADIUS_METERS, &normal)) return;

    const auto result = BattingCenter::TargetAt(currentPosition, STRIKE_ZONE_Z_METERS,
        BASEBALL_REAL_RADIUS_METERS);
    // 奥ネットの下部は機械室の壁に近接。看板・壁は硬く、ネットは勢いを吸収する。
    const bool hitScoreBoard = result != RealBaseballBoardResult::Out;
    const bool hardSurface = hitScoreBoard ||
        (normal.z > 0.0f && currentPosition.y <= 4.0f);
    const float restitution = hitScoreBoard ? BattingCenter::SCORE_BOARD_RESTITUTION
        : (hardSurface ? 0.52f : m_nextNetRestitution);
    const float tangentRetention = hardSurface ? 0.85f : 0.55f;
    const float incoming = Dot(currentVelocity, normal);
    if (incoming < 0.0f)
    {
        if (!m_isPredictionOnly && incoming<-.15f)
        {
            const Vector3 local=currentPosition-Vector3{0,0,STRIKE_ZONE_Z_METERS};
            m_centerActivity.HitNet(local,normal,currentVelocity);
            m_replayNetHits.push_back({m_replayRecordingTimeSeconds+replayAdvancedTime,local,normal,currentVelocity});
        }
        if (normal.z > 0.0f) m_canSkipAfterFarWall = true;
        currentVelocity = (currentVelocity - normal * incoming) * tangentRetention
            - normal * (incoming * restitution);
        if (!hardSurface)
            m_nextNetRestitution = (std::max)(BattingCenter::NET_RESTITUTION_MIN,
                restitution * BattingCenter::NET_RESTITUTION_MULTIPLIER);
    }
    m_battedBallParameters.angularVelocity *= tangentRetention;
    currentPosition += normal * 0.0005f;
    FinalizeBattedBallOutcome();
    if (!m_isBattedBallFoulLocked)
        ApplyRealBaseballBoardResult(result, replayAdvancedTime);
    if (m_battedBallTrail.empty() || LengthSquared(currentPosition - m_battedBallTrail.back()) > 0.0001f)
        m_battedBallTrail.push_back(currentPosition);
}
void PitchDebugScene::ResolveBattedBallFairFoul(bool isFoul)
{
    if (m_isBattedBallFairFoulResolved)
    {
        // 最初に確定した着地点またはフェア壁の判定を、後のバウンドや衝突で変更しません。
        return;
    }

    m_isBattedBallFairFoulResolved = true;
    m_isBattedBallFoulLocked = isFoul;
    if (isFoul && m_soundEnabled && !m_isPredictionOnly) PlayAudio::Result(PlayAudio::Verdict::Foul);
    m_battingSystem.FinalizeLastContactFairFoul(isFoul);
}

void PitchDebugScene::FinalizeBattedBallOutcome()
{
    // リプレイ中も実プレイと同じ着地瞬間から判定を出せるよう、現在の記録時刻を保存する
    m_replayOutcomeTimeSeconds = m_replayRecordingTimeSeconds;
    // 表示値にもStatcast最長505ftの上限を適用し、丸め誤差でも実記録を更新しないようにする
    m_battedBallLandingDistanceMeters = (std::min)(
        GetBattedBallHorizontalDistance(m_rockState.position),
        BattedBallJudge::MAX_RECORDED_HOME_RUN_DISTANCE_METERS);

    // 本塁の尖った角から実際の接地点を見る角度へ更新し、HUDも見た目の着地点と一致させます。
    const float landingOffsetX = m_rockState.position.x - m_battedBallOrigin.x;
    const float landingForward = m_battedBallOrigin.z - m_rockState.position.z;
    constexpr float RADIANS_TO_DEGREES = 180.0f / 3.1415926535f;
    m_battedBallSprayAngleDegrees =
        std::atan2(landingOffsetX, landingForward) * RADIANS_TO_DEGREES;

    if (!m_isBattedBallFairFoulResolved)
    {
        // 描画と同じ±45度の白線、線幅7.6cm、ボール半径3.65cmを使い、最初の接地点で確定します。
        const bool isFairAtGround = RealBaseballBoardRules::IsBallFairAtGround(
            m_rockState.position,
            STRIKE_ZONE_Z_METERS,
            BASEBALL_REAL_RADIUS_METERS);
        ResolveBattedBallFairFoul(!isFairAtGround);
    }

    if (m_isBattedBallFoulLocked)
    {
        // 最初の接地点が白線の外だった場合は、その後にフェア地域へ転がってもファウルのままにする
        m_battedBallOutcome = BattedBallOutcome::Foul;
        return;
    }

    // 白線内への接地またはフェアフェンスへの先行接触でフェア確定済みなので、着地後の角度では覆さない
    m_battedBallOutcome = m_hasClearedHomeRunFence
        ? BattedBallOutcome::HomeRun
        : BattedBallOutcome::Fair;
}

void PitchDebugScene::FinalizeRealBaseballBoardResultAtStop()
{
    if (m_hasProcessedCurrentPitchForGameState ||
        m_realBaseballBoardResult != RealBaseballBoardResult::None)
    {
        return;
    }

    // 看板に触れず停止した球には加点しない。
    if (m_battedBallOutcome != BattedBallOutcome::Foul)
        ApplyRealBaseballBoardResult(RealBaseballBoardResult::Out);
}

void PitchDebugScene::ApplyRealBaseballBoardResult(
    RealBaseballBoardResult result,
    float replayAdvancedTime)
{
    if (m_isReplayActive || result == RealBaseballBoardResult::None ||
        m_isBattedBallFoulLocked ||
        m_battedBallOutcome == BattedBallOutcome::Foul ||
        m_realBaseballBoardResult != RealBaseballBoardResult::None ||
        m_hasProcessedCurrentPitchForGameState)
    {
        return;
    }

    // 最初に触れた守備壁／フェンス、または停止した床だけを採用し、後のバウンドで結果を変えない
    m_realBaseballBoardResult = result;
    if (result == RealBaseballBoardResult::HomeRun) StartHomeRunCelebration(false);
    else if (m_soundEnabled && !m_isPredictionOnly)
    {
        switch (result)
        {
        case RealBaseballBoardResult::Out: PlayAudio::Result(PlayAudio::Verdict::Out); break;
        case RealBaseballBoardResult::Single: PlayAudio::Result(PlayAudio::Verdict::Single); break;
        case RealBaseballBoardResult::Double: PlayAudio::Result(PlayAudio::Verdict::Double); break;
        case RealBaseballBoardResult::Triple: PlayAudio::Result(PlayAudio::Verdict::Triple); break;
        default: break;
        }
    }
    // 衝突フレームの記録は物理更新の後に追加されるため、ここまで進めた時間も含める。
    m_replayBoardResultTimeSeconds = m_replayRecordingTimeSeconds + replayAdvancedTime;

    // 一球につき一度だけ、看板の点数を直接加算。走者の生還点は使わない。
    m_score += BattingCenter::Points(result);
    m_occupiedBases = { false, false, false };
    if (!m_pitchMode->UsesRandomPitchSelection() && result == RealBaseballBoardResult::Out) RecordOut();
    else { m_ballCount = 0; m_strikeCount = 0; }
    if (result == RealBaseballBoardResult::HomeRun)
        m_battedBallOutcome = BattedBallOutcome::HomeRun;
    // フェア打球のアウト・安打・長打・本塁打はいずれも打席終了なので、次打席の選手選択を解放する
    if (!m_pitchMode->UsesRandomPitchSelection()) m_isPlayerSelectionLocked = false;
    m_hasProcessedCurrentPitchForGameState = true;
}

void PitchDebugScene::ProcessCompletedPitchForGameState()
{
    if (m_hasProcessedCurrentPitchForGameState)
    {
        return;
    }

    const BattingResult result = m_battingSystem.GetResult();
    if (m_pitchMode->UsesRandomPitchSelection() && result != BattingResult::Fair)
    {
        if (result == BattingResult::TakenBall) ++m_score;
        m_hasProcessedCurrentPitchForGameState = true;
        return;
    }
    switch (result)
    {
    case BattingResult::TakenBall:
        // 4ボールで四球とし、押し出しが必要な走者だけを1つ進める
        ++m_ballCount;
        if (m_ballCount >= 4)
        {
            AwardWalk();
            m_ballCount = 0;
            m_strikeCount = 0;
        }
        break;
    case BattingResult::TakenStrike:
    case BattingResult::SwingAndMiss:
        // 見逃しと空振りは同じストライクとして数え、3つで1アウトにする
        ++m_strikeCount;
        if (m_strikeCount >= 3)
        {
            RecordOut();
        }
        break;
    case BattingResult::Foul:
        // 2ストライク後のファウルでは三振にせず、ストライク数を2のまま維持する
        if (m_strikeCount < 2)
        {
            ++m_strikeCount;
        }
        break;
    case BattingResult::Fair:
        FinalizeRealBaseballBoardResultAtStop();
        if (m_realBaseballBoardResult == RealBaseballBoardResult::None)
        {
            // 停止位置を拾えなかった場合も、看板命中がなければ加点しない
            ApplyRealBaseballBoardResult(RealBaseballBoardResult::Out);
        }
        return;
    case BattingResult::Ready:
    case BattingResult::Swinging:
    default:
        break;
    }

    m_hasProcessedCurrentPitchForGameState = true;
}

void PitchDebugScene::AwardWalk()
{
    // 四球は打席終了のみ。看板に当てていないので得点しない。
    m_occupiedBases = { false, false, false };
    m_isPlayerSelectionLocked = false;
}
void PitchDebugScene::RecordOut()
{
    m_ballCount = 0;
    m_strikeCount = 0;
    m_outCount = (std::min)(m_outCount + 1, 3);

    // 三振または打球アウトで一打席が完了したため、次打席の選手選択を解放する
    m_isPlayerSelectionLocked = false;

    if (m_outCount >= 3)
    {
        // 結果表示中はO=3を残し、走者だけ直ちに消す。次の投球開始時にO=0へ戻る
        m_occupiedBases = { false, false, false };
        m_isSideChangePending = true;
    }
}

void PitchDebugScene::ClearBattedBallOutcome()
{
    m_hasBattedBallFollowCamera = false;
    m_isBattedBallRolling = false;
    m_hasBattedBallTouchedGround = false;
    m_battedBallOrigin = {};
    m_battedBallSprayAngleDegrees = 0.0f;
    m_isBattedBallFairFoulResolved = false;
    m_isBattedBallFoulLocked = false;
    m_battedBallFenceCrossingHeightMeters = 0.0f;
    m_battedBallLandingDistanceMeters = 0.0f;
    m_hasClearedHomeRunFence = false;
    m_battedBallOutcome = BattedBallOutcome::None;

    // 野球盤の1打球結果とリプレイ表示時刻だけを消し、得点・B/S/O・走者は次の打席へ持ち越する
    m_realBaseballBoardResult = RealBaseballBoardResult::None;
    m_replayBoardResultTimeSeconds = -1.0f;
}

bool PitchDebugScene::IsRightHandedBatter() const
{
    if (m_pitchMode->UsesRandomPitchSelection()) return m_isSelectedBatterRightHanded;
    return m_cameraController.GetViewMode() == CameraViewMode::RightBatter;
}

Vec2 PitchDebugScene::GetReleasePoint() const
{
    const float width = static_cast<float>(Renderer::GetScreenWidth());

    const float height = static_cast<float>(Renderer::GetScreenHeight());
    return { width * 0.5f, height - 118.0f };
}

Vec2 PitchDebugScene::GetTargetPoint() const
{
    // 現在の画面横幅。ストライクゾーン中央を基準にする
    const float width = static_cast<float>(Renderer::GetScreenWidth());

    // 現在の画面高さ。ストライクゾーンの縦位置を決めるために使う
    const float height = static_cast<float>(Renderer::GetScreenHeight());
    return { width * 0.5f + m_targetOffsetX, height * 0.38f + m_targetOffsetY };
}

float PitchDebugScene::GetProgress() const
{
    // 投げ始めに球速から計算して保存した到達時間で進行度を割り出す
    // まだ投げていない初期状態では0除算を避けるため、最低値を使う
    const float pitchDuration = (std::max)(m_pitchDurationSeconds, 0.001f);
    return std::clamp(m_pitchTimer / (std::max)(pitchDuration, 0.001f), 0.0f, 1.0f);
}

float PitchDebugScene::GetPitchPlaybackScale() const
{
    if (m_isRealSpeedMode && !m_isReplayActive) return 1.0f;
    const float manualScale = m_isSlowMotionEnabled ? PITCH_SLOW_MOTION_PLAYBACK_SCALE : 1.0f;
    // リプレイは物理時間で保存済みなので、リリース演出を重ねて適用しない。
    return (m_isPitching && !m_isReplayActive)
        ? (std::min)(manualScale, m_releaseSlowMotionFrameScale) : manualScale;
}

Vec2 PitchDebugScene::GetBallPoint(float progress) const
{
    progress = std::clamp(progress, 0.0f, 1.0f);

    const PitchSetting& setting = GetCurrentPitchSetting();

    const Vec2 start = GetReleasePoint();

    const Vec2 target = GetTargetPoint();

    const float curve = std::sin(progress * 3.1415926535f);

    const float lateDrop = progress * progress;

    return {
        start.x + (target.x - start.x) * progress + setting.physics.horizontalBreakPixels * curve,
        start.y + (target.y - start.y) * progress + setting.physics.verticalBreakPixels * lateDrop,
    };
}
}
