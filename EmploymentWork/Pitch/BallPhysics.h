#pragma once

#include <vector>

#include "Core/Vector3.h"

struct PhysicsState
{
    Vector3 position = {};

    // 1秒あたりにどの方向へどれだけ進むかを表す速度
    Vector3 velocity = {};
};

// マグヌス効果つき投球計算で使うパラメータ
// 値を変えると、球速・回転・落差・曲がり方が変わる
struct MagnusPhysicsParameters
{
    float mass = 0.145f;

    Vector3 gravity = { 0.0f, -9.8f, 0.0f };

    // 空気密度。標準大気に近い1.225kg/m^3を使い、空気抵抗とマグヌス効果の力を現実寄りにする
    float airDensity = 1.225f;

    // 硬式野球ボールの半径。直径7.3cmから、半径3.65cmとして扱う
    float radius = 0.0365f;

    // 空気抵抗係数Cdへ足す微調整値
    float dragCoefficient = 0.0f;

    // trueなら、MLB Statcast打球軌道から求められた回転依存のCd・Cl式を使う
    // 投球用の既存ドラッグ・クライシス表へ影響させず、打球だけ研究値へ切り替えるためのフラグ
    bool useMeasuredBattedBallAerodynamics = false;

    // ドラッグ・クライシスの表が始まる速度。単位はm/s
    // 40km/h = 約11.11m/sからCdがはっきり下がり始める目安として使う
    float dragCrisisStartSpeed = 40.0f / 3.6f;

    // ドラッグ・クライシス後のCdが安定する速度。単位はm/s
    // 140km/h = 約38.89m/s以上はCdが0.33付近で安定する扱いにする
    float dragCrisisEndSpeed = 140.0f / 3.6f;

    // 現在は速度別Cdテーブルを使うため、互換用に残する
    float dragCrisisHighSpeedDragScale = 1.0f;

    // 速度別Cdテーブルの下限
    // 140km/h以上ではCdが0.33付近で安定するため、下げすぎ防止の下限にも使う
    float dragCrisisMinimumDragCoefficient = 0.33f;

    // シームシフトウェイクの横力/揚力係数
    // 0なら無効、大きいほど縫い目で空気の剥離が偏り、マグヌス効果とは別の曲がりが強くなる
    float seamShiftedWakeCoefficient = 0.0f;

    // 0度=左側、90度=下側、180度=右側、270度=上側に縫い目が来る想定で、実際の力はその反対側へ出す
    float seamShiftedWakeSeamSideDegrees = 0.0f;

    float seamShiftedWakeStability = 0.0f;

    // シームシフトウェイクが効き始める速度。単位はm/s
    float seamShiftedWakeStartSpeed = 24.0f;

    // シームシフトウェイクがほぼ効き切る速度。単位はm/s
    // startからendまでを滑らかにつなぎ、球速差で急に軌道が折れないようにする
    float seamShiftedWakeFullSpeed = 36.0f;

    // バタつき効果の強さ
    float flutterCoefficient = 0.0f;

    // バタつき効果の周期倍率
    // 1.0なら回転数そのものに近い周期、2.0なら縫い目が多く通るような細かい周期として扱う
    float flutterFrequencyMultiplier = 2.0f;

    // バタつき効果の安定度
    // 1.0に近いほど揺れが残り、0.0に近いほどバタつきが出ない
    float flutterStability = 0.0f;

    // バタつき効果が効き始める速度。単位はm/s
    float flutterStartSpeed = 20.0f;

    // バタつき効果がほぼ効き切る速度。単位はm/s
    float flutterFullSpeed = 38.0f;

    // バタつき周期の初期位相。単位は度
    // 球種ごとにずらすと、同じ回転数でも揺れ始めの方向を変えられ
    float flutterPhaseDegrees = 0.0f;

    // Unsteady RANSで見られる10%〜20%程度の揚力/抗力の細かな変動をゲーム用に近似する
    float flutterForcePulseRatio = 0.15f;

    // バタつき方向の不規則さ
    float flutterIrregularity = 0.0f;

    // 回転効率が低い時に、カルマン渦による不規則ブレをどれだけ増やすか
    // spinEfficiencyが0に近いジャイロ回転ほど、マグヌスで安定しないためこの値の影響が強くなる
    float flutterGyroVortexSensitivity = 0.0f;

    // バタつき効果の上限係数
    float flutterMaximumCoefficient = 0.024f;

    // ナックルボール専用の不規則リフト係数
    // 0.0なら無効。非回転に近い球だけ、後流の偏りで左右上下へ揺れる力として使う
    float knuckleWakeCoefficient = 0.0f;

    // ナックル効果が消え始める回転数。単位はrpm
    // この値より回転数が高い球は、回転で後流が安定しやすいためナックル効果を弱くする
    float knuckleWakeSpinThresholdRpm = 180.0f;

    // ナックル効果が最大になる回転数。単位はrpm
    float knuckleWakeFullEffectRpm = 35.0f;

    // 大きいほど短い距離で左右の力が入れ替わり、ナックルらしい読みにくさが出る
    float knuckleWakeSwitchFrequency = 7.0f;

    // ナックルの不規則さ
    float knuckleWakeIrregularity = 1.0f;

    // ナックルの揺れパターンを球種ごとにずらすための種
    float knuckleWakeSeed = 0.0f;

