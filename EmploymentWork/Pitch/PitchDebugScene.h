#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <random>
#include <vector>
#include <string>

#include <DirectXMath.h>

#include "Pitch/BallPhysics.h"
#include "Pitch/BaseballField.h"
#include "Pitch/BattingSystem.h"
#include "Pitch/PitchCameraController.h"
#include "Pitch/PitchCatalog.h"
#include "Rendering/Renderer.h"
#include "Scene/Scene.h"
#include "Core/Vector3.h"

class ObjModel;

namespace PitchScenes
{
    class IPitchModeStrategy;
    class PitchAssetCache;

    struct Vec2
    {
        float x;
        float y;
    };

    using PitchSetting = PitchCatalog::PitchSetting;
    using PitcherThrowHand = PitchCatalog::PitcherThrowHand;
    using PlayerPitchProfile = PitchCatalog::PlayerPitchProfile;

    enum class QuizMode { None, PitchType, StrikeOrBall };

    class PitchDebugScene final : public Scene
    {
    public:
        PitchDebugScene(
            PitchAssetCache& assets,
            std::unique_ptr<IPitchModeStrategy> pitchMode,
            BattingControlMode battingControlMode,
            bool realSpeed = false, bool strikeout = false, bool practice = false, QuizMode quiz = QuizMode::None, bool ladder = false);
        ~PitchDebugScene() override;

        void GoBack() override;
        void Init() override;

        void Update(float deltaTime) override;

        void Draw() override;

        // タイトル画面とゲーム画面で共用する、UTF-8日本語対応のUI文字描画関数
        // 呼び出し箇所との互換性のため名前は残し、内部では野球中継風の太い游ゴシックを使用する
        static void DrawText5x7(float x, float y, const char* text, float scale, float r, float g, float b, float a);

    private:
        friend struct PresentationVerification;
        friend class PitchTunnelScene;

        // 1本のリプレイを、捕手目線とテレビ中継風の投手後方上空から交互に再生する
        enum class ReplayCameraMode
        {
            Catcher,
            PitcherHigh,
        };

        // 実際に計算されたボール状態を時刻付きで保存する、リプレイ専用の1サンプル
        // 再計算ではなく記録値を再生するため、ナックルやフェンス反射も本番と同じ軌道になる
        struct ReplaySample
        {
            float timeSeconds = 0.0f;
            PhysicsState ballState = {};
            Vector3 battedAngularVelocity = {};
            float visualSpinAngleRadians = 0.0f;
            // リプレイでも構えからフォロースルーまで同じバット姿勢を再現する進行度
            float batSwingProgress = 0.0f;
            float pitcherVideoTime = 0.0f;
            size_t battedBallTrailPointCount = 0;
            // 記録時の打者側。左打者のリプレイを右打者位置で描いてしまわないため保存する
            bool isRightHandedBatter = false;
            // 記録時の投手利き腕。左投手では投手後方カメラ角度を左右反転するため保存する
            bool isRightHandedPitcher = true;
            bool isPitching = false;
            bool isBattedBall = false;
        };


        static constexpr float DEFAULT_RELEASE_HEIGHT_METERS = PitchCatalog::DEFAULT_RELEASE_HEIGHT_METERS;
        static constexpr float DEFAULT_RELEASE_SIDE_OFFSET_METERS = PitchCatalog::DEFAULT_RELEASE_SIDE_OFFSET_METERS;


        // 投手板からホームベースまでの公式距離
        // 60フィート6インチをメートル換算した約18.44mで、ここは野球場の基準距離として固定する
        static constexpr float PITCHING_RUBBER_TO_HOME_PLATE_METERS = 18.44f;

        // 投手板よりホーム側でリリースする距離
        // 現実の投球は投手板の真上ではなく、踏み出したあと約1.5〜2.0m前でボールを離すため、
        static constexpr float RELEASE_EXTENSION_METERS = 1.80f;

        // リリース位置からストライクゾーン面までの実距離
        // 18.44mは投手板からホームまでなので、リリース位置から見るとRELEASE_EXTENSION_METERSぶん短くなる
        static constexpr float PITCH_DISTANCE_METERS = PITCHING_RUBBER_TO_HOME_PLATE_METERS - RELEASE_EXTENSION_METERS;

        // Scene内の1.0を何メートルとして扱うかの係数。1.0fなら「1 Scene Unit = 1m」
        static constexpr float SCENE_UNITS_PER_REAL_METER = 1.0f;

        // 投手側のリリース位置のZ座標。ここを基準に、捕手側へPITCH_DISTANCE_METERSぶん離してストライクゾーンを置く
        static constexpr float RELEASE_Z_METERS = 0.0f;

        // 「投手板からホームは18.44m」「リリースからホームはそれより短い」という関係をScene上でも見えるようにする
        static constexpr float PITCHING_RUBBER_Z_METERS = RELEASE_Z_METERS - RELEASE_EXTENSION_METERS * SCENE_UNITS_PER_REAL_METER;

        static constexpr float STRIKE_ZONE_Z_METERS = RELEASE_Z_METERS + PITCH_DISTANCE_METERS * SCENE_UNITS_PER_REAL_METER;

        // 投手板からキャッチャーまでの想定距離
        // 以前の「ピッチャーから20m」は投手板基準として残し、実際のボール飛距離ではリリース前進分を引く
        static constexpr float PITCHING_RUBBER_TO_CATCHER_METERS = 20.0f;

        // ホームまでと同じく、投手板基準の距離からリリース前進分を引いて、体感速度を実映像に近づける
        static constexpr float CATCHER_DISTANCE_METERS = PITCHING_RUBBER_TO_CATCHER_METERS - RELEASE_EXTENSION_METERS;
        static constexpr float CATCHER_Z_METERS = RELEASE_Z_METERS + CATCHER_DISTANCE_METERS * SCENE_UNITS_PER_REAL_METER;

        // ホームベースの横幅。公式サイズの17インチをメートルに直した約43.2cmとして扱う
        static constexpr float HOME_PLATE_WIDTH_METERS = 0.432f;

        static constexpr float RELEASE_HEIGHT_METERS = DEFAULT_RELEASE_HEIGHT_METERS;

        // ストライクゾーン下限の高さ。地面から45cm
        static constexpr float STRIKE_ZONE_BOTTOM_HEIGHT_METERS = 0.45f;

        // ストライクゾーン上限の高さ。地面から105cm
        static constexpr float STRIKE_ZONE_TOP_HEIGHT_METERS = 1.05f;

        // ストライクゾーン中心の高さ。下限45cmと上限105cmの中央、つまり75cm
        static constexpr float STRIKE_ZONE_CENTER_HEIGHT_METERS = (STRIKE_ZONE_BOTTOM_HEIGHT_METERS + STRIKE_ZONE_TOP_HEIGHT_METERS) * 0.5f;

        // ストライクゾーンの横幅。ホームベースと同じ43.2cmにする
        static constexpr float STRIKE_ZONE_WIDTH_METERS = HOME_PLATE_WIDTH_METERS;

        // ストライクゾーンの高さ。上限105cm - 下限45cm = 60cm
        static constexpr float STRIKE_ZONE_HEIGHT_METERS = STRIKE_ZONE_TOP_HEIGHT_METERS - STRIKE_ZONE_BOTTOM_HEIGHT_METERS;

        // バッター目線の横方向距離。ホームベース端から30cm離れた位置に目線カメラを置く
        static constexpr float BATTER_EYE_DISTANCE_FROM_HOME_PLATE_EDGE_METERS = 0.40f;

        static constexpr float BATTER_EYE_SIDE_X_METERS = HOME_PLATE_WIDTH_METERS * 0.5f + BATTER_EYE_DISTANCE_FROM_HOME_PLATE_EDGE_METERS;

