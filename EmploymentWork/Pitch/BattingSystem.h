#pragma once

#include "Core/Vector3.h"

namespace PitchScenes
{
    // NineGridは9枠の位置選択と自動タイミング。手動・旧方式は既存の判定を保持する。
    enum class BattingControlMode
    {
        MeetCursor,
        TimingOnly,
        NineGrid,
    };

    enum class BattedBallOutcome
    {
        None,
        Fair,
        Foul,
        HomeRun,
    };

    // フェアゾーンと外野フェンスの共通ルール
    // 接触判定、飛行中のフェンス判定、着地時の大表示が同じ数値を参照できるよう一か所へまとめる
    class BattedBallJudge final
    {
    public:
        static constexpr float FAIR_HALF_ANGLE_DEGREES = 45.0f;
        static constexpr float WING_FENCE_DISTANCE_METERS = 99.058f;
        static constexpr float CENTER_FENCE_DISTANCE_METERS = 121.918f;
        static constexpr float FENCE_HEIGHT_METERS = 3.0f;

        // Statcastで追跡された実試合の上限を、異常軌道を防ぐ打球エンベロープとして使う
        // 高さ193ft、飛距離505ftをメートルへ変換した値
        static constexpr float MAX_RECORDED_BATTED_BALL_HEIGHT_METERS = 193.0f * 0.3048f;
        static constexpr float MAX_RECORDED_HOME_RUN_DISTANCE_METERS = 505.0f * 0.3048f;

        // -45度～45度を両端を含めてフェアとする
        static bool IsFairAngle(float sprayAngleDegrees) noexcept;

        // センター0度で121.918m、両翼±45度で99.058mになるフェンス距離を線形補間する
        static float GetFenceDistanceMeters(float sprayAngleDegrees) noexcept;

        // フェア方向で、必要飛距離と高さ3mの両方を満たしたかを返す
        static bool IsHomeRunAtFence(
            float sprayAngleDegrees,
            float horizontalDistanceMeters,
            float heightMeters) noexcept;

        // 着地時に、記録済みのフェンス越えを優先して最終判定へ変換する
        static BattedBallOutcome JudgeLanding(
            float sprayAngleDegrees,
            bool clearedHomeRunFence) noexcept;

        static const char* GetOutcomeLabel(BattedBallOutcome outcome) noexcept;
    };

    // 投球側の状態とは分けて持つことで、将来ストライク数や打席結果を追加しやすくする
    enum class BattingResult
    {
        Ready,
        Swinging,
        Fair,
        Foul,
        SwingAndMiss,
        TakenStrike,
        TakenBall,
    };

    struct BattingContactResult
    {
        bool madeContact = false;
        bool isFoul = false;
        float segmentRatio = 0.0f;
        Vector3 contactPosition = {};
        Vector3 outgoingVelocity = {};

        // 円柱状のバットへ当たった位置から作った、打球の回転軸と回転速度
        // 方向が回転軸、長さがrad/sなので、物理軌道とボールモデルの回転へ同じ値を使える
        Vector3 outgoingAngularVelocity = {};

        float spinEfficiency = 1.0f;
        float exitSpeedKmh = 0.0f;
        float launchAngleDegrees = 0.0f;
        float sprayAngleDegrees = 0.0f;

        // HUD確認用の総回転数と回転軸角度。軸角度0度を純粋なバックスピンとする
        float spinRateRpm = 0.0f;
        float spinAxisDegrees = 0.0f;

        float timingOffset = 0.0f;
        float contactQuality = 0.0f;
    };

    // ボール物理や3Dモデルは所有せず、入力、スイング時間、接触判定、結果だけを担当する
    class BattingSystem final
    {
    public:
        // ストライクゾーンと打撃面を設定する
        // 単位はすべてメートルで、投球Sceneと同じ3D座標をそのまま使う
        void Configure(
            float strikeZoneHalfWidth,
            float strikeZoneBottom,
            float strikeZoneTop,
            float contactPlaneZ,
            BattingControlMode controlMode);

        void Reset();

        void BeginPitch();

        void UpdateInput(float deltaTime, bool canStartSwing, bool keyboardAim = true);

        // スイングアニメーションとヒットストップの時間を進める
        // simulationDeltaTimeはスロー再生の影響を受け、realDeltaTimeはヒットストップ解除だけに使う
        void Update(float simulationDeltaTime, float realDeltaTime);

        // 投球の実際の到達予測に同期する自動スイング。残り秒数は物理時間。
        void UpdateAutomaticSwing(float secondsUntilContact);
        void CancelAutomaticSwing();