    // ナックルの不規則リフト係数の上限
    float knuckleWakeMaximumCoefficient = 0.060f;

    // ナックルボールだけに使う、演出用の手元二段階ブレの強さ
    float knuckleLateBreakStrength = 0.0f;

    float knuckleLateBreakFirstShiftMeters = 0.15f;

    float knuckleLateBreakSecondShiftMeters = 0.20f;

    // 現在の現実寄りナックルでは、急降下パルスではなく縫い目姿勢由来の上下リフトで沈みを作る
    float knuckleLateBreakSecondDropMeters = 0.08f;

    // 0.0がリリース、1.0がストライクゾーン面なので、0.82ならかなり手元
    float knuckleLateBreakFirstProgress = 0.82f;

    float knuckleLateBreakSecondProgress = 0.91f;

    float knuckleLateBreakWidthProgress = 0.035f;

    float knuckleLateBreakDirectionSign = 1.0f;

    // PitchScenes側でストライクゾーンまでの距離を入れ、手元判定を実距離基準にする
    float knuckleLateBreakReferenceDistanceMeters = 16.64f;

    // スピン係数から揚力係数Clを作る倍率。大きいほど回転による曲がりが強くなる
    float magnusCoefficient = 1.55f;

    // 揚力係数Clの上限。回転数が高い時に非現実的な曲がりにならないよう制限する
    float maxLiftCoefficient = 0.42f;

    // 回転効率。0.0〜1.0で、総回転数のうちマグヌス効果に使える有効回転の割合を表す
    // 1.0なら全回転が変化に使われ、0.5なら半分だけが揚力/横変化に使われ
    float spinEfficiency = 1.0f;

    // 回転軸と回転速度をまとめた角速度ベクトル。単位はrad/s
    // モデルの見た目の回転には総回転を使い、マグヌス計算だけspinEfficiencyで有効回転へ変換する
    Vector3 angularVelocity = { 0.0f, 180.0f, 80.0f };
};

// RK4で作った軌道を描画用に保存する1点ぶんの情報
struct TrajectoryPoint
{
    Vector3 position = {};
};

// 投球/岩モデルの物理計算をまとめたクラス
// 4次のルンゲ・クッタ法で、重力・空気抵抗・マグヌス効果を同時に積分する
class BallPhysics
{
public:
    // 現在状態と物理パラメータから、1ステップ後の状態をRK4で計算する
    static PhysicsState IntegrateRK4(const PhysicsState& state, const MagnusPhysicsParameters& parameters, float deltaTime);

    // 指定時間ぶんの予測軌道を作る。Scene上にリアルな軌道線を描くために使う
    static std::vector<TrajectoryPoint> BuildTrajectory(const PhysicsState& initialState, const MagnusPhysicsParameters& parameters, float totalTime, float stepTime);

private:
    // 現在状態から加速度を計算する。重力、空気抵抗、マグヌス効果をここで合成する
    static Vector3 CalculateAcceleration(const PhysicsState& state, const MagnusPhysicsParameters& parameters);

    // 速度に応じた空気抵抗係数Cdを計算する
    // ドラッグ・クライシスにより、速い球ほどCdが下がって失速しにくくなる近似
    static float CalculateDragCoefficient(float speed, const MagnusPhysicsParameters& parameters);

    // 縫い目で後流が偏るシームシフトウェイク加速度を計算する
    // マグヌス効果とは別の力として、球種ごとの縫い目方向に応じた横変化/沈みを足す
    static Vector3 CalculateSeamShiftedWakeAcceleration(float speed, float crossSectionArea, float safeMass, const Vector3& velocityDirection, const MagnusPhysicsParameters& parameters);

    // バタつき効果の加速度を計算する
    // 回転数から縫い目通過の周期を作り、速度に直角な方向へ小さな周期的な揺れを足す
    static Vector3 CalculateFlutterAcceleration(const PhysicsState& state, float speed, float crossSectionArea, float safeMass, float effectiveDragCoefficient, const Vector3& velocityDirection, const MagnusPhysicsParameters& parameters);

    // ナックルボール専用の不規則リフト加速度を計算する
    // 低回転ほど後流が左右上下へ不安定に偏るものとして、速度に直角な方向へ滑らかな疑似カオス力を足す
    static Vector3 CalculateKnuckleWakeAcceleration(const PhysicsState& state, float speed, float crossSectionArea, float safeMass, const Vector3& velocityDirection, const MagnusPhysicsParameters& parameters);

    // ナックルボール専用の演出用手元二段階ブレ加速度を計算する
    static Vector3 CalculateKnuckleLateBreakAcceleration(const PhysicsState& state, float speed, float crossSectionArea, float safeMass, const Vector3& velocityDirection, const MagnusPhysicsParameters& parameters);

    // RK4内で使う微分値。positionDerivativeは速度、velocityDerivativeは加速度
    struct Derivative
    {
        // 位置の変化量。物理的には速度を表す
        Vector3 positionDerivative = {};

        // 速度の変化量。物理的には加速度を表す
        Vector3 velocityDerivative = {};
    };

    // RK4の途中評価を行い、その時点での位置/速度の微分を返す
    static Derivative Evaluate(const PhysicsState& initialState, const MagnusPhysicsParameters& parameters, const Derivative& derivative, float deltaTime);
};