        // 打者が実際にミートしにいく想定位置。ホームベース/ストライクゾーン面より35cm投手側を見にいく
        // ホームベース手前で完全にボールだけを追わず、少し先の打点を予測するカメラワークに使う
        static constexpr float BATTER_EYE_CONTACT_POINT_BEFORE_PLATE_METERS = 0.35f;

        // カメラが予測する打点と揃え、ホームベース面より35cm投手側をミート位置にする
        static constexpr float BATTING_CONTACT_PLANE_Z_METERS =
            STRIKE_ZONE_Z_METERS - BATTER_EYE_CONTACT_POINT_BEFORE_PLATE_METERS;

        // バッター目線が「ボール追従」から「予測打点寄り」へ変わり始める投球進行度
        // 0.0がリリース、1.0がストライクゾーン到達で、0.72以降をホーム手前として扱う
        static constexpr float BATTER_EYE_CONTACT_BLEND_START_PROGRESS = 0.72f;

        // バッター目線がほぼ予測打点を見るようになる投球進行度
        static constexpr float BATTER_EYE_CONTACT_BLEND_END_PROGRESS = 0.94f;

        // 画面上の狙い位置オフセットを3D空間のメートルへ変換する係数
        static constexpr float TARGET_OFFSET_PIXELS_PER_METER = 300.0f;

        // 赤い狙い十字をストライクゾーン外へどこまで動かせるかの余白。7cm外側まで狙えるようにする
        // 手動投球でゾーンの各辺から外へ狙える距離（メートル）。
        static constexpr float MANUAL_PITCH_MARGIN_METERS = 0.30f;
        static_assert(MANUAL_PITCH_MARGIN_METERS >= 0.0f);

        // ナックルボールだけ、赤十字から最大どれだけ実到達位置を散らすか
        // 0.15m = 15cmで、狙った場所へ毎回ぴったり行かないナックルらしさを作る
        static constexpr float KNUCKLE_AIM_SCATTER_MAX_METERS = 0.15f;

        const PlayerPitchProfile& GetCurrentPlayerProfile() const;

        const PitchSetting* GetCurrentPitchSettings() const;

        size_t GetPitchSettingCount() const;

        const PitchSetting& GetCurrentPitchSetting() const;

        void ApplyCurrentPlayerThrowHand();

        void CyclePlayer(int direction);

        // 自動打撃モードの投球待機中で、かつ現在の打席が終了済みなら選手を変更できる
        bool CanChangeSelectedPlayer() const;

        int SelectWeightedPitchIndex();

        void SetRandomAutoPitchTarget();

        // タイミング打撃用の動かせないミートカーソルを、次の一打席ぶんだけゾーン内へ抽選する。
        void RandomizeTimingBattingAimForNextAtBat();

        void PrepareRandomPitch();

        void StartSelectedPitch();

        // 3カウントの投球待機を開始する
        void BeginAutoPitchSequence();

        void UpdateInput(float deltaTime);

        void UpdateAutoPitch(float deltaTime);
        void UpdateNineGridInput(float deltaTime);
        void ApplyNineGridAim();
        void DrawNineGridHud(float width, float height) const;
        void DrawMachinePitchLabel() const;
        void PrepareNineGridMarker();
        PhysicsState PrepareTunnelPitch(int player, int pitch, MagnusPhysicsParameters& parameters) const;
        std::vector<Vector3> TraceTunnelPitch(int player, int pitch, float& speed,
            const std::vector<Vector3>* reference = nullptr) const;
        Vector3 GetNineGridMarkerPosition() const;

        void BeginPitchArrivalWait();

        void UpdatePitchAfterArrival(float deltaTime);

        // リプレイ記録・再生・カメラ状態をすべて消し、次の投球前記録を始められる状態へ戻す
        void ResetReplayRecording();

        // 投球していない待機中の直近2秒をリングバッファとして保存する
        // Space入力や自動投球開始より前から保存することで、リプレイをリリース2秒前から始める
        void UpdateReplayPreRoll(float deltaTime);

        void RecordReplaySample(float advancedTimeSeconds, bool isBattedBall);

        void BeginReplay();

        // Enter終了、Mスロー、結果別のカメラ切り替え、ボール状態の補間をまとめて更新する
        void UpdateReplay(float deltaTime);

        // 現在のリプレイ時刻を前後2サンプルで補間し、描画用ボール状態へ反映する
        void ApplyReplaySample(float playbackTimeSeconds);
        bool UsesUnderhandPitchVideo() const;
        float GetPitcherVideoTime(float frameRemainderSeconds = 0.0f) const;
        float m_replayPitcherVideoTime = 0.0f;
        static constexpr float PITCHER_VIDEO_RELEASE_SECONDS = 3.0f;

        // リプレイのカメラを現在モードへ合わせる。投手後方では画面外へ出た打球を追跡する
        void ApplyReplayCamera(float deltaTime);

        // 手動カメラのA/D回転と同じ円軌道式で、投手後方リプレイカメラの位置と注視点を更新する
        // コード設定の基準角度と、リプレイ中のA/D入力で変化する現在角度の両方を画面へ反映する
        void UpdateReplayPitcherOrbitTransform();
        void ApplyManualCamera();

        bool IsReplayBallOutsideCurrentView() const;

        // 現在のリプレイ位置が、打球方向ごとに距離の違う外野フェンスより外側かを判定する
        // ホームラン時の投手後方カメラを止める瞬間に使う
        bool IsReplayBallBeyondFence() const;

        // ホームランのフェンス越え時に、フェンスが画面へ入る内野側の専用固定構図へ移動する
        void SetReplayHomeRunFenceCameraView();

        // 捕手カメラからボール上端へ結んだ視線が高さ3mのフェンスに遮られたかを判定する
        // ボール全体がフェンスへ隠れた瞬間に投手後方リプレイへ切り替えるために使う
        bool IsReplayBallOccludedByFenceFromCatcher() const;

        // 捕手目線／投手後方上空へ切り替わった時のカメラ補間状態を初期化する
        void ResetReplayCameraState();

        void FollowBattedBall();
        void UpdateCameraInput(float deltaTime);
        void ApplyBatterBoxIntroCamera();
        bool IsBatterBoxIntroActive() const { return m_batterBoxIntroRemainingSeconds > 0.0f; }

        void ApplyDebugCamera(float deltaTime = 1.0f / 60.0f);

        // バッター目線の補間状態をリセットする
        void ResetBatterEyeLookTarget();

        Vector3 LerpVector3(const Vector3& from, const Vector3& to, float t) const;

        // 0から1へ滑らかに変化する補間値を返す
        // ホーム手前でボール追従から予測打点へ切り替える時の急なカメラ移動を抑える
        float SmoothStep01(float value) const;

        // 現在のボールZ位置から、リリース地点0.0〜ストライクゾーン到達1.0の進行度を返す
        float GetPitchProgressByZ(const Vector3& ballPosition) const;

        // 予測軌道上で、指定したZ座標に一番近い通過位置を返す
        // ホーム手前の予測打点を作るため、RK4で作った自然な軌道を線形補間する
        Vector3 GetTrajectoryPositionAtZ(float targetZ) const;

        // 打者がホーム手前で予測する打点を返す
        // ストライクゾーン面そのものではなく少し投手側を見ることで、実際のミート位置に近い目線にする
        Vector3 GetPredictedContactPoint3D() const;

        // 投球前は投手のリリース位置、投球中盤はボール、ホーム手前は予測打点へ少し先回りする
        Vector3 GetBatterEyeDesiredLookTarget() const;

        void UpdateBall(float deltaTime);

        void UpdateBattedBall(float deltaTime);

