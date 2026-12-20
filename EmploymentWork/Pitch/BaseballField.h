#pragma once

#include <array>

#include "Core/Vector3.h"
#include "Pitch/FacilityCloth.h"

namespace PitchScenes
{
    class PitchAssetCache;
    // 1 Scene Unit = 1mとして使う、野球場の実寸値
    struct BaseballFieldDimensions final
    {
        static constexpr float BASE_PATH_METERS = 27.432f;
        static constexpr float HOME_TO_SECOND_BASE_METERS = 38.795f;
        static constexpr float HOME_TO_PITCHING_RUBBER_METERS = 18.44f;

        static constexpr float INFIELD_GRASS_ARC_RADIUS_METERS = 28.956f;
        static constexpr float HOME_PLATE_DIRT_RADIUS_METERS = 7.925f;
        static constexpr float PITCHER_MOUND_RADIUS_METERS = 2.743f;
        static constexpr float PITCHER_MOUND_HEIGHT_METERS = 0.254f;

        static constexpr float BASE_SIZE_METERS = 0.381f;
        static constexpr float BASE_THICKNESS_METERS = 0.10f;
        static constexpr float FOUL_LINE_WIDTH_METERS = 0.076f;

        static constexpr float BATTER_BOX_LENGTH_METERS = 1.828f;
        static constexpr float BATTER_BOX_WIDTH_METERS = 1.219f;
        static constexpr float CATCHER_BOX_LENGTH_METERS = 2.438f;
        static constexpr float CATCHER_BOX_WIDTH_METERS = 1.092f;
    };

    // FAIR/FOUL/HOME RUNの飛球判定とは分け、走者を何個進めるかとアウト数の計算に使う
    enum class RealBaseballBoardResult
    {
        None,
        Out,
        Single,
        Double,
        Triple,
        HomeRun,
    };

    struct RealBaseballBoardDefenderWall
    {
        float centerX = 0.0f;
        float centerForward = 0.0f;
        float width = 0.0f;
        float depth = 0.0f;
        float height = 0.0f;
        float rotationRadians = 0.0f;
    };

    struct RealBaseballBoardFloorZone
    {
        float centerX = 0.0f;
        float centerForward = 0.0f;
        float width = 0.0f;
        float depth = 0.0f;
        RealBaseballBoardResult result = RealBaseballBoardResult::None;
    };

    // 描画・壁当たり判定・停止位置判定で、同じリアル野球盤配置を共有するルール集
    class RealBaseballBoardRules final
    {
    public:
        // 外野フェンスの描画枚数です。描画と衝突結果の区画番号を同じ値から計算します。
        static constexpr int FENCE_SEGMENT_COUNT = 32;

        static const std::array<RealBaseballBoardDefenderWall, 7>& GetDefenderWalls() noexcept;

        static const std::array<RealBaseballBoardFloorZone, 7>& GetFloorZones() noexcept;

        // 外野フェンスの角度から、中央／左右のアウト、左右中間の三塁打、両翼の二塁打を返す
        static RealBaseballBoardResult GetFencePanelResult(float sprayAngleDegrees) noexcept;

        // 本塁から伸びる白線の実際の太さとボール半径を含め、最初の接地点がフェアかを返す
        // 白線はフェア地域に含まれるため、球体の接地面が線へ触れていればフェアとして扱う
        static bool IsBallFairAtGround(
            const Vector3& worldPosition,
            float homePlatePointZ,
            float ballRadius) noexcept;

        static RealBaseballBoardResult GetStoppedBallResult(
            const Vector3& worldPosition,
            float homePlatePointZ,
            float ballRadius) noexcept;

        static const char* GetResultLabel(RealBaseballBoardResult result) noexcept;
    };

    struct BattingCenterActivity
    {
        BattingCenterActivity();
        std::vector<FacilityCloth> nets;
        void HitNet(Vector3 local, Vector3 normal, Vector3 velocity);
        Vector3 ClothBallOffset(Vector3 local) const;
        static constexpr size_t MAX_GROUND_BALLS = 100;
        double elapsed = 0.0;
        std::array<Vector3, MAX_GROUND_BALLS> groundBalls{};
        size_t count = 0, next = 0;
        // 現在の一球は本体モデルやリプレイが描く。次球から静止球として表示する。
        size_t currentPlayerBall = MAX_GROUND_BALLS;
        void StoreGroundBall(Vector3 localPosition, bool player = false);
    };

    class BaseballFieldRenderer final
    {
    public:
        static void Draw(float homePlatePointZ, bool shadowPass = false, int flashIndex = -1,
            const BattingCenterActivity* activity = nullptr);
        static void DrawNets(float homePlatePointZ, const BattingCenterActivity& activity);
        static void DrawNeighborBays(float homePlatePointZ, const BattingCenterActivity& activity, PitchAssetCache& assets);
        static void UpdateNeighborBays(BattingCenterActivity& activity, float deltaTime, bool soundEnabled = true);
    };
}