        // 1フレーム内のボール移動線分と、選択中の打撃方式を照合して接触時の打球速度・回転を作る
        // 入射角速度も受け取り、バットとの歯車効果で投球回転を打球の回転軸へ引き継ぐ
        BattingContactResult TryHitBall(
            const Vector3& previousBallPosition,
            const Vector3& currentBallPosition,
            float ballRadius,
            bool rightHandedBatter,
            const Vector3& incomingAngularVelocity,
            // タイミング打撃では手前の打点ではなく、実際のゾーン面を通る位置でボール球を除外する
            const Vector3& strikeZoneCrossingPosition);

        void RegisterPlateCrossing(
            const Vector3& previousBallPosition,
            const Vector3& currentBallPosition,
            float ballRadius,
            // 見逃し結果も打撃可否と同じゾーン通過位置を使い、表示と判定を一致させる
            const Vector3& strikeZoneCrossingPosition);

        // ボール外周がストライクゾーンの上下左右いずれかへ触れているかを共通判定する
        bool IsBallInsideStrikeZone(
            const Vector3& strikeZonePosition,
            float ballRadius) const noexcept;

        Vector3 GetAimPosition() const noexcept;

        // 現在の打撃方式で表示・判定に使うミートカーソルの半幅と半高さを返す。
        // 3D表示・ワイプ表示・一打席ごとの配置範囲が同じ実寸を参照するために使う。
        Vector3 GetAimHalfExtents() const noexcept;

        // タイミング打撃でSceneが一打席ごとのミート位置を決めるための設定口。
        // 渡された中心は必ずストライクゾーン内へ収め、表示と打撃計算が同じ位置を参照する。
        void SetAimPosition(float aimX, float aimY) noexcept;

        float GetSwingProgress() const noexcept;
        bool IsHitStopActive() const noexcept;
        BattingResult GetResult() const noexcept;
        const char* GetResultLabel() const noexcept;
        const char* GetTimingLabel() const noexcept;
        float GetExitSpeedKmh() const noexcept;
        float GetLaunchAngleDegrees() const noexcept;
        float GetContactQuality() const noexcept;

        // 接触位置から求めた打球の総回転数と、バックスピン軸からの傾きを返す
        float GetSpinRateRpm() const noexcept;
        float GetSpinAxisDegrees() const noexcept;

        // Scene側の実測上限予測で初速を補正した時、HUDの速度・角度も実際の飛球と一致させる
        void OverrideLastContactBallistics(float exitSpeedKmh, float launchAngleDegrees) noexcept;

        // 接触直後の仮判定を、白線を含む実際の着地点またはフェア地域の壁接触で最終確定する
        void FinalizeLastContactFairFoul(bool isFoul) noexcept;

        BattingControlMode GetControlMode() const noexcept;
        bool UsesMeetCursor() const noexcept;
        const char* GetControlModeLabel() const noexcept;

    private:
        void StoreContactResult(const BattingContactResult& contact);

        // 0～1の範囲へ制限する。打球品質や補間率の安全な計算に使う
        static float Saturate(float value);

        // 2点を結ぶ線分上で、指定点に最も近い位置とその補間率を返す
        static Vector3 GetClosestPointOnSegment(
            const Vector3& segmentStart,
            const Vector3& segmentEnd,
            const Vector3& point,
            float& outSegmentRatio);

        float m_strikeZoneHalfWidth = 0.216f;
        float m_strikeZoneBottom = 0.45f;
        float m_strikeZoneTop = 1.05f;
        float m_contactPlaneZ = 16.29f;

        // Scene生成時に決めた打撃方式。1プレイ中は変更せず、判定と表示の両方で共有する
        BattingControlMode m_controlMode = BattingControlMode::MeetCursor;

        float m_aimX = 0.0f;
        float m_aimY = 0.75f;

        float m_swingTimerSeconds = 0.0f;
        float m_hitStopRemainingSeconds = 0.0f;
        bool m_isSwinging = false;
        bool m_swingUsedThisPitch = false;

        BattingResult m_result = BattingResult::Ready;
        float m_lastExitSpeedKmh = 0.0f;
        float m_lastLaunchAngleDegrees = 0.0f;
        float m_lastSprayAngleDegrees = 0.0f;
        float m_lastTimingOffset = 0.0f;
        float m_lastContactQuality = 0.0f;
        float m_lastSpinRateRpm = 0.0f;
        float m_lastSpinAxisDegrees = 0.0f;
    };
}