        // 打球と角度別フェンスの交差を調べ。3m以上ならホームラン、低ければ位置と速度を反射させる
        void ResolveBattedBallFenceCollision(
            const Vector3& previousPosition,
            Vector3& currentPosition,
            Vector3& currentVelocity,
            float replayAdvancedTime);

        // 打球線分と描画中の四角いピッチングマシン本体を照合し、接触位置で止めてアウトを確定する
        // 高速打球が1フレームで本体を通り抜けないよう、球半径を含む3次元の線分判定を使う
        bool ResolvePitchingMachineCollision(
            const Vector3& previousPosition,
            Vector3& currentPosition,
            Vector3& currentVelocity);

        // 打球線分と7枚の守備壁を照合し、最初に当たった位置でボールを止めてアウトを確定する
        // 1/120秒の物理更新でも高速ライナーが薄い板をすり抜けないよう、点ではなく線分で判定する
        bool ResolveRealBaseballBoardDefenderCollision(
            const Vector3& previousPosition,
            Vector3& currentPosition,
            Vector3& currentVelocity);

        // フェンスや守備壁で既に結果が決まっている場合は上書きしない
        void FinalizeRealBaseballBoardResultAtStop();

        // アウト・単打・二塁打・三塁打・ホームランを1回だけ適用し、走者と得点を更新する
        void ApplyRealBaseballBoardResult(RealBaseballBoardResult result, float replayAdvancedTime = 0.0f);

        // 見逃し／空振り／ファウルをB/S/Oへ反映し、四球や三振になった場合は走者・アウトも更新する
        void ProcessCompletedPitchForGameState();

        // 打撃結果の塁数だけ全走者と打者を進め、ホームを越えた人数を得点へ加算する


        // 四球時に一塁から連続して埋まっている走者だけを押し出し、満塁なら1点を加える
        void AwardWalk();

        // アウトを1つ追加し、3アウトなら走者を消して次の投球開始時に新しい攻撃へ切り替える
        void RecordOut();

        // 最初の接地またはフェア地域の壁接触でFAIR/FOULを1回だけ固定し、HUDとゲーム進行へ共有する
        void ResolveBattedBallFairFoul(bool isFoul);

        void FinalizeBattedBallOutcome();

        void ClearBattedBallOutcome();

        float GetBattedBallHorizontalDistance(const Vector3& position) const;

        void BeginBattedBallFlight(const BattingContactResult& contact);

        bool IsRightHandedBatter() const;

        void ResetPitch();

        static char ToUpperAscii(char character);

        // 今後PitchCatalogへ球種を追加した時、名前だけでSSWプリセットを自動選択するために使う
        static bool PitchNameContains(const PitchSetting& setting, const char* token);

        // 変化方向角度を0〜360度へ収める
        // 左投手用に角度を反転した時、-135度のような値が出ても扱いやすい角度へ戻す
        static float NormalizeMovementAngleDegrees(float degrees);

        // 角度fromから角度toへ向かう最短差分を-180〜180度で返す
        // 例: from=270, to=270なら0度、from=270, to=0なら90度として扱える
        static float GetSignedMovementAngleDeltaDegrees(float fromDegrees, float toDegrees);

        // 270度なら上方向のマグヌスを出すため、回転軸はZ軸ではなくX軸方向になる
        static Vector3 GetSpinAxisFromMovementAngleDegrees(float movementAngleDegrees);

        // 回転効率を見た目の回転軸へ反映する
        // 先にspinAxisDegreesで有効回転軸を決め、その後に1.0ならその軸、0.0に近づくほど進行方向軸のジャイロ回転へ倒する
        Vector3 GetSpinEfficiencyAdjustedVisualAxis(const Vector3& efficientSpinAxis, const Vector3& travelDirection, float spinEfficiency) const;

        // 右投手基準の変化方向角度を、現在の投手利き腕に合わせた角度へ変換する
        // 左投手では横方向だけを反転し、スライダー/シンカーなどの横変化が縦変化へ崩れないようにする
        float GetPitcherAdjustedMovementAngleDegrees(float rightHandedAngleDegrees) const;

        // 1球種ぶんのシームシフトウェイク設定を物理パラメータへ入れ
        // seamSideDegreesは「空気を乱す縫い目が見えている側」で、0度=左、90度=下、180度=右、270度=上
        static void SetSeamShiftedWakePreset(MagnusPhysicsParameters& parameters, float seamSideDegrees, float coefficient, float stability, float startSpeed = 24.0f, float fullSpeed = 36.0f);

        // 右投手基準で用意したSSWの縫い目方向を、現在の投手利き腕に合わせて入れ
        // 左投手では縫い目方向も横だけミラーし、腕側/グラブ側の動きが反対になるようにする
        void SetPitcherAdjustedSeamShiftedWakePreset(MagnusPhysicsParameters& parameters, float rightHandedSeamSideDegrees, float coefficient, float stability, float startSpeed = 24.0f, float fullSpeed = 36.0f) const;

        // 球種ごとの縫い目方向を、ゲーム用のSSWプリセットへ変換する
        // 右投手を基準に、ツーシーム/シンカーは腕側+沈み、カッター/スイーパーはグラブ側、フォーク/チェンジアップは沈みを強める
        void ApplySeamShiftedWakePreset(const PitchSetting& setting, MagnusPhysicsParameters& parameters) const;

        // 1球種ぶんのバタつき効果設定を物理パラメータへ入れ
        static void SetFlutterPreset(
            MagnusPhysicsParameters& parameters,
            float coefficient,
            float frequencyMultiplier,
            float stability,
            float phaseDegrees,
            float startSpeed = 22.0f,
            float fullSpeed = 38.0f,
            float forcePulseRatio = 0.15f,
            float irregularity = 0.45f,
            float gyroVortexSensitivity = 1.0f,
            float maximumCoefficient = 0.024f);

        // 球種ごとの縫い目通過による細かな揺れを、ゲーム用のバタつきプリセットへ変換する
        // 強くしすぎると軌道がガタガタに見えるため、SSWやマグヌスの主変化に小さく重なる補助効果として入れ
        void ApplyFlutterPreset(const PitchSetting& setting, MagnusPhysicsParameters& parameters) const;

        // 1球種ぶんのナックル後流設定を物理パラメータへ入れ
        // ナックルは回転で曲げるのではなく、非回転に近い時の後流の偏りで左右へ揺れる球として扱う
        static void SetKnuckleWakePreset(
            MagnusPhysicsParameters& parameters,
            float coefficient,
            float spinThresholdRpm,
            float fullEffectRpm,
            float switchFrequency,
            float irregularity,
            float seed,
            float maximumCoefficient = 0.060f);

        // ナックルボールの手元ブレ演出設定を物理パラメータへ入れ
        static void SetKnuckleLateBreakPreset(
            MagnusPhysicsParameters& parameters,
            float strength,
            float firstShiftMeters,
            float secondShiftMeters,
            float secondDropMeters,
            float firstProgress,
            float secondProgress,
            float widthProgress,
            float directionSign,
            float referenceDistanceMeters);

        // 球種名からナックルボール専用の不規則リフトを有効化する
        void ApplyKnuckleWakePreset(const PitchSetting& setting, MagnusPhysicsParameters& parameters) const;

        // ナックルの縫い目初期姿勢を、現在の投球で固定された乱数値として物理パラメータへ渡す
        // 乱数をここで毎回引くと、矢印キーで予測軌道を更新するたびに別の球になってしまう
        void ApplyKnuckleWakeSeedForPitch(const PitchSetting& setting, MagnusPhysicsParameters& parameters);

        // 現在の球種設定から、RK4マグヌス計算で使う3D物理パラメータを作る
        MagnusPhysicsParameters CreateMagnusParameters(const PitchSetting& setting) const;

