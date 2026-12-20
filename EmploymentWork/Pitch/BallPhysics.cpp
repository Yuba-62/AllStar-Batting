#include "Pitch/BallPhysics.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace
{
    constexpr float PI = 3.1415926535f;

    constexpr float EPSILON = 0.00001f;

    float Length(const Vector3& value)
    {
        return std::sqrt(LengthSquared(value));
    }

    Vector3 NormalizeOrZero(const Vector3& value)
    {
        const float length = Length(value);
        if (length <= EPSILON)
        {
            return {};
        }
        return value / length;
    }

    // 0.0から1.0へ滑らかに変化する補間値を返す
    // ドラッグ・クライシスのCd低下を急な段差にしないために使う
    float SmoothStep01(float value)
    {
        const float t = std::clamp(value, 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }

    // 0度=左、90度=下、180度=右、270度=上という球種UI側の考え方に合わせている
    Vector3 DirectionFromMovementAngleDegrees(float degrees)
    {
        const float radians = degrees * PI / 180.0f;
        return { -std::cos(radians), -std::sin(radians), 0.0f };
    }

    // -1.0〜1.0の滑らかな疑似ノイズを返す
    // 毎フレームの乱数ではなくphaseから決まる値なので、RK4の予測軌道と実際の投球が同じブレ方になる
    float SmoothSignedWaveNoise(float phase, float seed)
    {
        const float firstWave = std::sin(phase + seed) * 0.55f;
        const float secondWave = std::sin(phase * 1.61803f + seed * 2.17f) * 0.30f;
        const float thirdWave = std::sin(phase * 2.41421f + seed * 0.71f) * 0.15f;
        return std::clamp(firstWave + secondWave + thirdWave, -1.0f, 1.0f);
    }
}

PhysicsState BallPhysics::IntegrateRK4(const PhysicsState& state, const MagnusPhysicsParameters& parameters, float deltaTime)
{
    if (deltaTime <= 0.0f)
    {
        return state;
    }

    // RK4の1回目評価。現在状態そのものから微分を取る
    const Derivative a = Evaluate(state, parameters, {}, 0.0f);

    // RK4の2回目評価。aで半ステップ進めた仮状態から微分を取る
    const Derivative b = Evaluate(state, parameters, a, deltaTime * 0.5f);

    // RK4の3回目評価。bで半ステップ進めた仮状態から微分を取る
    const Derivative c = Evaluate(state, parameters, b, deltaTime * 0.5f);

    // RK4の4回目評価。cで1ステップ進めた仮状態から微分を取る
    const Derivative d = Evaluate(state, parameters, c, deltaTime);

    // RK4の重み付き平均。中央のb/cを重くして、オイラー法より高精度に積分する
    const Vector3 positionDelta = (a.positionDerivative + (b.positionDerivative + c.positionDerivative) * 2.0f + d.positionDerivative) * (deltaTime / 6.0f);
    const Vector3 velocityDelta = (a.velocityDerivative + (b.velocityDerivative + c.velocityDerivative) * 2.0f + d.velocityDerivative) * (deltaTime / 6.0f);

    // 次フレームの物理状態
    PhysicsState nextState = state;
    nextState.position += positionDelta;
    nextState.velocity += velocityDelta;
    return nextState;
}

std::vector<TrajectoryPoint> BallPhysics::BuildTrajectory(const PhysicsState& initialState, const MagnusPhysicsParameters& parameters, float totalTime, float stepTime)
{
    std::vector<TrajectoryPoint> points;

    stepTime = std::max(stepTime, 0.001f);

    points.reserve(static_cast<size_t>(std::max(1.0f, totalTime / stepTime)) + 1);

    // 予測軌道を作るための一時状態。実際のゲーム状態は変更しない
    PhysicsState state = initialState;
    for (float time = 0.0f; time <= totalTime + EPSILON; time += stepTime)
    {
        points.push_back({ state.position });
        state = IntegrateRK4(state, parameters, stepTime);

        if (state.position.y < -0.5f)
        {
            points.push_back({ state.position });
            break;
        }
    }

    return points;
}

Vector3 BallPhysics::CalculateAcceleration(const PhysicsState& state, const MagnusPhysicsParameters& parameters)
{
    // 現在速度の大きさ。空気抵抗とマグヌス効果の強さに使う
    const float speed = Length(state.velocity);

    const float safeRadius = std::max(parameters.radius, EPSILON);
    const float crossSectionArea = PI * safeRadius * safeRadius;

    const float safeMass = std::max(parameters.mass, EPSILON);

    // 速度の方向。空気抵抗はこの反対方向に働く
    const Vector3 velocityDirection = NormalizeOrZero(state.velocity);

    // ドラッグ・クライシス込みのCd
    // 低速では基準Cd、高速域ではCdが下がるため、速い球ほど空気抵抗で失速しにくくなる
    const float effectiveDragCoefficient = CalculateDragCoefficient(speed, parameters);

    // 空気抵抗。F = 0.5 * rho * A * Cd * v^2 を使う
    // Cdは固定値ではなく、ドラッグ・クライシス込みのeffectiveDragCoefficientを使う
    const float dragForce = 0.5f * parameters.airDensity * crossSectionArea * effectiveDragCoefficient * speed * speed;
    const Vector3 dragAcceleration = velocityDirection * (-dragForce / safeMass);

    // マグヌス効果の方向。回転軸×速度方向に力が出るため、回転軸を変えると曲がる向きも変わる
    const Vector3 magnusDirectionSource = Cross(parameters.angularVelocity, state.velocity);
    const Vector3 magnusDirection = NormalizeOrZero(magnusDirectionSource);

    // 総回転数から作った角速度の大きさ
    // モデルの見た目は総回転で回すが、マグヌス効果には回転効率を掛けた有効回転だけを使う
    const float totalSpinRate = Length(parameters.angularVelocity);

    // 回転効率。0.0〜1.0へ丸め、ジャイロ成分など「変化を生みにくい回転」をここで除く
    const float spinEfficiency = std::clamp(parameters.spinEfficiency, 0.0f, 1.0f);

    // マグヌス効果に実際に使う有効回転
    // 例: 2800rpmで効率98%なら、有効回転は2744rpm相当として揚力を計算する
    const float effectiveSpinRate = totalSpinRate * spinEfficiency;

    // スピン係数。「ボール表面の有効回転速度 ÷ 飛んでいく速度」に近い値で、揚力係数Clの元になる
    const float spinParameter = (speed > EPSILON) ? (safeRadius * effectiveSpinRate / speed) : 0.0f;

    float liftCoefficient = 0.0f;
    if (parameters.useMeasuredBattedBallAerodynamics)
    {
        // NathanのStatcast打球軌道解析式 Cl = 1.120S / (0.583 + 2.333S) をそのまま使う
        // 線形倍率だけで揚力を作る方式より、高回転フライのClが際限なく増えず実測軌道へ近づく
        constexpr float MEASURED_LIFT_NUMERATOR = 1.120f;
        constexpr float MEASURED_LIFT_OFFSET = 0.583f;
        constexpr float MEASURED_LIFT_SPIN_SLOPE = 2.333f;
        const float denominator = MEASURED_LIFT_OFFSET + MEASURED_LIFT_SPIN_SLOPE * spinParameter;
        liftCoefficient = (denominator > EPSILON)
            ? MEASURED_LIFT_NUMERATOR * spinParameter / denominator
            : 0.0f;
        liftCoefficient = std::clamp(liftCoefficient, 0.0f, parameters.maxLiftCoefficient);
    }
    else
    {
        // 投球は従来どおり球種ごとの倍率を使い、既存の変化量を維持する
        liftCoefficient = std::clamp(
            parameters.magnusCoefficient * spinParameter,
            0.0f,
            parameters.maxLiftCoefficient);
    }

    // マグヌス力。F = 0.5 * rho * A * Cl * v^2 を方向ベクトルへ乗せて加速度に変換する
    const float magnusForce = 0.5f * parameters.airDensity * crossSectionArea * liftCoefficient * speed * speed;
    const Vector3 magnusAcceleration = magnusDirection * (magnusForce / safeMass);

    // シームシフトウェイク
    // 縫い目の向きで後流が片側へずれるため、マグヌスとは別の横力/下向き力として足す
    const Vector3 seamShiftedWakeAcceleration = CalculateSeamShiftedWakeAcceleration(speed, crossSectionArea, safeMass, velocityDirection, parameters);

    // バタつき効果
    const Vector3 flutterAcceleration = CalculateFlutterAcceleration(state, speed, crossSectionArea, safeMass, effectiveDragCoefficient, velocityDirection, parameters);

    // ナックルボールの不規則リフト
    // ほぼ非回転の球だけ、後流の左右差が安定せずに切り替わるものとして追加する
    const Vector3 knuckleWakeAcceleration = CalculateKnuckleWakeAcceleration(state, speed, crossSectionArea, safeMass, velocityDirection, parameters);

    // ナックルボールの演出用手元ブレ
    // 現実寄り設定では無効になり、主な変化は上のナックル後流で作る
    const Vector3 knuckleLateBreakAcceleration = CalculateKnuckleLateBreakAcceleration(state, speed, crossSectionArea, safeMass, velocityDirection, parameters);

    // 重力、空気抵抗、マグヌス効果、シームシフトウェイク、バタつき効果、ナックル後流を合成した最終加速度
    return parameters.gravity + dragAcceleration + magnusAcceleration + seamShiftedWakeAcceleration + flutterAcceleration + knuckleWakeAcceleration + knuckleLateBreakAcceleration;
}

float BallPhysics::CalculateDragCoefficient(float speed, const MagnusPhysicsParameters& parameters)
{
    if (parameters.useMeasuredBattedBallAerodynamics)
    {
        // Statcast打球軌道の当てはめで得られた Cd = 0.297 + 0.0292 * (回転数/1000rpm) を使う
        // バックスピンを増やすほど揚力だけでなく抗力も増えるため、異常に高く遠くまで伸びる打球を抑えられる
        constexpr float TWO_PI = 2.0f * PI;
        constexpr float RADIANS_PER_SECOND_TO_RPM = 60.0f / TWO_PI;
        constexpr float MEASURED_BASE_DRAG = 0.297f;
        constexpr float MEASURED_DRAG_PER_1000_RPM = 0.0292f;
        const float spinRateRpm =
            Length(parameters.angularVelocity) * RADIANS_PER_SECOND_TO_RPM;
        const float measuredDragCoefficient =
            MEASURED_BASE_DRAG +
            MEASURED_DRAG_PER_1000_RPM * (spinRateRpm / 1000.0f);
        return std::clamp(measuredDragCoefficient, 0.25f, 0.55f);
    }

    // speedKmhは球速、dragCoefficientはその速度で使う空気抵抗係数Cd
    struct DragCoefficientSample
    {
        float speedKmh;
        float dragCoefficient;
    };

    // ユーザー指定のドラッグ・クライシス表
    // 0km/h付近では風の壁が厚いCd=0.60とし、40km/h以降は指定値に沿って徐々に下げ
    static constexpr DragCoefficientSample DRAG_CRISIS_TABLE[] = {
        { 0.0f,   0.60f },
        { 40.0f,  0.55f },
        { 60.0f,  0.47f },
        { 80.0f,  0.42f },
        { 100.0f, 0.40f },
        { 120.0f, 0.36f },
        { 140.0f, 0.33f },
    };

    if (speed <= EPSILON)
    {
        return DRAG_CRISIS_TABLE[0].dragCoefficient;
    }

    // 物理計算のm/sを、ユーザー指定表と同じkm/hへ変換する
    const float speedKmh = speed * 3.6f;

    if (speedKmh <= DRAG_CRISIS_TABLE[0].speedKmh)
    {
        return DRAG_CRISIS_TABLE[0].dragCoefficient;
    }

    if (speedKmh >= DRAG_CRISIS_TABLE[std::size(DRAG_CRISIS_TABLE) - 1].speedKmh)
    {
        const float tableDragCoefficient = DRAG_CRISIS_TABLE[std::size(DRAG_CRISIS_TABLE) - 1].dragCoefficient;
        return (std::max)(tableDragCoefficient + parameters.dragCoefficient, parameters.dragCrisisMinimumDragCoefficient);
    }

    // 速度が入っている区間を探し、2点のCdを線形補間する
    // 例: 70km/hなら、60km/hの0.47と80km/hの0.42の中間を使う
    for (size_t i = 1; i < std::size(DRAG_CRISIS_TABLE); ++i)
    {
        const DragCoefficientSample& previous = DRAG_CRISIS_TABLE[i - 1];
        const DragCoefficientSample& current = DRAG_CRISIS_TABLE[i];
        if (speedKmh <= current.speedKmh)
        {
            const float speedRange = (std::max)(current.speedKmh - previous.speedKmh, EPSILON);
            const float blend = std::clamp((speedKmh - previous.speedKmh) / speedRange, 0.0f, 1.0f);
            const float tableDragCoefficient = previous.dragCoefficient + (current.dragCoefficient - previous.dragCoefficient) * blend;

            return (std::max)(tableDragCoefficient + parameters.dragCoefficient, parameters.dragCrisisMinimumDragCoefficient);
        }
    }

    return (std::max)(DRAG_CRISIS_TABLE[std::size(DRAG_CRISIS_TABLE) - 1].dragCoefficient + parameters.dragCoefficient, parameters.dragCrisisMinimumDragCoefficient);
}

Vector3 BallPhysics::CalculateSeamShiftedWakeAcceleration(float speed, float crossSectionArea, float safeMass, const Vector3& velocityDirection, const MagnusPhysicsParameters& parameters)
{
    // これにより4シームのようにSSWを弱くしたい球種も、同じ計算式のまま扱える
    if (speed <= EPSILON || parameters.seamShiftedWakeCoefficient <= 0.0f || 
        parameters.seamShiftedWakeStability <= 0.0f)
    {
        return {};
    }

    // 例: 縫い目が上側に偏るなら、後流が上で早く剥がれてボールは下へ沈む、という扱い
    const float forceDirectionDegrees = parameters.seamShiftedWakeSeamSideDegrees + 180.0f;
    const Vector3 rawForceDirection = DirectionFromMovementAngleDegrees(forceDirectionDegrees);

    // SSWはボールの進行方向そのものを加速/減速させる力ではなく、
    // 軌道を横や上下へそらす力として扱う
    const Vector3 perpendicularForceDirection = rawForceDirection - velocityDirection 
        * Dot(rawForceDirection, velocityDirection);
    const Vector3 forceDirection = NormalizeOrZero(perpendicularForceDirection);
    if (LengthSquared(forceDirection) <= EPSILON)
    {
        return {};
    }

    // 低速域では縫い目で作る後流の偏りが弱く見えるため、
    // 速度に応じて効果を滑らかに立ち上げ
    // 段差にするとRK4の途中評価で軌道が不自然に折れるので、
    // ドラッグ・クライシスと同じSmoothStepを使う
    const float speedRange = (std::max)(parameters.seamShiftedWakeFullSpeed - 
        parameters.seamShiftedWakeStartSpeed, EPSILON);
    const float speedBlend = SmoothStep01((speed - parameters.seamShiftedWakeStartSpeed) / 
        speedRange);

    // 実際に使うSSW係数
    const float stableCoefficient = 
        (std::max)(parameters.seamShiftedWakeCoefficient, 0.0f);
    const float stability = 
        std::clamp(parameters.seamShiftedWakeStability, 0.0f, 1.0f);
    const float seamWakeCoefficient = stableCoefficient * stability * speedBlend;

    // シームシフトウェイクの力
    // マグヌス力と同じ動圧式 F = 0.5 * rho * A * C * v^2 で扱い、
    // CだけをSSW専用係数にする
    const float seamWakeForce = 0.5f * parameters.airDensity * crossSectionArea * 
        seamWakeCoefficient * speed * speed;
    return forceDirection * (seamWakeForce / safeMass);
}

Vector3 BallPhysics::CalculateFlutterAcceleration(const PhysicsState& state, float speed, float crossSectionArea, float safeMass, float effectiveDragCoefficient, const Vector3& velocityDirection, const MagnusPhysicsParameters& parameters)
{
    // 係数、安定度、回転数、速度のどれかが足りない場合はバタつきを出さない
    if (speed <= EPSILON || parameters.flutterCoefficient <= 0.0f || parameters.flutterStability <= 0.0f)
    {
        return {};
    }

    const float totalSpinRate = Length(parameters.angularVelocity);
    if (totalSpinRate <= EPSILON)
    {
        return {};
    }

    // まずマグヌス方向を使い、ジャイロ回転などで方向が作れない時だけワールド上方向から横方向を作る
    Vector3 primaryDirection = NormalizeOrZero(Cross(parameters.angularVelocity, velocityDirection));
    if (LengthSquared(primaryDirection) <= EPSILON)
    {
        primaryDirection = NormalizeOrZero(Cross(velocityDirection, { 0.0f, 1.0f, 0.0f }));
    }
    if (LengthSquared(primaryDirection) <= EPSILON)
    {
        primaryDirection = { 1.0f, 0.0f, 0.0f };
    }

    Vector3 secondaryDirection = NormalizeOrZero(Cross(velocityDirection, primaryDirection));
    if (LengthSquared(secondaryDirection) <= EPSILON)
    {
        secondaryDirection = { 0.0f, 1.0f, 0.0f };
    }

    // RK4の途中評価でも連続的に変わるため、揺れがフレームごとに飛びにくくなる
    const float projectedTravelDistance = Dot(state.position, velocityDirection);
    const float estimatedFlightTime = projectedTravelDistance / (std::max)(speed, EPSILON);
    const float phaseOffset = parameters.flutterPhaseDegrees * PI / 180.0f;
    const float phase = totalSpinRate * (std::max)(parameters.flutterFrequencyMultiplier, 0.0f) * estimatedFlightTime + phaseOffset;

    const float spinEfficiency = std::clamp(parameters.spinEfficiency, 0.0f, 1.0f);
    const float gyroAmount = 1.0f - spinEfficiency;

    // ジャイロ回転に近いほどマグヌスによる軌道安定が弱いので、カルマン渦のような細かい乱れを強める
    const float irregularity = std::clamp(parameters.flutterIrregularity + gyroAmount * 0.45f, 0.0f, 1.0f);
    const float regularWaveA = std::sin(phase);
    const float regularWaveB = std::sin(phase * 1.73f + 0.65f);
    const float noisyWaveA = SmoothSignedWaveNoise(phase, phaseOffset + 0.31f);
    const float noisyWaveB = SmoothSignedWaveNoise(phase * 0.79f + 1.90f, phaseOffset + 2.73f);
    const float waveA = regularWaveA * (1.0f - irregularity) + noisyWaveA * irregularity;
    const float waveB = (regularWaveB * (1.0f - irregularity) + noisyWaveB * irregularity) * 0.45f;
    Vector3 flutterDirection = primaryDirection * waveA + secondaryDirection * waveB;
    flutterDirection = NormalizeOrZero(flutterDirection);
    if (LengthSquared(flutterDirection) <= EPSILON)
    {
        return {};
    }

    const float speedRange = (std::max)(parameters.flutterFullSpeed - parameters.flutterStartSpeed, EPSILON);
    const float speedBlend = SmoothStep01((speed - parameters.flutterStartSpeed) / speedRange);

    // 回転効率が低い球はジャイロ成分が増え、縫い目の通り方が不安定に見えやすいため、少しだけバタつきを増やす
    // Unsteady RANSで見られる「空気力が10%〜20%ほど脈打つ」成分
    const float forcePulseRatio = std::clamp(parameters.flutterForcePulseRatio, 0.0f, 0.30f);
    const float forcePulseNoise = SmoothSignedWaveNoise(phase * 1.13f + 0.40f, phaseOffset + 4.20f);
    const float forcePulseScale = std::max(0.0f, 1.0f + forcePulseRatio * forcePulseNoise);

    // 空気抵抗が小さい高速域では、進行方向の空気による安定化も弱いとみなし、ジャイロ回転時のブレを少し強める
    // Cd=0.55付近では0、Cd=0.33付近では1に近づくようにして、ドラッグ・クライシスとも連動させる
    const float lowDragBlend = SmoothStep01((0.55f - effectiveDragCoefficient) / (0.55f - 0.33f));

    // 回転効率が低いほど、マグヌス効果で支えられないぶんカルマン渦の影響を受けやすくする
    // gyroAmountを2乗して、効率50%程度では控えめ、0%に近いジャイロ回転で目立つようにする
    const float gyroFlutterBoost = 0.75f + gyroAmount * 0.65f;
    const float gyroVortexBoost = 1.0f
        + std::clamp(parameters.flutterGyroVortexSensitivity, 0.0f, 3.0f)
        * gyroAmount
        * gyroAmount
        * (0.70f + lowDragBlend * 0.60f);

    // バタつき力
    // 空気抵抗やSSWと同じ 0.5 * rho * A * C * v^2 の形にして、係数で強さを調整しやすくする
    const float rawFlutterCoefficient = (std::max)(parameters.flutterCoefficient, 0.0f)
        * std::clamp(parameters.flutterStability, 0.0f, 1.0f)
        * speedBlend
        * gyroFlutterBoost
        * gyroVortexBoost
        * forcePulseScale;
    const float flutterCoefficient = std::clamp(rawFlutterCoefficient, 0.0f, (std::max)(parameters.flutterMaximumCoefficient, 0.0f));
    const float flutterForce = 0.5f * parameters.airDensity * crossSectionArea * flutterCoefficient * speed * speed;
    return flutterDirection * (flutterForce / safeMass);
}

Vector3 BallPhysics::CalculateKnuckleWakeAcceleration(const PhysicsState& state, float speed, float crossSectionArea, float safeMass, const Vector3& velocityDirection, const MagnusPhysicsParameters& parameters)
{
    // ナックル用の係数が0なら、普通の球種には一切影響させない
    if (speed <= EPSILON || parameters.knuckleWakeCoefficient <= 0.0f)
    {
        return {};
    }

    // 現在の総回転数をrpmへ戻す
    // ナックルは回転効率ではなく「総回転数そのものが少ないか」が重要なので、angularVelocityの長さから判定する
    const float spinRateRpm = Length(parameters.angularVelocity) * 60.0f / (2.0f * PI);
    const float fullEffectRpm = (std::max)(parameters.knuckleWakeFullEffectRpm, 0.0f);
    const float thresholdRpm = (std::max)(parameters.knuckleWakeSpinThresholdRpm, fullEffectRpm + EPSILON);
    const float spinBlend = 1.0f - SmoothStep01((spinRateRpm - fullEffectRpm) / (thresholdRpm - fullEffectRpm));
    if (spinBlend <= 0.0f)
    {
        return {};
    }

    // ホーム方向へ飛ぶ球なら、おおむねX軸方向になり、ナックルの左右ブレを表現する
    Vector3 sideDirection = NormalizeOrZero(Cross({ 0.0f, 1.0f, 0.0f }, velocityDirection));
    if (LengthSquared(sideDirection) <= EPSILON)
    {
        sideDirection = NormalizeOrZero(Cross({ 1.0f, 0.0f, 0.0f }, velocityDirection));
    }
    if (LengthSquared(sideDirection) <= EPSILON)
    {
        sideDirection = { 1.0f, 0.0f, 0.0f };
    }

    // ナックルは左右ブレを主役にしつつ、少し上下にも揺らすことで予測しにくい軌道にする
    Vector3 liftDirection = NormalizeOrZero(Cross(velocityDirection, sideDirection));
    if (LengthSquared(liftDirection) <= EPSILON)
    {
        liftDirection = { 0.0f, 1.0f, 0.0f };
    }

    // 乱数ではなく位置から決まる値にすることで、RK4の予測軌道と実際の投球で同じ揺れ方になる
    const float forwardSpeed = (std::fabs(state.velocity.z) > EPSILON) ? std::fabs(state.velocity.z) : speed;
    const float estimatedFlightTime = (std::max)(state.position.z, 0.0f) / (std::max)(forwardSpeed, EPSILON);

    // ナックル研究では、低回転時の縫い目姿勢が非対称な空気力を作るため、時間乱数ではなく角速度から姿勢角を進める
    const float seed = parameters.knuckleWakeSeed;
    const float irregularity = std::clamp(parameters.knuckleWakeIrregularity, 0.0f, 1.0f);

    // 4倍周期だけだと規則的すぎるため、8倍成分と弱い滑らかノイズを少し混ぜて、実測データの凹凸に寄せる
    const float sidePhase = parameters.angularVelocity.z * estimatedFlightTime + seed;
    const float liftPhase = parameters.angularVelocity.x * estimatedFlightTime + seed * 0.73f + 1.10f;
    const float progressPhase = state.position.z / (std::max)(parameters.knuckleLateBreakReferenceDistanceMeters, EPSILON) * 2.0f * PI;
    const float sideCoefficient =
        std::sin(4.0f * sidePhase) * 0.80f +
        std::sin(8.0f * sidePhase + 0.45f) * 0.18f +
        SmoothSignedWaveNoise(progressPhase * 0.55f, seed + 2.10f) * 0.12f * irregularity;
    const float liftCoefficient =
        std::sin(4.0f * liftPhase) * 0.62f +
        std::sin(8.0f * liftPhase + 1.20f) * 0.14f +
        SmoothSignedWaveNoise(progressPhase * 0.49f + sideCoefficient, seed + 5.30f) * 0.10f * irregularity;

    Vector3 wakeCoefficientDirection = sideDirection * sideCoefficient + liftDirection * liftCoefficient;
    const float coefficientLength = Length(wakeCoefficientDirection);
    if (coefficientLength <= EPSILON)
    {
        return {};
    }
    if (coefficientLength > 1.0f)
    {
        wakeCoefficientDirection = wakeCoefficientDirection / coefficientLength;
    }

    const float speedBlend = SmoothStep01((speed - 18.0f) / 8.0f);

    const float strengthScale = 0.90f + std::fabs(SmoothSignedWaveNoise(progressPhase * 0.37f, seed + 7.90f)) * 0.10f;

    // ナックルの不規則リフト
    // 空気抵抗やマグヌスと同じ 0.5 * rho * A * C * v^2 の形にし、係数で調整しやすくする
    const float rawCoefficient = (std::max)(parameters.knuckleWakeCoefficient, 0.0f)
        * spinBlend
        * speedBlend
        * strengthScale;
    const float wakeCoefficient = std::clamp(rawCoefficient, 0.0f, (std::max)(parameters.knuckleWakeMaximumCoefficient, 0.0f));
    const float wakeForce = 0.5f * parameters.airDensity * crossSectionArea * wakeCoefficient * speed * speed;
    return wakeCoefficientDirection * (wakeForce / safeMass);
}

Vector3 BallPhysics::CalculateKnuckleLateBreakAcceleration(const PhysicsState& state, float speed, float crossSectionArea, float safeMass, const Vector3& velocityDirection, const MagnusPhysicsParameters& parameters)
{
    // 「非対称リフトの向きが予測しづらく変わる」ほうが現実に近いので、現在は無効化する
    return {};
}

BallPhysics::Derivative BallPhysics::Evaluate(const PhysicsState& initialState, const MagnusPhysicsParameters& parameters, const Derivative& derivative, float deltaTime)
{
    // RK4の途中評価用に、前の微分で仮に進めた状態
    PhysicsState state;
    state.position = initialState.position + derivative.positionDerivative * deltaTime;
    state.velocity = initialState.velocity + derivative.velocityDerivative * deltaTime;

    Derivative output;
    output.positionDerivative = state.velocity;
    output.velocityDerivative = CalculateAcceleration(state, parameters);
    return output;
}
