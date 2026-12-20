#include "Pitch/PitchDebugScene.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>

#include "Pitch/PitchVisualConstants.h"

namespace PitchScenes
{
char PitchDebugScene::ToUpperAscii(char character)
{
    if (character >= 'a' && character <= 'z')
    {
        return static_cast<char>(character - 'a' + 'A');
    }
    return character;
}

bool PitchDebugScene::PitchNameContains(const PitchSetting& setting, const char* token)
{
    if (setting.name == nullptr || token == nullptr || token[0] == '\0')
    {
        return false;
    }

    for (const char* nameCursor = setting.name; *nameCursor != '\0'; ++nameCursor)
    {
        const char* nameCheck = nameCursor;
        const char* tokenCheck = token;
        while (*nameCheck != '\0' && *tokenCheck != '\0' && ToUpperAscii(*nameCheck) == ToUpperAscii(*tokenCheck))
        {
            ++nameCheck;
            ++tokenCheck;
        }

        if (*tokenCheck == '\0')
        {
            return true;
        }
    }
    return false;
}

float PitchDebugScene::NormalizeMovementAngleDegrees(float degrees)
{
    float normalizedDegrees = std::fmod(degrees, 360.0f);
    if (normalizedDegrees < 0.0f)
    {
        normalizedDegrees += 360.0f;
    }
    return normalizedDegrees;
}

float PitchDebugScene::GetSignedMovementAngleDeltaDegrees(float fromDegrees, float toDegrees)
{
    float delta = NormalizeMovementAngleDegrees(toDegrees - fromDegrees);
    if (delta > 180.0f)
    {
        delta -= 360.0f;
    }
    return delta;
}

Vector3 PitchDebugScene::GetSpinAxisFromMovementAngleDegrees(float movementAngleDegrees)
{
    const float radians = movementAngleDegrees * 3.1415926535f / 180.0f;
    return {
        std::sin(radians),
        -std::cos(radians),
        0.0f,
    };
}

Vector3 PitchDebugScene::GetSpinEfficiencyAdjustedVisualAxis(const Vector3& efficientSpinAxis, const Vector3& travelDirection, float spinEfficiency) const
{
    const float clampedEfficiency = std::clamp(spinEfficiency, 0.0f, 1.0f);

    // 有効回転軸。藤川球児の270度ストレートならX軸方向になり、フォーシームの縦回転として見える
    const Vector3 normalizedEfficientAxis = NormalizeVector3OrFallback(efficientSpinAxis, { 1.0f, 0.0f, 0.0f });

    // ジャイロ回転軸。回転効率が0に近いほど、ボールは進行方向を軸に弾丸のように回る
    const Vector3 normalizedGyroAxis = NormalizeVector3OrFallback(travelDirection, { 0.0f, 0.0f, 1.0f });

    // 総回転数は保ったまま、軸だけを有効回転軸からジャイロ軸へ寄せる
    // これにより、効率が下がるほど縫い目の見え方がジャイロ寄りになり、マグヌスに使える回転との差が分かる
    const Vector3 blendedAxis =
        normalizedEfficientAxis * clampedEfficiency +
        normalizedGyroAxis * (1.0f - clampedEfficiency);
    return NormalizeVector3OrFallback(blendedAxis, normalizedEfficientAxis);
}

float PitchDebugScene::GetPitcherAdjustedMovementAngleDegrees(float rightHandedAngleDegrees) const
{
    if (m_pitcherThrowHand == PitcherThrowHand::Right)
    {
        return NormalizeMovementAngleDegrees(rightHandedAngleDegrees);
    }

    // 0度=左、90度=下、180度=右、270度=上の座標系なので、
    // 左投手では「180度 - 右投手角度」にすると、横だけがミラーされて縦方向は保たれ
    return NormalizeMovementAngleDegrees(180.0f - rightHandedAngleDegrees);
}

void PitchDebugScene::SetSeamShiftedWakePreset(MagnusPhysicsParameters& parameters, float seamSideDegrees, float coefficient, float stability, float startSpeed, float fullSpeed)
{
    parameters.seamShiftedWakeCoefficient = coefficient;

    parameters.seamShiftedWakeSeamSideDegrees = seamSideDegrees;

    // シンカー/チェンジアップ系は高め、4シームやカーブは低めにする
    parameters.seamShiftedWakeStability = stability;

    parameters.seamShiftedWakeStartSpeed = startSpeed;
    parameters.seamShiftedWakeFullSpeed = fullSpeed;
}

void PitchDebugScene::SetPitcherAdjustedSeamShiftedWakePreset(MagnusPhysicsParameters& parameters, float rightHandedSeamSideDegrees, float coefficient, float stability, float startSpeed, float fullSpeed) const
{
    SetSeamShiftedWakePreset(
        parameters,
        GetPitcherAdjustedMovementAngleDegrees(rightHandedSeamSideDegrees),
        coefficient,
        stability,
        startSpeed,
        fullSpeed);
}

void PitchDebugScene::ApplySeamShiftedWakePreset(const PitchSetting& setting, MagnusPhysicsParameters& parameters) const
{
    // 初期値はSSWなし。未対応の球種名を追加しても、急に変な横力が出ないようにする
    SetSeamShiftedWakePreset(parameters, 0.0f, 0.0f, 0.0f);

    if (PitchNameContains(setting, "SINKER") || PitchNameContains(setting, "TWO"))
    {
        // シンカー/ツーシーム
        // 縫い目が上・グラブ側に立つ想定にし、反対の下・腕側へSSWの力を出して、沈みと腕側の逃げを作る
        SetPitcherAdjustedSeamShiftedWakePreset(parameters, 315.0f, 0.095f, 0.95f, 25.0f, 37.0f);
    }
    else if (PitchNameContains(setting, "CHANGE") || PitchNameContains(setting, "FORK") || PitchNameContains(setting, "SPLIT"))
    {
        // 低回転でも縫い目向きで下方向の後流差が出るよう、下方向中心に少し腕側へ逃げるプリセットにする
        SetPitcherAdjustedSeamShiftedWakePreset(parameters, 285.0f, 0.080f, 0.78f, 22.0f, 40.0f);
    }
    else if (PitchNameContains(setting, "SWEEPER"))
    {
        SetPitcherAdjustedSeamShiftedWakePreset(parameters, 170.0f, 0.080f, 0.85f, 23.0f, 36.0f);
    }
    else if (PitchNameContains(setting, "CUTTER"))
    {
        // 4シームより少しジャイロ成分が増えた想定で、右上側の縫い目から反対の左下へ小さく切らせる
        SetPitcherAdjustedSeamShiftedWakePreset(parameters, 225.0f, 0.045f, 0.75f, 24.0f, 37.0f);
    }
    else if (PitchNameContains(setting, "SLIDER"))
    {
        // マグヌスの横変化を主役にしつつ、SSWで少しだけグラブ側・下方向の鋭さを足す
        SetPitcherAdjustedSeamShiftedWakePreset(parameters, 190.0f, 0.055f, 0.65f, 23.0f, 36.0f);
    }
    else if (PitchNameContains(setting, "CURVE"))
    {
        // 基本はトップスピンのマグヌスで落とし、SSWは上側縫い目から下方向へ少しだけ足す
        SetPitcherAdjustedSeamShiftedWakePreset(parameters, 270.0f, 0.040f, 0.50f, 20.0f, 32.0f);
    }
    else if (PitchNameContains(setting, "FAST") || PitchNameContains(setting, "FOUR"))
    {
        // 4シーム系ストレート
        // 縫い目は比較的対称に見えるためSSWは弱めにし、主役はバックスピンのマグヌスに残す
        SetPitcherAdjustedSeamShiftedWakePreset(parameters, 90.0f, 0.040f, 0.35f, 28.0f, 40.0f);
    }
}

void PitchDebugScene::SetFlutterPreset(
    MagnusPhysicsParameters& parameters,
    float coefficient,
    float frequencyMultiplier,
    float stability,
    float phaseDegrees,
    float startSpeed,
    float fullSpeed,
    float forcePulseRatio,
    float irregularity,
    float gyroVortexSensitivity,
    float maximumCoefficient)
{
    parameters.flutterCoefficient = coefficient;

    // 回転数に対して、揺れを何倍の周期として扱うか。大きいほど細かく震える見た目になる
    parameters.flutterFrequencyMultiplier = frequencyMultiplier;

    // バタつきが飛行中にどれだけ安定して残るか。ナックル的に不安定な球ほど高めにする
    parameters.flutterStability = stability;

    parameters.flutterPhaseDegrees = phaseDegrees;

    parameters.flutterStartSpeed = startSpeed;
    parameters.flutterFullSpeed = fullSpeed;

    // 縫い目通過で揚力/抗力が脈打つ割合。論文で見られる10%〜20%程度を基本値にする
    parameters.flutterForcePulseRatio = forcePulseRatio;

    // バタつき方向の不規則さ。ジャイロ寄りの球ほど高めにして、カルマン渦の影響を見せる
    parameters.flutterIrregularity = irregularity;

    // 回転効率が低い時に、カルマン渦の不規則ブレをどれだけ増幅するか
    parameters.flutterGyroVortexSensitivity = gyroVortexSensitivity;

    // バタつき係数の上限。強すぎて軌道全体が壊れないよう、数センチ程度の微振動に抑える
    parameters.flutterMaximumCoefficient = maximumCoefficient;
}

void PitchDebugScene::ApplyFlutterPreset(const PitchSetting& setting, MagnusPhysicsParameters& parameters) const
{
    // 初期値はバタつきなし。未対応の球種を追加しても、勝手に不自然な揺れが出ないようにする
    SetFlutterPreset(parameters, 0.0f, 0.0f, 0.0f, 0.0f);

    if (PitchNameContains(setting, "SINKER") || PitchNameContains(setting, "TWO"))
    {
        // シンカー/ツーシーム
        SetFlutterPreset(parameters, 0.0065f, 2.00f, 0.70f, 35.0f, 24.0f, 38.0f, 0.16f, 0.55f, 1.10f);
    }
    else if (PitchNameContains(setting, "CHANGE") || PitchNameContains(setting, "FORK") || PitchNameContains(setting, "SPLIT"))
    {
        // 回転効率が低く縫い目の向きが安定しにくい想定で、落ち際の細かな失速感を一番出しやすくする
        SetFlutterPreset(parameters, 0.0090f, 1.25f, 0.80f, 95.0f, 20.0f, 36.0f, 0.20f, 0.85f, 1.45f);
    }
    else if (PitchNameContains(setting, "SWEEPER"))
    {
        SetFlutterPreset(parameters, 0.0075f, 2.25f, 0.70f, 145.0f, 22.0f, 37.0f, 0.18f, 0.70f, 1.25f);
    }
    else if (PitchNameContains(setting, "CUTTER"))
    {
        SetFlutterPreset(parameters, 0.0055f, 3.00f, 0.65f, 210.0f, 24.0f, 38.0f, 0.15f, 0.55f, 1.05f);
    }
    else if (PitchNameContains(setting, "SLIDER"))
    {
        SetFlutterPreset(parameters, 0.0070f, 2.40f, 0.65f, 260.0f, 22.0f, 37.0f, 0.18f, 0.75f, 1.35f);
    }
    else if (PitchNameContains(setting, "CURVE"))
    {
        // 大きな落ちはトップスピンのマグヌスに任せ、バタつきは弱めにして不自然なジグザグを避ける
        SetFlutterPreset(parameters, 0.0045f, 2.00f, 0.55f, 120.0f, 18.0f, 32.0f, 0.14f, 0.50f, 0.95f);
    }
    else if (PitchNameContains(setting, "FAST") || PitchNameContains(setting, "FOUR"))
    {
        // 4シーム系ストレート
        SetFlutterPreset(parameters, 0.0035f, 4.00f, 0.35f, 20.0f, 28.0f, 42.0f, 0.12f, 0.30f, 0.85f);
    }
}

void PitchDebugScene::SetKnuckleWakePreset(
    MagnusPhysicsParameters& parameters,
    float coefficient,
    float spinThresholdRpm,
    float fullEffectRpm,
    float switchFrequency,
    float irregularity,
    float seed,
    float maximumCoefficient)
{
    // 後流の偏りが作る不規則リフトの強さ。0.0ならナックル効果は無効
    parameters.knuckleWakeCoefficient = coefficient;

    // この回転数を超えると、球の回転で後流が安定しやすくなるためナックル効果を0へ近づける
    parameters.knuckleWakeSpinThresholdRpm = spinThresholdRpm;

    // この回転数以下なら、ほぼ非回転としてナックル効果を最大にする
    parameters.knuckleWakeFullEffectRpm = fullEffectRpm;

    parameters.knuckleWakeSwitchFrequency = switchFrequency;

    parameters.knuckleWakeIrregularity = irregularity;

    parameters.knuckleWakeSeed = seed;

    // 強すぎるブレで狙い補正が壊れないようにする上限
    parameters.knuckleWakeMaximumCoefficient = maximumCoefficient;
}

void PitchDebugScene::SetKnuckleLateBreakPreset(
    MagnusPhysicsParameters& parameters,
    float strength,
    float firstShiftMeters,
    float secondShiftMeters,
    float secondDropMeters,
    float firstProgress,
    float secondProgress,
    float widthProgress,
    float directionSign,
    float referenceDistanceMeters)
{
    parameters.knuckleLateBreakStrength = strength;

    // 1段目と2段目の横ブレ量。m単位なので、0.15=15cm、0.20=20cm
    parameters.knuckleLateBreakFirstShiftMeters = firstShiftMeters;
    parameters.knuckleLateBreakSecondShiftMeters = secondShiftMeters;

    // 2段目で下方向へ落とす量。横だけでなく少し沈ませるとナックルの手元感が出る
    parameters.knuckleLateBreakSecondDropMeters = secondDropMeters;

    // 1段目と2段目が起きる投球進行度。1.0がストライクゾーン面
    parameters.knuckleLateBreakFirstProgress = firstProgress;
    parameters.knuckleLateBreakSecondProgress = secondProgress;

    parameters.knuckleLateBreakWidthProgress = widthProgress;

    parameters.knuckleLateBreakDirectionSign = directionSign;

    // 進行度計算に使う基準距離。リリースからストライクゾーンまでの実距離を入れ
    parameters.knuckleLateBreakReferenceDistanceMeters = referenceDistanceMeters;
}

void PitchDebugScene::ApplyKnuckleWakePreset(const PitchSetting& setting, MagnusPhysicsParameters& parameters) const
{
    // 初期値はナックル効果なし。普通の球種には一切影響させない
    SetKnuckleWakePreset(parameters, 0.0f, 180.0f, 35.0f, 0.0f, 0.0f, 0.0f);
    SetKnuckleLateBreakPreset(parameters, 0.0f, 0.15f, 0.20f, 0.08f, 0.82f, 0.91f, 0.035f, 1.0f, PITCH_DISTANCE_METERS);

    if (PitchNameContains(setting, "KNUCK"))
    {
        // ナックルボール
        // 約20rad/s=約190rpm以下の低回転で、マグヌスではなく縫い目姿勢由来の非対称リフトを出す
        SetKnuckleWakePreset(parameters, 0.026f, 190.0f, 30.0f, 1.0f, 0.55f, 3.17f, 0.034f);

        SetKnuckleLateBreakPreset(parameters, 0.0f, 0.08f, 0.10f, 0.03f, 0.82f, 0.91f, 0.060f, 1.0f, PITCH_DISTANCE_METERS);
    }
}

void PitchDebugScene::ApplyKnuckleWakeSeedForPitch(const PitchSetting& setting, MagnusPhysicsParameters& parameters)
{
    if (!PitchNameContains(setting, "KNUCK") || parameters.knuckleWakeCoefficient <= 0.0f)
    {
        return;
    }

    // まだナックル用の値が無い場合だけ作る
    EnsureKnucklePitchRandomness(setting);
    parameters.knuckleWakeSeed = m_knuckleWakeSeedRadians;
    parameters.knuckleLateBreakStrength = 0.0f;
}

MagnusPhysicsParameters PitchDebugScene::CreateMagnusParameters(const PitchSetting& setting) const
{
    // rpmをrad/sへ変換した角速度の大きさ
    const float spinRadiansPerSecond = GetPitchSpinRadiansPerSecond(setting);

    // 球種設定は右投手基準で持ち、左投手では横方向だけを自動ミラーする
    const float adjustedSpinAxisDegrees = GetPitcherAdjustedMovementAngleDegrees(setting.physics.spinAxisDegrees);
    const Vector3 efficientSpinAxis = GetSpinAxisFromMovementAngleDegrees(adjustedSpinAxisDegrees);

    // 投げ始めの総回転軸
    // 先にspinAxisDegreesで270度基準からの有効回転軸を決め、その後spinEfficiencyでジャイロ軸へ倒する
    const Vector3 totalSpinAxis = GetSpinEfficiencyAdjustedVisualAxis(
        efficientSpinAxis,
        { 0.0f, 0.0f, 1.0f },
        setting.physics.spinEfficiency);

    MagnusPhysicsParameters parameters = {};
    parameters.mass = 0.145f;
    parameters.gravity = { 0.0f, -9.8f, 0.0f };
    parameters.airDensity = 1.225f;
    parameters.radius = BASEBALL_REAL_RADIUS_METERS;
    // 空気抵抗係数CdはBallPhysics側の速度別テーブルで決める
    // 今回はユーザー指定の 40〜140km/h Cd表をそのまま使うため、球種別の追加補正は0.0にする
    parameters.dragCoefficient = 0.0f;

    // ドラッグ・クライシスの調整値
    // Cdテーブルは40km/h付近から下がり始め、140km/h以上では0.33付近で安定する想定
    parameters.dragCrisisStartSpeed = 40.0f / 3.6f;
    parameters.dragCrisisEndSpeed = 140.0f / 3.6f;

    // 下限は140km/h以上の安定値0.33に合わせる
    parameters.dragCrisisHighSpeedDragScale = 1.0f;
    parameters.dragCrisisMinimumDragCoefficient = 0.33f;

    // マグヌス係数
    // 回転効率を導入したことで、低効率の球は自然に変化が弱くなるため、係数自体は少し強めに戻す
    parameters.magnusCoefficient = 1.12f;

    // 揚力係数の上限
    // 2800rpm級のストレートが頭打ちになりすぎないよう、以前より少し高い上限にする
    parameters.maxLiftCoefficient = 0.42f;

    // 回転効率
    // spinRateRpmは見た目の総回転、spinEfficiencyはマグヌス効果に使える有効回転の割合として扱う
    parameters.spinEfficiency = std::clamp(setting.physics.spinEfficiency, 0.0f, 1.0f);

    // 角速度ベクトル
    // 総回転数は保ったまま、回転効率が低い球では進行方向軸のジャイロ成分を多く含む向きにする
    parameters.angularVelocity = {
        totalSpinAxis.x * spinRadiansPerSecond,
        totalSpinAxis.y * spinRadiansPerSecond,
        totalSpinAxis.z * spinRadiansPerSecond,
    };

    // 球種名から縫い目方向のプリセットを選び、シームシフトウェイクの力を有効化する
    // マグヌス効果とは別に、縫い目で後流がずれる分の横変化/沈みをRK4へ足す
    ApplySeamShiftedWakePreset(setting, parameters);

    // 球種名からバタつき効果のプリセットを選び、縫い目が空気を切る細かな揺れをRK4へ足す
    // 主役はマグヌス/SSWの軌道で、ここでは現実の球で感じる細かなブレを補助的に加える
    ApplyFlutterPreset(setting, parameters);

    // 球種名からナックル専用の不規則リフトを選び、非回転に近い球だけ左右へ揺れるようにする
    ApplyKnuckleWakePreset(setting, parameters);
    return parameters;
}

float PitchDebugScene::GetPitchSpinRadiansPerSecond(const PitchSetting& setting) const
{
    return setting.physics.spinRateRpm * 2.0f * 3.1415926535f / 60.0f;
}

Vector3 PitchDebugScene::GetRockTargetPoint3D() const
{
    return {
        m_targetOffsetX / TARGET_OFFSET_PIXELS_PER_METER,
        STRIKE_ZONE_CENTER_HEIGHT_METERS - m_targetOffsetY / TARGET_OFFSET_PIXELS_PER_METER,
        STRIKE_ZONE_Z_METERS,
    };
}

void PitchDebugScene::ClearKnucklePitchRandomness()
{
    m_hasKnucklePitchRandomness = false;
    m_knuckleAimScatterOffset = { 0.0f, 0.0f, 0.0f };
    m_knuckleWakeSeedRadians = 0.0f;
}

void PitchDebugScene::RefreshKnucklePitchRandomness(const PitchSetting& setting)
{
    if (!PitchNameContains(setting, "KNUCK"))
    {
        ClearKnucklePitchRandomness();
        return;
    }

    // 0〜15cmの距離と360度の方向をランダムに選ぶ
    // X/Yを別々に±15cmへ振ると斜め方向で15cmを超えるため、円の半径として15cm以内に収める
    std::uniform_real_distribution<float> radiusDistribution(0.0f, KNUCKLE_AIM_SCATTER_MAX_METERS);
    std::uniform_real_distribution<float> angleDistribution(0.0f, 2.0f * 3.1415926535f);
    const float scatterRadius = radiusDistribution(m_randomEngine);
    const float scatterAngle = angleDistribution(m_randomEngine);

    m_knuckleAimScatterOffset = {
        std::cos(scatterAngle) * scatterRadius,
        std::sin(scatterAngle) * scatterRadius,
        0.0f,
    };

    // ナックルの縫い目初期姿勢
    // RK4の中で毎フレーム乱数を使わず、固定した角度から滑らかな不規則リフトを作る
    std::uniform_real_distribution<float> seedDistribution(0.0f, 2.0f * 3.1415926535f);
    m_knuckleWakeSeedRadians = seedDistribution(m_randomEngine);
    m_hasKnucklePitchRandomness = true;
}

void PitchDebugScene::EnsureKnucklePitchRandomness(const PitchSetting& setting)
{
    if (!PitchNameContains(setting, "KNUCK"))
    {
        ClearKnucklePitchRandomness();
        return;
    }

    if (!m_hasKnucklePitchRandomness)
    {
        RefreshKnucklePitchRandomness(setting);
    }
}

Vector3 PitchDebugScene::ApplyKnuckleAimScatter(const PitchSetting& setting, const Vector3& redCrossTargetPosition)
{
    if (!PitchNameContains(setting, "KNUCK"))
    {
        return redCrossTargetPosition;
    }

    // 乱数を引かず、事前に固定されたズレ量だけを足す
    // そのため、赤十字を矢印キーで動かしても「同じナックルが狙い位置に対して平行移動する」挙動になる
    EnsureKnucklePitchRandomness(setting);
    Vector3 scatteredTarget = redCrossTargetPosition;
    scatteredTarget.x += m_knuckleAimScatterOffset.x;
    scatteredTarget.y += m_knuckleAimScatterOffset.y;
    scatteredTarget.z = STRIKE_ZONE_Z_METERS;
    return scatteredTarget;
}

Vector3 PitchDebugScene::GetCatcherReferencePoint3D() const
{
    const Vector3 strikeTarget = GetRockTargetPoint3D();
    return { strikeTarget.x, strikeTarget.y, CATCHER_Z_METERS };
}

void PitchDebugScene::TogglePitcherThrowHand()
{
    m_pitcherThrowHand = (m_pitcherThrowHand == PitcherThrowHand::Right)
        ? PitcherThrowHand::Left
        : PitcherThrowHand::Right;
}

float PitchDebugScene::GetPitcherReleaseSideOffsetX(const PitchSetting&) const
{
    const float sideOffsetMeters = (std::max)(std::fabs(PitchCatalog::GetPlayerProfile(m_playerIndex).releaseSideOffsetMeters), 0.0f);
    return (m_pitcherThrowHand == PitcherThrowHand::Right)
        ? sideOffsetMeters
        : -sideOffsetMeters;
}

float PitchDebugScene::GetPitcherReleaseSideOffsetX() const
{
    return GetPitcherReleaseSideOffsetX(GetCurrentPitchSetting());
}

const char* PitchDebugScene::GetPitcherThrowHandLabel() const
{
    // 物理パネルだけで使う表示名なので、RHP/LHPより分かりやすい日本語にする
    return (m_pitcherThrowHand == PitcherThrowHand::Right) ? "右投げ" : "左投げ";
}

float PitchDebugScene::GetPitchInitialSpeedKmh(const PitchSetting& setting) const
{
    return (std::max)(setting.physics.initialSpeedKmh, 1.0f);
}

bool PitchDebugScene::HasFinalSpeedTarget(const PitchSetting& setting) const
{
    return setting.physics.finalSpeedKmh > 0.0f;
}

float PitchDebugScene::GetPitchFinalSpeedTargetKmh(const PitchSetting& setting) const
{
    const float initialSpeedKmh = GetPitchInitialSpeedKmh(setting);
    const float finalSpeedKmh = (std::max)(setting.physics.finalSpeedKmh, 1.0f);
    return std::clamp(finalSpeedKmh, 1.0f, initialSpeedKmh);
}

float PitchDebugScene::ConvertVelocityToKmh(const Vector3& velocity) const
{
    const float metersPerSecond = std::sqrt(LengthSquared(velocity)) / (std::max)(SCENE_UNITS_PER_REAL_METER, 0.0001f);
    return metersPerSecond * 3.6f;
}

float PitchDebugScene::GetDisplayedFinalSpeedKmh(const PitchSetting& setting) const
{
    if (m_predictedFinalSpeedKmh > 0.0f)
    {
        return m_predictedFinalSpeedKmh;
    }
    return HasFinalSpeedTarget(setting) ? GetPitchFinalSpeedTargetKmh(setting) : 0.0f;
}

float PitchDebugScene::GetReleaseHeightMeters(const PitchSetting&) const
{
    // 0以下の値が入ると地面下から投げることになるため、最低10cmに丸める
    return (std::max)(PitchCatalog::GetPlayerProfile(m_playerIndex).releaseHeightMeters, 0.10f);
}

float PitchDebugScene::GetCurrentReleaseHeightMeters() const
{
    return GetReleaseHeightMeters(GetCurrentPitchSetting());
}

Vector3 PitchDebugScene::GetReleasePoint3D(const PitchSetting& setting) const
{
    return { GetPitcherReleaseSideOffsetX(setting), GetReleaseHeightMeters(setting), RELEASE_Z_METERS };
}

Vector3 PitchDebugScene::GetReleasePoint3D() const
{
    return GetReleasePoint3D(GetCurrentPitchSetting());
}

float PitchDebugScene::GetTravelDurationSeconds(const PitchSetting& setting, const Vector3& targetPosition) const
{
    const Vector3 releasePosition = GetReleasePoint3D(setting);
    const float sceneDistance = std::sqrt(LengthSquared(targetPosition - releasePosition));
    const float realDistanceMeters = sceneDistance / (std::max)(SCENE_UNITS_PER_REAL_METER, 0.0001f);
    const float initialSpeedKmh = GetPitchInitialSpeedKmh(setting);
    const float finalSpeedKmh = HasFinalSpeedTarget(setting) ? GetPitchFinalSpeedTargetKmh(setting) : initialSpeedKmh;
    const float averageSpeedMetersPerSecond = (std::max)(((initialSpeedKmh + finalSpeedKmh) * 0.5f) / 3.6f, 0.1f);
    return realDistanceMeters / averageSpeedMetersPerSecond;
}

float PitchDebugScene::GetStrikeZoneTravelDurationSeconds(const PitchSetting& setting) const
{
    return GetTravelDurationSeconds(setting, GetRockTargetPoint3D());
}

float PitchDebugScene::GetCatcherTravelDurationSeconds(const PitchSetting& setting) const
{
    return GetTravelDurationSeconds(setting, GetCatcherReferencePoint3D());
}

float PitchDebugScene::SimulateCatcherArrivalSpeedKmh(
    const Vector3& releasePosition,
    const Vector3& initialVelocity,
    const MagnusPhysicsParameters& parameters,
    float maxSimulationTime) const
{
    PhysicsState simulatedState = {};
    simulatedState.position = releasePosition;
    simulatedState.velocity = initialVelocity;

    // 終速合わせは細かすぎる必要はないが、RK4の精度を保つため通常の軌道計算と同じ刻みにする
    constexpr float STEP_TIME = 1.0f / 120.0f;
    const float safeMaxSimulationTime = (std::max)(maxSimulationTime, 0.1f);

    float elapsedTime = 0.0f;
    while (elapsedTime < safeMaxSimulationTime)
    {
        const float remainingTime = safeMaxSimulationTime - elapsedTime;
        const float step = (STEP_TIME < remainingTime) ? STEP_TIME : remainingTime;
        const PhysicsState previousState = simulatedState;
        simulatedState = BallPhysics::IntegrateRK4(simulatedState, parameters, step);
        elapsedTime += step;

        // キャッチャー面をまたいだ瞬間の速度を線形補間して取り出す
        // 位置だけでなく速度も補間することで、終速表示と実際の到達瞬間を合わせる
        if (HasCrossedCatcherPlane(previousState.position, simulatedState.position))
        {
            const float crossingRatio = GetCatcherCrossingRatio(previousState.position, simulatedState.position);
            const Vector3 catcherVelocity = previousState.velocity + (simulatedState.velocity - previousState.velocity) * crossingRatio;
            return ConvertVelocityToKmh(catcherVelocity);
        }
    }

    return ConvertVelocityToKmh(simulatedState.velocity);
}

MagnusPhysicsParameters PitchDebugScene::ApplyFinalSpeedTargetToParameters(
    const PitchSetting& setting,
    const Vector3& releasePosition,
    const Vector3& firstGuessVelocity,
    const MagnusPhysicsParameters& baseParameters,
    float catcherDuration) const
{
    // 終速未指定なら、これまで通りドラッグ・クライシス表と球種名プリセットだけで自然に減速させる
    if (!HasFinalSpeedTarget(setting))
    {
        return baseParameters;
    }

    const float targetFinalSpeedKmh = GetPitchFinalSpeedTargetKmh(setting);
    const float maxSimulationTime = (std::max)(catcherDuration * 3.0f, catcherDuration + 1.0f);

    // 負なら空気抵抗を少し軽く、正なら空気抵抗を強くして終速を合わせる
    constexpr float MIN_DRAG_ADJUSTMENT = -0.24f;
    constexpr float MAX_DRAG_ADJUSTMENT = 0.80f;
    constexpr int CALIBRATION_COUNT = 12;

    MagnusPhysicsParameters tunedParameters = baseParameters;

    tunedParameters.dragCrisisMinimumDragCoefficient = 0.08f;

    float lowerAdjustment = MIN_DRAG_ADJUSTMENT;
    float upperAdjustment = MAX_DRAG_ADJUSTMENT;

    // 指定範囲の一番軽い/重い空気抵抗でも届かない値なら、近い側へ丸める
    MagnusPhysicsParameters lowDragParameters = tunedParameters;
    lowDragParameters.dragCoefficient = lowerAdjustment;
    const float fastestFinalSpeedKmh = SimulateCatcherArrivalSpeedKmh(releasePosition, firstGuessVelocity, lowDragParameters, maxSimulationTime);
    if (targetFinalSpeedKmh >= fastestFinalSpeedKmh)
    {
        tunedParameters.dragCoefficient = lowerAdjustment;
        return tunedParameters;
    }

    MagnusPhysicsParameters highDragParameters = tunedParameters;
    highDragParameters.dragCoefficient = upperAdjustment;
    const float slowestFinalSpeedKmh = SimulateCatcherArrivalSpeedKmh(releasePosition, firstGuessVelocity, highDragParameters, maxSimulationTime);
    if (targetFinalSpeedKmh <= slowestFinalSpeedKmh)
    {
        tunedParameters.dragCoefficient = upperAdjustment;
        return tunedParameters;
    }

    // 空気抵抗を強くすると終速は下がるため、速度が速すぎる時は補正値を大きくする
    for (int i = 0; i < CALIBRATION_COUNT; ++i)
    {
        const float middleAdjustment = (lowerAdjustment + upperAdjustment) * 0.5f;
        MagnusPhysicsParameters testParameters = tunedParameters;
        testParameters.dragCoefficient = middleAdjustment;
        const float simulatedFinalSpeedKmh = SimulateCatcherArrivalSpeedKmh(releasePosition, firstGuessVelocity, testParameters, maxSimulationTime);

        if (simulatedFinalSpeedKmh > targetFinalSpeedKmh)
        {
            lowerAdjustment = middleAdjustment;
        }
        else
        {
            upperAdjustment = middleAdjustment;
        }
    }

    tunedParameters.dragCoefficient = (lowerAdjustment + upperAdjustment) * 0.5f;
    return tunedParameters;
}
}