        // 球種に設定された回転数rpmを、見た目の回転で使うrad/sへ変換する
        // spinEfficiencyはマグヌス効果に使える割合なので、縫い目の見た目回転では総回転数をそのまま使う
        float GetPitchSpinRadiansPerSecond(const PitchSetting& setting) const;

        // 画面上の狙い位置を、3D空間のストライクゾーン上にある赤十字位置へ変換する
        // キャッチャーはストライクゾーンより奥にいるため、捕手位置とは分けて扱う
        Vector3 GetRockTargetPoint3D() const;

        // ナックル専用の「今回の1球だけに使うランダム要素」を消す
        void ClearKnucklePitchRandomness();

        // ナックル専用のランダム要素を1回だけ作り直す
        void RefreshKnucklePitchRandomness(const PitchSetting& setting);

        // ナックルのランダム要素がまだ無ければ作る
        void EnsureKnucklePitchRandomness(const PitchSetting& setting);

        // ナックルボールだけ、赤十字から少し外れた実際の到達目標を作る
        // 赤十字そのものは動かさず、投球ごとの物理目標だけを最大15cm散らすことで、狙っても揺れるナックル感を出す
        Vector3 ApplyKnuckleAimScatter(const PitchSetting& setting, const Vector3& redCrossTargetPosition);

        // X/Yはストライクゾーンの狙い位置を基準にし、Zだけをキャッチャー面へ置くことで、
        Vector3 GetCatcherReferencePoint3D() const;

        // 右投手/左投手の利き腕を切り替える
        // 切り替え後はResetPitch側でリリース位置と予測軌道を作り直す
        void TogglePitcherThrowHand();

        // releaseSideOffsetMetersは「中心軸からの距離」なので、右投手なら+X、左投手なら-Xの符号をここで付ける
        float GetPitcherReleaseSideOffsetX(const PitchSetting& setting) const;

        float GetPitcherReleaseSideOffsetX() const;

        // 物理パネルへ表示する投手利き腕の短いラベル
        // 簡易5x7フォントで描きやすいよう、右投手=RHP、左投手=LHPにする
        const char* GetPitcherThrowHandLabel() const;

        // 指定球種の初速を安全なkm/h値として返す
        // ここを通すことで、0以下の値が入っても物理計算が止まらないようにする
        float GetPitchInitialSpeedKmh(const PitchSetting& setting) const;

        // finalSpeedKmhが0以下なら「指定なし」として、自然な空気抵抗で落ちた速度をそのまま使う
        bool HasFinalSpeedTarget(const PitchSetting& setting) const;

        // 指定球種の終速目標を安全なkm/h値として返す
        // 終速が初速を超えると物理的には加速指定になってしまうため、初速以下へ丸める
        float GetPitchFinalSpeedTargetKmh(const PitchSetting& setting) const;

        // 速度ベクトルをkm/hへ変換する
        // Sceneの1単位を1mとして扱っているため、将来スケールを変えた時もここだけで換算できる
        float ConvertVelocityToKmh(const Vector3& velocity) const;

        // 基本は予測軌道から計算した実際の捕手到達速度を表示し、まだ予測がない時だけ設定値を表示する
        float GetDisplayedFinalSpeedKmh(const PitchSetting& setting) const;

        float GetReleaseHeightMeters(const PitchSetting& setting) const;

        float GetCurrentReleaseHeightMeters() const;

        // 3D物理で使う投手のリリース位置
        Vector3 GetReleasePoint3D(const PitchSetting& setting) const;

        Vector3 GetReleasePoint3D() const;

        // 手入力のdurationを使わず、「実距離(m) ÷ 平均速度(m/s)」で決めるため、初速や終速を変えると到達時間も自動で変わる
        float GetTravelDurationSeconds(const PitchSetting& setting, const Vector3& targetPosition) const;

        // ストライクゾーンの赤十字まで届く目安時間
        float GetStrikeZoneTravelDurationSeconds(const PitchSetting& setting) const;

        // 実際の投球更新と予測軌道の終了時間は、ストライクゾーンではなくこのキャッチャー面を使う
        float GetCatcherTravelDurationSeconds(const PitchSetting& setting) const;

        // 指定した初速と空力パラメータで投げた時、キャッチャー面を通過する時の速度をkm/hで試算する
        // 終速パラメータに合わせて空気抵抗を調整する時の内部シミュレーションに使う
        float SimulateCatcherArrivalSpeedKmh(
            const Vector3& releasePosition,
            const Vector3& initialVelocity,
            const MagnusPhysicsParameters& parameters,
            float maxSimulationTime) const;

        // finalSpeedKmhが指定された球種だけ、終速へ近づくよう空気抵抗係数を自動調整する
        // ボールを途中でワープさせず、RK4の空気抵抗の強さを変えることで「初速は同じでも終速が違う」状態を作る
        MagnusPhysicsParameters ApplyFinalSpeedTargetToParameters(
            const PitchSetting& setting,
            const Vector3& releasePosition,
            const Vector3& firstGuessVelocity,
            const MagnusPhysicsParameters& baseParameters,
            float catcherDuration) const;

        // Rockモデルの投球物理状態を初期化する
        void ResetRockPhysics();

        // 投球用の予測軌道を作る
        std::vector<TrajectoryPoint> BuildPitchTrajectoryWithoutCorrection(
            const PhysicsState& initialState,
            const MagnusPhysicsParameters& parameters,
            float totalTime,
            float stepTime,
            float* reachedStrikeZoneTimeSeconds = nullptr,
            float* reachedCatcherTimeSeconds = nullptr,
            float* reachedCatcherSpeedKmh = nullptr) const;

        // ストライクゾーン面とキャッチャー面の両方を同じ判定で扱うための共通処理
        bool HasCrossedZPlane(const Vector3& previousPosition, const Vector3& currentPosition, float targetZ) const;

        // RK4の1ステップぶんを線形補間して、面上の正確な通過位置を取り出す
        float GetZPlaneCrossingRatio(const Vector3& previousPosition, const Vector3& currentPosition, float targetZ) const;

        // 2点の間を補間し、Zだけは確実に指定Z平面へ合わせた位置を返す
        Vector3 InterpolateToZPlane(const Vector3& previousPosition, const Vector3& currentPosition, float crossingRatio, float targetZ) const;

        // 2点の間でストライクゾーン面を通過したかを調べ
        bool HasCrossedStrikeZonePlane(const Vector3& previousPosition, const Vector3& currentPosition) const;

        // 2点の間のどの割合でストライクゾーン面に到達したかを返す
        float GetStrikeZoneCrossingRatio(const Vector3& previousPosition, const Vector3& currentPosition) const;

        // 2点の間を補間し、Zだけは確実にストライクゾーン面へ合わせた位置を返す
        Vector3 InterpolateToStrikeZonePlane(const Vector3& previousPosition, const Vector3& currentPosition, float crossingRatio) const;

        bool HasCrossedCatcherPlane(const Vector3& previousPosition, const Vector3& currentPosition) const;

        float GetCatcherCrossingRatio(const Vector3& previousPosition, const Vector3& currentPosition) const;

        // 2点の間を補間し、Zだけは確実にキャッチャー面へ合わせた位置を返す
        Vector3 InterpolateToCatcherPlane(const Vector3& previousPosition, const Vector3& currentPosition, float crossingRatio) const;

        // 指定した初速で投げたとき、ストライクゾーン面を通過する位置をRK4で試算して返す
        // 球を曲げたりワープさせたりせず、自然な物理軌道上の通過点だけを取り出す
        Vector3 SimulateStrikeZoneArrivalPosition(const Vector3& releasePosition, const Vector3& initialVelocity, const MagnusPhysicsParameters& parameters, float duration) const;

