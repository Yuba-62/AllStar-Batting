#pragma once

#include <cstddef>
#include <random>

namespace PitchCatalog
{
    constexpr float DEFAULT_RELEASE_HEIGHT_METERS = 1.92f;
    constexpr float DEFAULT_RELEASE_SIDE_OFFSET_METERS = 0.60f;

    // 投球物理とデバッグ表示で使う、球種固有の調整値
    // 初速と終速を隣に置き、回転効率と終速を取り違えにくい並びにする
    struct BallPhysicsParameters
    {
        float initialSpeedKmh = 0.0f;  // リリース直後の初速
        float finalSpeedKmh = 0.0f;  // 捕手位置の目標終速。0以下なら物理計算に任せる
        float spinRateRpm = 0.0f;  // 1分あたりの総回転数
        float spinAxisDegrees = 0.0f;  // 0度=左変化、90度=落下、270度=上向き変化の基準
        float spinEfficiency = 1.0f;  // 総回転のうちマグヌス効果へ使われる割合
        float dragCoefficient = 0.0f;  // 空気抵抗係数Cdへ加える球種別の微調整値
        float horizontalBreakPixels = 0.0f;  // 2Dデバッグ表示用の横変化量
        float verticalBreakPixels = 0.0f;  // 2Dデバッグ表示用の縦変化量
        float gravityPixelsPerSecondSq = 980.0f;  // 2Dデバッグ表示用の重力値
    };

    struct PitchSetting
    {
        const char* name = "";  // 物理判定用の球種ID。HUDでは対応する日本語名へ変換して表示する
        BallPhysicsParameters physics = {};
        float r = 1.0f;  // UIと軌道線の赤成分
        float g = 1.0f;  // UIと軌道線の緑成分
        float b = 1.0f;  // UIと軌道線の青成分
        float releaseHeightMeters = DEFAULT_RELEASE_HEIGHT_METERS;
        float releaseSideOffsetMeters = DEFAULT_RELEASE_SIDE_OFFSET_METERS;
    };

    enum class PitcherThrowHand
    {
        Right,
        Left,
    };

    struct PlayerPitchProfile
    {
        const char* name = "";
        PitcherThrowHand throwHand = PitcherThrowHand::Right;
        const PitchSetting* pitches = nullptr;
        std::size_t pitchCount = 0;
        const float* pitchWeights = nullptr;
        // 全球種で共通の出所。球種別の値は初期設定と共通射出口の範囲計算に使う。
        float releaseHeightMeters = DEFAULT_RELEASE_HEIGHT_METERS;
        float releaseSideOffsetMeters = DEFAULT_RELEASE_SIDE_OFFSET_METERS;
    };

    // 登録済み投手を取得する。indexは投手数で循環させるため、安全に次/前の投手を選べ
    const PlayerPitchProfile& GetPlayerProfile(std::size_t index) noexcept;
    const PlayerPitchProfile& GetOhtaniProfile() noexcept;
    std::size_t GetPlayerProfileCount() noexcept;

    // 各画面で共通の日本語表示名。物理計算用の英字IDは変更しない。
    const char* GetJapanesePlayerName(const char* playerName);

    std::size_t SelectWeightedPitchIndex(const PlayerPitchProfile& profile, std::mt19937& randomEngine);
}