        // 球速を変えずに、ストライクゾーン面の到達位置がtargetPositionへ近づくリリース方向を反復計算する
        Vector3 SolveInitialVelocityForTarget(const Vector3& releasePosition, const Vector3& targetPosition, const Vector3& firstGuessVelocity, const MagnusPhysicsParameters& parameters, float duration) const;

        // RK4マグヌス計算でRockの位置と回転を進める
        void UpdateRockPhysics(float deltaTime);

        Vec2 GetReleasePoint() const;

        Vec2 GetTargetPoint() const;

        float GetProgress() const;

        float GetPitchPlaybackScale() const;

        Vec2 GetBallPoint(float progress) const;

        void DrawDebugView() const;

        // 公認寸法を使った軽量な野球グラウンドと、ホームラン判定に一致するフェンスを描画する
        void DrawSimpleField3D() const;

        int GetFlashingScoreBoardIndex() const;

        void DrawPitchingMachine3D(float opacity) const;

        // RK4とマグヌス効果で予測した3D軌道を、Scene内に線として描く
        void DrawMagnusTrajectory3D(const PitchSetting& setting) const;

        // リプレイで、記録済みサンプルから現在の再生時刻までの実投球軌道だけを描く
        void DrawReplayPitchTrail3D(const PitchSetting& setting) const;

        // 読み込んだ野球ボールモデルを、実寸直径7.3cmへ合わせるための倍率を返す
        float GetBaseballRealSizeScale(const ObjModel* baseballModel) const;

        // 球種ごとの握りから、実投球の角速度ベクトルを軸にボールを回す。
        DirectX::XMMATRIX CreateBaseballVisualWorldMatrix(
            const PitchSetting& setting,
            const Vector3& position,
            float modelScale,
            float spinAngleRadians) const;

        // 打球用の角速度ベクトルをそのまま回転軸として、ボールモデルのワールド行列を作る
        DirectX::XMMATRIX CreateBattedBallVisualWorldMatrix(
            const Vector3& position,
            float modelScale,
            float spinAngleRadians) const;

        // 現在のRK4物理状態に合わせてRockモデルを描画する
        void DrawRockModel3D(const PitchSetting& setting) const;

        void AdvancePitchSpin(float physicsSeconds);

        float GetDisplayedBatterSideX() const;

        // 右打者=+X／左打者=-Xの打席位置を基準に、ホームを横切る方向だけ左右反転する
        Vector3 GetBaseballBatHandlePosition3D() const;

        // 通常プレイではBattingSystem、リプレイでは記録サンプルからバットのスイング進行度を返す
        float GetDisplayedBaseballBatSwingProgress() const;

        // 通常プレイでは現在のカメラ側、リプレイでは記録時の値から右打者かどうかを返す
        bool IsDisplayedRightHandedBatter() const;

        Vector3 NormalizeVector3OrFallback(const Vector3& value, const Vector3& fallback) const;

        Vector3 GetBaseballBatGripToTipDirection3D(
            const ObjModel* batModel,
            const Vector3& handlePosition) const;

        // Assets内の野球バットFBXを、右=三塁側／左=一塁側の打席位置に合わせて3D描画する
        void DrawBaseballBat3D() const;


        void DrawBattedBallTrail3D() const;

        void DrawGrid(float width, float height) const;

        // 3D空間の線を太く見せるため、同じ線をXY平面上の法線方向へ少しずつずらして複数本描く
        // DirectXのLINELISTは基本的に太さ指定ができないため、ストライクゾーン用にこの関数で疑似的な太線を作る
        void DrawThickDebugLine3D(const Vector3& from, const Vector3& to, int lineCount, float spacing, float r, float g, float b, float a) const;

        // 軌道をずらさず、RK4で計算した実際のストライクゾーン通過位置へ赤十字を置く
        // 予測軌道はキャッチャーまで伸びるため、配列の最後ではなくSTRIKE_ZONE_Z_METERS上の通過点を使う
        Vector3 GetAimCrossPosition3D() const;

        // 自動投球では投球前から投球中まで隠し、捕手到達またはバット接触後だけ赤十字を表示する
        bool ShouldDrawPitchAimCross() const;

        // 自動投球の球種・球速・回転情報を、打者が結果を知ってよい状態になった時だけ公開する
        bool ShouldRevealPitchInformation() const;

        // ストライクゾーンを3D空間の固定位置に描く
        void DrawStrikeZone3D() const;

        // 現在選択中の球種で、投球前から見える予測軌道を線と点で描く
        void DrawPitchPath(const PitchSetting& setting) const;

        void DrawBallAndTarget(const PitchSetting& setting) const;

        // 右側のストライクゾーン表示サイズ。変更後は再ビルド。
        // 1.0=従来のサイズ、0.8=縦横80%。カーソルとマウス座標も同じ比率に追従。
        static constexpr float MEET_ZONE_DISPLAY_SCALE = 0.80f;
        // 位置：右端からゾーン枠までの余白(px)。大きくすると左へ移動。
        static constexpr float MEET_ZONE_RIGHT_MARGIN_PIXELS = 32.0f;
        // 縦中心の画面比率。0.5で画面中央、大きくすると下へ移動。
        static constexpr float MEET_ZONE_CENTER_Y_RATIO = 0.48f;
        static_assert(MEET_ZONE_RIGHT_MARGIN_PIXELS >= 0.0f &&
            MEET_ZONE_CENTER_Y_RATIO >= 0.0f && MEET_ZONE_CENTER_Y_RATIO <= 1.0f,
            "Meet zone position settings are out of range.");
        static_assert(MEET_ZONE_DISPLAY_SCALE > 0.0f && MEET_ZONE_DISPLAY_SCALE <= 1.0f,
            "Meet zone scale must be greater than zero and at most one to fit the panel.");
        // 1.0でマウス位置とカーソル位置が一致。大きいほど少ない移動で動く。
        static constexpr float MEET_MOUSE_SENSITIVITY = 1.0f;
        // 黒い点の表示専用。投球物理・打撃判定は変更しない。
        static constexpr float MEET_FAST_MARKER_MAX_OFFSET_METERS = 0.02f; // 直球は到達点から最大2cm
        static constexpr float MEET_BREAK_MARKER_MAX_OFFSET_METERS = 0.28f; // 変化球の最大移動幅
        static constexpr float MEET_BREAK_MARKER_START_PROGRESS = 0.50f; // 飛距離の50%から変化開始
        static_assert(MEET_FAST_MARKER_MAX_OFFSET_METERS >= 0.0f &&
            MEET_BREAK_MARKER_MAX_OFFSET_METERS >= 0.0f &&
            MEET_BREAK_MARKER_START_PROGRESS >= 0.0f && MEET_BREAK_MARKER_START_PROGRESS < 1.0f,
            "Invalid meet marker motion settings.");
        static_assert(MEET_MOUSE_SENSITIVITY > 0.0f, "Mouse sensitivity must be positive.");
        // 背景枠：ゾーンの大きさに下記の余白と見出し高さを加える（px）。
        static constexpr float MEET_PANEL_PADDING_X = 16.0f;
        static constexpr float MEET_PANEL_PADDING_Y = 16.0f;
        static constexpr float MEET_PANEL_HEADER_HEIGHT = 42.0f;
        // 背景枠だけの位置調整。正の値で右／下へ移動する（px）。
        static constexpr float MEET_PANEL_OFFSET_X = 0.0f;
        static constexpr float MEET_PANEL_OFFSET_Y = 0.0f;
        static_assert(MEET_PANEL_PADDING_X >= 0 && MEET_PANEL_PADDING_Y >= 0 &&
            MEET_PANEL_HEADER_HEIGHT >= 0, "Meet panel padding must be non-negative.");
        std::array<float, 4> GetMouseMeetPanel(float width, float height) const;
        bool UsesMouseMeetCursor() const;
        Vector3 GetMouseMeetLayout(float width, float height) const;
        void UpdateMouseMeetCursor();
        void DrawBatterEyeWipe(float width, float height) const;

        // 自動打撃2モードの画面上部へ、現在選手と左右矢印キーの変更可否を表示する
        void DrawPlayerSelectorHud(float width, float height) const;

        void DrawPitchTypeSelector(float width, float height) const;

        void DrawProgressMeter(float width, float height) const;

        // 右側に球速、回転数、変化量などの物理パラメータを文字で描く
        void DrawPhysicsPanel(float width, float height, const PitchSetting& setting) const;

        // 画面中央下へ、打撃操作、判定、打球速度、角度を表示する
        void DrawBattingHud(float width, float height) const;
        void DrawAtBatEndLabel(float width, float height) const;
        void DrawPitchCallLabel(float width, float height) const;
        void DrawGrowingLabel(const char* label, float timer, float width, float height,
            float r, float g, float b, float sizeScale = 1.0f) const;

        void DrawPhaseLabel(const char* label, float width, float height) const;

        void DrawPlayerSelectionOverlay(float width, float height) const;
        void DrawBatterSelectionOverlay(float width, float height) const;

        void DrawPlayFeedback(float width, float height) const;
        void DrawFieldLabels(float width, float height) const;
        void DrawBroadcastHud(float width, float height) const;
        void DrawPitchEffects(const Camera& camera) const;
        void DrawHomeRunCelebration(float width, float height) const;
        bool PredictConfidentHomeRun() const;
        void StartHomeRunCelebration(bool atContact);
        float GetHomeRunCelebrationAge() const;
        bool m_isPredictionOnly = false;
        bool m_homeRunCelebrationStarted = false;
        bool m_homeRunCalledAtContact = false;
        float m_homeRunCelebrationAge = 10.0f;
        float m_homeRunReplayEventTime = -1.0f;
        std::vector<Vector3> m_pitchEffectTrail;
        bool m_showAnalysis = false;
        bool m_feedbackEnabled = true;
        bool m_soundEnabled = true;
        bool m_pitchingMachineVisible = true;
        float m_contactFeedbackAge = 10.0f;
        Vector3 m_contactFeedbackPosition = {};

        // 画面左下へ、得点、B/S/Oカウント、一・二・三塁の走者、野球盤の色凡例を常時表示する
        void DrawGameStatusHud(float width, float height) const;

        // 着地した瞬間から、フェア/ファウル/ホームランを画面中央へ大きく表示する
        void DrawBattedBallOutcomeOverlay(float width, float height) const;

        // リプレイ中のカメラ名、Mスロー状態、Enter終了操作を画面上部へ表示する
        void DrawReplayHud(float width, float height) const;

        void DrawMovementIndicator(const PitchSetting& setting) const;

        static const std::array<unsigned char, 7>& GetGlyphRows(char character);

    private:
        // ===== 「終了！」演出の調整（ここを書き換えて再ビルド） =====
        static constexpr float AT_BAT_END_GROW_SECONDS = 0.9f;       // 拡大にかける秒数。0なら即座に最大サイズ。
        // 判定文字のサイズ倍率（変更後は再ビルド）。1.0=従来、0.75=75%、0.5=半分。
        // 開始時から拡大完了まで全体へ適用。「終了！」のサイズには影響しない。
        static constexpr float STRIKE_LABEL_SIZE_SCALE = 0.5f;
        static constexpr float BALL_LABEL_SIZE_SCALE = 0.5f;
        static_assert(STRIKE_LABEL_SIZE_SCALE > 0.0f && BALL_LABEL_SIZE_SCALE > 0.0f,
            "Pitch call label scales must be positive.");
        static constexpr float AT_BAT_END_MAX_FONT_SIZE = 288.0f;   // 最終文字サイズ（1280×720以上でのピクセル数）。
        static constexpr float AT_BAT_END_INITIAL_FONT_SIZE = 48.0f;// 拡大開始時の文字サイズ。
        static constexpr float AT_BAT_END_HOLD_SECONDS = 0.6f;       // 拡大完了後に表示を保つ秒数。
        static_assert(AT_BAT_END_GROW_SECONDS >= 0.0f && AT_BAT_END_HOLD_SECONDS >= 0.0f,
            "End animation durations must be non-negative.");
        static_assert(AT_BAT_END_INITIAL_FONT_SIZE > 0.0f && AT_BAT_END_MAX_FONT_SIZE >= AT_BAT_END_INITIAL_FONT_SIZE,
            "End animation maximum size must be at least the positive initial size.");

        // 3・2・1をそれぞれ1秒表示し、0になった瞬間に投球する。
        static constexpr float AUTO_PITCH_COUNTDOWN_SECONDS = 3.0f;
        static constexpr float PITCH_RETURN_DELAY_SECONDS = 1.0f;

        static constexpr float BATTED_BALL_OUTCOME_DISPLAY_SECONDS = 2.5f;

        // リプレイをスロー再生する時は25%速度にし、球筋と打球の回転を観察しやすくする
        static constexpr float REPLAY_SLOW_PLAYBACK_SCALE = 0.25f;

        // ===== リプレイ画面の文字演出（数値を変更して再ビルド） =====
        // この秒数ごとに表示／非表示を切り替える。例：0.5秒表示＋0.5秒非表示。
        static constexpr float REPLAY_BLINK_INTERVAL_SECONDS = 0.5f;
        // 色はRGBの順で、それぞれ0.0〜1.0（赤・緑・青）。
        static constexpr std::array<float, 3> REPLAY_LABEL_COLOR = { 1.0f, 0.10f, 0.10f }; // 赤
        static constexpr std::array<float, 3> REPLAY_NEXT_PITCH_COLOR = { 1.0f, 1.0f, 1.0f }; // 白
        static_assert(REPLAY_BLINK_INTERVAL_SECONDS > 0.0f, "Replay blink interval must be positive.");

        static constexpr float REPLAY_END_HOLD_SECONDS = 0.8f;

        // ホームランの投手後方映像で、ボールがフェンス外へ出た後も同じ画角を見せる時間
        static constexpr float REPLAY_HOME_RUN_CAMERA_FREEZE_SECONDS = 2.0f;

        // 投球リプレイへ含める、ボールが手から離れる前の待機映像の長さ
        static constexpr float REPLAY_PRE_ROLL_SECONDS = 2.0f;

        int m_playerIndex = 0;
        // Sceneは共有モデルを所有せず、Resource Managerを参照する
        PitchAssetCache& m_assets;

        // 手動/自動の差はStrategyが所有し、Scene本体から条件分岐を追い出す
        std::unique_ptr<IPitchModeStrategy> m_pitchMode;

        BattingControlMode m_battingControlMode = BattingControlMode::MeetCursor;

        // 選手選択をEnterで確定してから、安打・アウト・三振・四球で打席が終わるまで選手変更を禁止する
        bool m_isPlayerSelectionLocked = false;
        bool m_isBatterSelectionActive = false;
        BattingCenterActivity m_centerActivity;
        float m_batterBoxIntroRemainingSeconds = 0.0f;
        bool m_isAtBatEndActive = false;
        float m_atBatEndTimer = 0.0f;
        // 一打席の間は視点切替に関係なく選択した打者側を維持する。
        bool m_isSelectedBatterRightHanded = true;

        float m_autoPitchWaitTimer = 0.0f;
        bool m_isAutoPitchSequenceActive = false;

        // ミートカーソル／タイミング打撃では、捕手到達またはバット接触まで狙い位置と球種情報を隠す
        bool m_isAutoPitchResultRevealed = false;
        float m_pitchArrivedTimer = 0.0f;
        bool m_isWaitingAfterPitch = false;

        std::vector<ReplaySample> m_replaySamples;
        struct ReplayNetHit { float time; Vector3 point, normal, velocity; };
        std::vector<ReplayNetHit> m_replayNetHits;
        float m_replayRecordingTimeSeconds = 0.0f;
        float m_replayPlaybackTimeSeconds = 0.0f;
        float m_replayBlinkTimerSeconds = 0.0f;

        // リプレイの現在時刻に対応するバットのスイング進行度
        float m_replayBatSwingProgress = 0.0f;

        // リプレイの現在時刻までに描いてよい打球軌道の点数
        size_t m_replayBattedBallTrailPointCount = 0;

        // 現在再生しているサンプルが右打者かどうか。falseなら左打者としてバットを左右反転する
        bool m_replayIsRightHandedBatter = false;

        // 現在再生しているサンプルが右投手かどうか。左投手では投手後方カメラの基準角度を反転する
        bool m_replayIsRightHandedPitcher = true;

        // 打球判定が確定したリプレイ時刻。再生中もこの時刻から結果表示を出す
        float m_replayOutcomeTimeSeconds = -1.0f;

        bool m_isReplayActive = false;
        ReplayCameraMode m_replayCameraMode = ReplayCameraMode::Catcher;

        bool m_isReplayBroadcastFollowingBall = false;
        Vector3 m_replayCameraPosition = {};
        Vector3 m_replayCameraLookTarget = {};

        // ホームランの投手後方映像でフェンス越え後のカメラをその場に固定する状態と経過時間
        // ボールの再生自体は進めつつ、位置と注視点だけを動かさず2秒後の視点切り替えを待つ
        bool m_isReplayHomeRunCameraFrozen = false;
        float m_replayHomeRunCameraFreezeTimerSeconds = 0.0f;

        // 投手後方リプレイカメラの現在のY軸回転角度
        // 各投手後方リプレイの開始時はコード設定値へ戻り、固定カメラ中はA/Dで増減する
        float m_replayPitcherCameraYawDegrees = 0.0f;

        std::mt19937 m_randomEngine{ std::random_device{}() };

        int m_pitchType = 0;

        float m_targetOffsetX = 0.0f;

        float m_targetOffsetY = 0.0f;

        // ナックルだけが持つ、赤十字から実際の到達点を外す量
        Vector3 m_knuckleAimScatterOffset = {};

        // ナックルの到達ズレと縫い目初期姿勢が、現在の1球用に決まっているかどうか
        bool m_hasKnucklePitchRandomness = false;

        // ナックルの不規則リフト計算で使う縫い目初期姿勢の角度
        // 毎フレーム乱数にせず、1球ごとに固定することで軌道線と実投球を一致させる
        float m_knuckleWakeSeedRadians = 0.0f;

        float m_releaseReturnRemaining = 0.0f;
        float m_pitchSpinCloseUpRemainingSeconds = 0.0f;
        bool IsPitchSpinCloseUpActive() const { return m_isPitching && m_pitchSpinCloseUpRemainingSeconds > 0.0f; }
        float m_pitchTimer = 0.0f;

        float m_pitchDurationSeconds = 0.0f;

        // RK4で更新中の現在速度。km/h表示へ使いやすいよう、毎フレームm/sから換算して保存する
        float m_currentSpeedKmh = 0.0f;

        // キャッチャー面へ到達する時の予測終速。finalSpeedKmh未指定の球種では、この値を画面に表示する
        float m_predictedFinalSpeedKmh = 0.0f;

        bool m_isPitching = false;

        BattingSystem m_battingSystem;

        // trueの間は投球用の目標到達処理ではなく、打球用の空中・バウンド・転がり更新を行う
        bool m_isBattedBallFlying = false;

        // 小さなバウンドが収まり、地面上を転がっている間だけtrueにする
        // 転がり中は重力で地面へ潜らないよう、RK4から地面専用の摩擦移動へ切り替える
        bool m_isBattedBallRolling = false;

        // FAIR/FOUL/HOME RUNは最初の接地だけで確定するため、2回目以降のバウンドと区別する
        bool m_hasBattedBallTouchedGround = false;

        float m_battedBallFlightTimer = 0.0f;
        // 通常打撃の影追従カメラ。次球の準備時に解除する。
        static constexpr float BATTED_FOLLOW_CAMERA_DELAY_SECONDS = 1.0f;
        bool m_hasBattedBallFollowCamera = false;
        float m_nextNetRestitution = 0.0f;
        bool m_canSkipAfterFarWall = false;
        bool m_skipFinalReplay = false;

        // 打球専用の重力、空気抵抗、バックスピン。投球中の球種パラメータは上書きしない
        MagnusPhysicsParameters m_battedBallParameters = {};

        // 接触後の実軌道を一定間隔で保存し、フェア/ファウルの飛び方を画面で確認する
        std::vector<Vector3> m_battedBallTrail;

        bool m_isBattedBallTrailVisible = true;

        // 打球飛距離とフェンス判定の原点。描画と同じく本塁の尖った角を保存する
        Vector3 m_battedBallOrigin = {};

        // 接触直後は打ち出し角度、最初の接地後は実際の着地点角度を保存する
        float m_battedBallSprayAngleDegrees = 0.0f;

        // 最初の接地またはフェア地域の壁接触で、FAIR/FOULを最終確定済みならtrueにする
        bool m_isBattedBallFairFoulResolved = false;

        // 最初の接地点が白線より外側だった打球を固定し、その後のバウンドや壁で上書きさせない
        bool m_isBattedBallFoulLocked = false;

        // 角度別フェンスを通過した時のボール中心高さ。判定表示の根拠として保存する
        float m_battedBallFenceCrossingHeightMeters = 0.0f;

        float m_battedBallLandingDistanceMeters = 0.0f;

        // 飛行中に「必要距離かつ高さ3m以上」でフェンスを越えたかを記録する
        bool m_hasClearedHomeRunFence = false;

        BattedBallOutcome m_battedBallOutcome = BattedBallOutcome::None;

        // 守備壁・判定フェンス・停止床から確定した、現在の野球盤打撃結果
        // 着地時のFAIR/FOULとは別に持ち、最初に確定した結果を後のバウンドで上書きしない
        RealBaseballBoardResult m_realBaseballBoardResult = RealBaseballBoardResult::None;

        // リプレイで野球盤結果を衝突／停止より前から表示しないため、結果確定時刻を保存する
        float m_replayBoardResultTimeSeconds = -1.0f;

        // 現在の1球をB/S/O・走者・得点へ反映済みならtrue
        // フェンス衝突後にさらに地面へ止まっても、走者が2回進むことを防ぐ
        bool m_hasProcessedCurrentPitchForGameState = false;

        int m_score = 0;
        static constexpr int MATCH_PITCH_LIMIT = 10;
        int m_matchPitchNumber = 0;
        struct CompletedPitch
        {
            std::string pitch;
            std::string result;
            int points;
        };
        std::vector<CompletedPitch> m_completedPitchHistory;
        bool m_showMatchResults = false;
        void DrawMatchResults() const;
        void UpdateMatchResults();
        void RestartMatch(bool retry);
        void ClearMatchResults();
        bool m_pitchHistoryRecorded = false;
        void RecordCompletedPitchHistory();
        int m_ballCount = 0;
        int m_strikeCount = 0;
        int m_outCount = 0;
        std::array<bool, 3> m_occupiedBases = { false, false, false };

        bool m_isSideChangePending = false;

        // Mキーで切り替えるスローモーション再生フラグ
        // trueの時だけ1フレームで進む物理時間を小さくし、球の軌道と回転を観察しやすくする
        bool m_isSlowMotionEnabled = false;

        // 自動投球開始で毎球セットし、実時間で減らす。Mキーの手動スローとは独立。
        float m_releaseSlowMotionRemainingSeconds = 0.0f;
        // 終了境界をまたぐフレームも、ボールとスイングに同じ平均倍率を使う。
        float m_releaseSlowMotionFrameScale = 1.0f;
        float m_releaseCameraRemainingSeconds = 0.0f;
        bool m_isReleaseCameraActive = false;
        void PreparePitchWheelAngles();
        int m_pitchWheelPlayer = -1;
        std::vector<float> m_pitchWheelAngles;
        std::vector<float> m_pitchWheelHoverAmounts;
        int m_pitchWheelHovered = -1;
        int m_selectedBattingPitch = 0;
        bool m_isBeginnerMode = false;
        bool m_isRealSpeedMode = false;
        bool m_isStrikeout = false;
        static constexpr int LADDER_POINTS_PER_PITCHER = 25;
        static constexpr float LADDER_PITCHER_INTRO_SECONDS = 2.5f;
        float m_ladderPitcherIntroRemaining = 0.f;
        void DrawLadderPitcherIntro() const;
        bool m_isLadder = false;
        std::vector<int> m_ladderPitchers;
        size_t m_ladderStage = 0;
        void BuildLadder();
        void SetLadderPitcher();
        void ContinueLadder();
        bool m_isPractice = false;
        QuizMode m_quizMode = QuizMode::None;
        bool IsQuiz() const { return m_quizMode != QuizMode::None; }
        bool IsZoneQuiz() const { return m_quizMode == QuizMode::StrikeOrBall; }
        static constexpr int ZONE_QUIZ_QUESTION_COUNT = 15;
        static_assert(ZONE_QUIZ_QUESTION_COUNT > 0);
        int QuizLength() const { return IsZoneQuiz() ? ZONE_QUIZ_QUESTION_COUNT : MATCH_PITCH_LIMIT; }
        static constexpr float ZONE_REPLAY_FLIGHT = 1.6f;
        static constexpr float ZONE_REPLAY_HOLD = 1.4f;
        static constexpr float ZONE_REPLAY_SECONDS = ZONE_REPLAY_FLIGHT + ZONE_REPLAY_HOLD;
        bool ShowingZoneReplay() const { return IsZoneQuiz() && m_quizFeedbackSeconds > 0.f && m_quizFeedbackSeconds <= ZONE_REPLAY_SECONDS; }
        float ZoneReplayProgress() const;
        void SetZoneQuizTarget();
        bool m_quizPickedStrike = false;
        int m_quizCorrectCount = 0;
        void RecordQuizAnswer(bool correct);
        bool m_quizPitchShown = false;
        float m_quizFeedbackSeconds = 0.0f;
        bool CanAnswerPitchQuiz() const;
        bool IsNineGridPractice() const { return m_isPractice && !m_isStrikeout && !m_isRealSpeedMode; }
        bool CanChoosePracticePitch() const;
        void DrawPitchChoiceButtons() const;
        // ストラックアウトの赤い十字の移動上限。変更後は再ビルドする。
        // 左右は看板の中心からの距離、上下は地面からの高さ。単位はすべて m。
        static constexpr float STRIKEOUT_AIM_LEFT_METERS = .55f;          // A
        static constexpr float STRIKEOUT_AIM_RIGHT_METERS = .55f;         // D
        static constexpr float STRIKEOUT_AIM_MIN_HEIGHT_METERS = .30f;    // S
        static constexpr float STRIKEOUT_AIM_MAX_HEIGHT_METERS = 2.75f;    // W
        static_assert(STRIKEOUT_AIM_LEFT_METERS >= 0 && STRIKEOUT_AIM_RIGHT_METERS >= 0);
        static_assert(STRIKEOUT_AIM_MIN_HEIGHT_METERS >= 0 &&
            STRIKEOUT_AIM_MIN_HEIGHT_METERS <= STRIKEOUT_AIM_MAX_HEIGHT_METERS);

        // 赤い十字の端から端までの長さ（m）。値を変更して再ビルドする。
        static constexpr float STRIKEOUT_AIM_SIZE_METERS = 0.15f;

        static constexpr float STRIKEOUT_FLASH = .65f;
        static constexpr int STRIKEOUT_PITCH_LIMIT = 15;
        int m_strikeoutPitchPoints = 0;
        unsigned m_strikeoutPanelMask = 0;
        void UpdateStrikeoutBall(float deltaTime);
        std::array<bool, 9> m_strikeoutHit{};
        float m_strikeoutFlashTime = 0;
        void UpdateStrikeout(float deltaTime);
        bool CanStartStrikeoutPitch() const;
        void MoveStrikeoutAim(float horizontalPixels, float verticalPixels);
        void CenterStrikeoutAim();
        void DrawStrikeout() const;
        bool ScoreStrikeoutPanels(unsigned panelMask);
        bool HasClearedStrikeoutBoard() const;
        float m_strikeoutVisualSpinRadiansPerSecond = 0.0f;
        bool m_strikeoutFlightEffectEnded = false;
        bool m_hasRealSpeedAim = false;
        // 1280x720基準で白点から10px以内ならホームラン看板の中心を狙う。
        static constexpr float REAL_SPEED_PERFECT_RADIUS_PIXELS = 10.0f;
        bool UsesAutomaticBattingSelection() const { return m_isBeginnerMode || m_isRealSpeedMode; }
        float m_wheelElapsed = 0.0f;
        float m_wheelClickTime = 0.0f;
        int m_nineGridColumn = 1;
        int m_nineGridRow = 1;
        enum class NineGridChoice { Undecided, Swing, Take };
        NineGridChoice m_nineGridChoice = NineGridChoice::Undecided;
        float m_autoSwingContactTimeSeconds = 0.0f;
        Vector3 m_nineGridStraightArrival = {};
        Vector3 m_nineGridActualArrival = {};
        bool m_isNineGridStraightPitch = false;

        // RK4で更新しているRockの現在位置と現在速度
        PhysicsState m_rockState = {};

        // マグヌス効果、重力、空気抵抗をまとめたRock用物理パラメータ
        MagnusPhysicsParameters m_rockParameters = {};
        // 反発後も同じ軸で縫い目を回せるよう、リリース時の角速度を保存する。
        Vector3 m_pitchAngularVelocityAtRelease = {};

        // 初期モデル姿勢からリリース時の軸まわりに回った累積角。
        Vector3 m_previousPitchPosition{};
        float m_previousPitchSpin = 0.f;
        float m_pitchRenderStep = 0.f;
        Camera m_previousZoomCamera;
        bool m_interpolateZoomCamera = false;
        void CapturePitchRenderPose(float deltaTime);
        float PitchRenderFraction() const;
        Vector3 GetRenderedPitchPosition() const;
        float m_rockSpinVisualAngleRadians = 0.0f;

        // RK4で事前計算した予測軌道。Scene上に線として描いて動きのリアルさを確認する
        std::vector<TrajectoryPoint> m_rockTrajectory;

        // 入力、モード切替、追従補間をSceneから分離したカメラController
        PitchCameraController m_cameraController;
        enum class ManualCameraView { Original, Pitcher, AboveRelease, Catcher };
        ManualCameraView m_manualCameraView = ManualCameraView::Original;
        Camera m_cameraBeforeManualView;
        Vector3 m_manualCatcherCameraOffset{};
        Vector3 m_manualPitcherCameraOffset{};
        bool IsManualRearView() const { return !m_pitchingMachineVisible && m_manualCameraView == ManualCameraView::Pitcher; }

        // 選手の投球腕に合わせて、リリース位置と変化の横方向を決める。
        PitcherThrowHand m_pitcherThrowHand = PitcherThrowHand::Right;

    };
}
