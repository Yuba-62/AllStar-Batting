#include "Pitch/BaseballField.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include <string>

#include "Pitch/BattingSystem.h"
#include "Pitch/BattingCenter.h"
#include "Pitch/PitchAssetCache.h"
#include "Pitch/StrikeoutAudio.h"
#include "Rendering/Renderer.h"

namespace PitchScenes
{
namespace
{
    constexpr float PI = 3.1415926535f;
    constexpr float DEGREES_TO_RADIANS = PI / 180.0f;
    constexpr float INVERSE_SQRT_TWO = 0.7071067812f;

    struct FieldColor
    {
        float r;
        float g;
        float b;
        float a;
    };

    constexpr FieldColor GRASS_DARK = { 0.105f, 0.265f, 0.155f, 1.0f };
    constexpr FieldColor GRASS_LIGHT = { 0.145f, 0.335f, 0.185f, 1.0f };
    constexpr FieldColor INFIELD_DIRT = { 0.55f, 0.34f, 0.17f, 1.0f };
    constexpr FieldColor HOME_DIRT = { 0.60f, 0.39f, 0.21f, 1.0f };
    constexpr FieldColor MOUND_DIRT = { 0.58f, 0.37f, 0.19f, 1.0f };
    constexpr FieldColor CHALK_WHITE = { 0.96f, 0.96f, 0.91f, 1.0f };
    constexpr FieldColor BASE_SIDE = { 0.72f, 0.72f, 0.68f, 1.0f };
    constexpr FieldColor FENCE_GREEN_A = { 0.025f, 0.18f, 0.075f, 1.0f };
    constexpr FieldColor FENCE_GREEN_B = { 0.035f, 0.22f, 0.095f, 1.0f };
    constexpr FieldColor FOUL_POLE_YELLOW = { 0.98f, 0.78f, 0.06f, 1.0f };

    constexpr FieldColor BOARD_OUT_RED = { 0.56f, 0.14f, 0.12f, 1.0f };
    constexpr FieldColor BOARD_HIT_GREEN = { 0.12f, 0.46f, 0.31f, 1.0f };
    constexpr FieldColor BOARD_DOUBLE_GOLD = { 0.80f, 0.53f, 0.15f, 1.0f };
    constexpr FieldColor BOARD_TRIPLE_BLUE = { 0.15f, 0.33f, 0.58f, 1.0f };

    constexpr std::array<RealBaseballBoardDefenderWall, 7> BOARD_DEFENDER_WALLS = {
        RealBaseballBoardDefenderWall{ +15.5f, 22.0f, 3.2f, 0.42f, 2.25f, -0.614f },  // 一塁手
        RealBaseballBoardDefenderWall{  +5.8f, 31.0f, 3.0f, 0.42f, 2.25f, -0.185f },  // 二塁手
        RealBaseballBoardDefenderWall{  -6.5f, 30.0f, 3.0f, 0.42f, 2.25f, +0.213f },  // 遊撃手
        RealBaseballBoardDefenderWall{ -15.5f, 22.0f, 3.2f, 0.42f, 2.25f, +0.614f },  // 三塁手
        RealBaseballBoardDefenderWall{ +28.0f, 60.0f, 5.2f, 0.50f, 2.80f, -0.437f },  // 右翼手
        RealBaseballBoardDefenderWall{   0.0f, 74.0f, 5.5f, 0.50f, 2.80f,  0.000f },  // 中堅手
        RealBaseballBoardDefenderWall{ -28.0f, 60.0f, 5.2f, 0.50f, 2.80f, +0.437f },  // 左翼手
    };

    constexpr std::array<RealBaseballBoardFloorZone, 7> BOARD_FLOOR_ZONES = {
        RealBaseballBoardFloorZone{ -18.0f, 44.0f, 14.0f, 10.0f, RealBaseballBoardResult::Single },
        RealBaseballBoardFloorZone{   0.0f, 44.0f, 14.0f, 10.0f, RealBaseballBoardResult::Single },
        RealBaseballBoardFloorZone{ +18.0f, 44.0f, 14.0f, 10.0f, RealBaseballBoardResult::Single },
        RealBaseballBoardFloorZone{ -26.0f, 63.0f, 14.0f, 11.0f, RealBaseballBoardResult::Double },
        RealBaseballBoardFloorZone{ +26.0f, 63.0f, 14.0f, 11.0f, RealBaseballBoardResult::Double },
        RealBaseballBoardFloorZone{ -12.0f, 80.0f, 12.0f, 10.0f, RealBaseballBoardResult::Triple },
        RealBaseballBoardFloorZone{ +12.0f, 80.0f, 12.0f, 10.0f, RealBaseballBoardResult::Triple },
    };

    // 野球盤の判定結果を、床マットと外野フェンスで使う頂点色へ変換する
    FieldColor GetBoardResultColor(RealBaseballBoardResult result)
    {
        switch (result)
        {
        case RealBaseballBoardResult::Out:    return BOARD_OUT_RED;
        case RealBaseballBoardResult::Single: return BOARD_HIT_GREEN;
        case RealBaseballBoardResult::Double: return BOARD_DOUBLE_GOLD;
        case RealBaseballBoardResult::Triple: return BOARD_TRIPLE_BLUE;
        case RealBaseballBoardResult::HomeRun:
        case RealBaseballBoardResult::None:
        default:                              return FENCE_GREEN_A;
        }
    }

    struct LocalFieldPoint
    {
        float x;
        float forward;
    };

    Vector3 ToWorld(float x, float y, float forward)
    {
        return { x, y, -forward };
    }

    Renderer::MeshVertex MakeVertex(const Vector3& position, const FieldColor& color)
    {
        Renderer::MeshVertex vertex = {};
        vertex.position = position;
        vertex.r = color.r;
        vertex.g = color.g;
        vertex.b = color.b;
        vertex.a = color.a;
        return vertex;
    }

    void AddTriangle(
        std::vector<Renderer::MeshVertex>& mesh,
        const Vector3& a,
        const Vector3& b,
        const Vector3& c,
        const FieldColor& color)
    {
        mesh.push_back(MakeVertex(a, color));
        mesh.push_back(MakeVertex(b, color));
        mesh.push_back(MakeVertex(c, color));
    }

    void AddQuad(
        std::vector<Renderer::MeshVertex>& mesh,
        const Vector3& a,
        const Vector3& b,
        const Vector3& c,
        const Vector3& d,
        const FieldColor& color)
    {
        AddTriangle(mesh, a, b, c, color);
        AddTriangle(mesh, a, c, d, color);
    }

    void AddDisk(
        std::vector<Renderer::MeshVertex>& mesh,
        float centerX,
        float centerForward,
        float y,
        float radius,
        int segments,
        const FieldColor& color)
    {
        const Vector3 center = ToWorld(centerX, y, centerForward);
        for (int i = 0; i < segments; ++i)
        {
            const float angle0 = 2.0f * PI * static_cast<float>(i) / static_cast<float>(segments);
            const float angle1 = 2.0f * PI * static_cast<float>(i + 1) / static_cast<float>(segments);
            const Vector3 edge0 = ToWorld(
                centerX + std::sin(angle0) * radius,
                y,
                centerForward + std::cos(angle0) * radius);
            const Vector3 edge1 = ToWorld(
                centerX + std::sin(angle1) * radius,
                y,
                centerForward + std::cos(angle1) * radius);
            AddTriangle(mesh, center, edge0, edge1, color);
        }
    }

    void AddStrip(
        std::vector<Renderer::MeshVertex>& mesh,
        const LocalFieldPoint& start,
        const LocalFieldPoint& end,
        float width,
        float y,
        const FieldColor& color)
    {
        const float dx = end.x - start.x;
        const float dForward = end.forward - start.forward;
        const float length = std::sqrt(dx * dx + dForward * dForward);
        if (length <= 0.0001f)
        {
            return;
        }

        const float halfWidth = width * 0.5f;
        const float perpendicularX = -dForward / length * halfWidth;
        const float perpendicularForward = dx / length * halfWidth;
        AddQuad(
            mesh,
            ToWorld(start.x + perpendicularX, y, start.forward + perpendicularForward),
            ToWorld(end.x + perpendicularX, y, end.forward + perpendicularForward),
            ToWorld(end.x - perpendicularX, y, end.forward - perpendicularForward),
            ToWorld(start.x - perpendicularX, y, start.forward - perpendicularForward),
            color);
    }

    void AddRectangleOutline(
        std::vector<Renderer::MeshVertex>& mesh,
        float centerX,
        float centerForward,
        float width,
        float length,
        float lineWidth,
        float y,
        const FieldColor& color)
    {
        const float left = centerX - width * 0.5f;
        const float right = centerX + width * 0.5f;
        const float nearForward = centerForward - length * 0.5f;
        const float farForward = centerForward + length * 0.5f;
        AddStrip(mesh, { left, nearForward }, { right, nearForward }, lineWidth, y, color);
        AddStrip(mesh, { right, nearForward }, { right, farForward }, lineWidth, y, color);
        AddStrip(mesh, { right, farForward }, { left, farForward }, lineWidth, y, color);
        AddStrip(mesh, { left, farForward }, { left, nearForward }, lineWidth, y, color);
    }

    void AddRectangularPrism(
        std::vector<Renderer::MeshVertex>& mesh,
        float centerX,
        float centerForward,
        float width,
        float depth,
        float rotationRadians,
        float bottomY,
        float topY,
        const FieldColor& topColor,
        const FieldColor& sideColor)
    {
        const float cosine = std::cos(rotationRadians);
        const float sine = std::sin(rotationRadians);
        const float halfWidth = width * 0.5f;
        const float halfDepth = depth * 0.5f;

        const auto localCorner = [&](float across, float along) -> LocalFieldPoint
        {
            return {
                centerX + across * cosine - along * sine,
                centerForward + across * sine + along * cosine,
            };
        };

        const std::array<LocalFieldPoint, 4> corners = {
            localCorner(-halfWidth, -halfDepth),
            localCorner(+halfWidth, -halfDepth),
            localCorner(+halfWidth, +halfDepth),
            localCorner(-halfWidth, +halfDepth),
        };

        const Vector3 top0 = ToWorld(corners[0].x, topY, corners[0].forward);
        const Vector3 top1 = ToWorld(corners[1].x, topY, corners[1].forward);
        const Vector3 top2 = ToWorld(corners[2].x, topY, corners[2].forward);
        const Vector3 top3 = ToWorld(corners[3].x, topY, corners[3].forward);
        AddQuad(mesh, top0, top1, top2, top3, topColor);

        for (size_t i = 0; i < corners.size(); ++i)
        {
            const size_t next = (i + 1) % corners.size();
            const Vector3 bottom0 = ToWorld(corners[i].x, bottomY, corners[i].forward);
            const Vector3 bottom1 = ToWorld(corners[next].x, bottomY, corners[next].forward);
            const Vector3 sideTop1 = ToWorld(corners[next].x, topY, corners[next].forward);
            const Vector3 sideTop0 = ToWorld(corners[i].x, topY, corners[i].forward);
            AddQuad(mesh, bottom0, bottom1, sideTop1, sideTop0, sideColor);
        }
    }

    void AddHomePlate(std::vector<Renderer::MeshVertex>& mesh)
    {
        constexpr float HOME_PLATE_WIDTH_METERS = 0.432f;
        constexpr float HOME_PLATE_DEPTH_METERS = 0.432f;
        constexpr float PLATE_BOTTOM_Y = 0.012f;
        constexpr float PLATE_TOP_Y = 0.052f;

        // 尖った角を(0,0)とし、17インチの直線側を投手方向へ向けた公式形状
        const std::array<LocalFieldPoint, 5> corners = {
            LocalFieldPoint{ 0.0f, 0.0f },
            LocalFieldPoint{ -HOME_PLATE_WIDTH_METERS * 0.5f, HOME_PLATE_DEPTH_METERS * 0.5f },
            LocalFieldPoint{ -HOME_PLATE_WIDTH_METERS * 0.5f, HOME_PLATE_DEPTH_METERS },
            LocalFieldPoint{ +HOME_PLATE_WIDTH_METERS * 0.5f, HOME_PLATE_DEPTH_METERS },
            LocalFieldPoint{ +HOME_PLATE_WIDTH_METERS * 0.5f, HOME_PLATE_DEPTH_METERS * 0.5f },
        };

        const Vector3 topCenter = ToWorld(0.0f, PLATE_TOP_Y, HOME_PLATE_DEPTH_METERS * 0.5f);
        for (size_t i = 0; i < corners.size(); ++i)
        {
            const size_t next = (i + 1) % corners.size();
            AddTriangle(
                mesh,
                topCenter,
                ToWorld(corners[i].x, PLATE_TOP_Y, corners[i].forward),
                ToWorld(corners[next].x, PLATE_TOP_Y, corners[next].forward),
                CHALK_WHITE);

            AddQuad(
                mesh,
                ToWorld(corners[i].x, PLATE_BOTTOM_Y, corners[i].forward),
                ToWorld(corners[next].x, PLATE_BOTTOM_Y, corners[next].forward),
                ToWorld(corners[next].x, PLATE_TOP_Y, corners[next].forward),
                ToWorld(corners[i].x, PLATE_TOP_Y, corners[i].forward),
                BASE_SIDE);
        }
    }

    void AddInfieldDirt(std::vector<Renderer::MeshVertex>& mesh)
    {
        constexpr int ARC_SEGMENTS = 28;
        const float moundDistance = BaseballFieldDimensions::HOME_TO_PITCHING_RUBBER_METERS;
        const float radius = BaseballFieldDimensions::INFIELD_GRASS_ARC_RADIUS_METERS;

        // 95ft円と±45度のファウルラインが交わる位置を求める
        // その交点からセンター側だけの円弧を使うため、中央の境目は18.44+28.956=47.396mになる
        const float discriminant = (std::max)(
            4.0f * radius * radius - 2.0f * moundDistance * moundDistance,
            0.0f);
        const float intersectionRayDistance =
            (std::sqrt(2.0f) * moundDistance + std::sqrt(discriminant)) * 0.5f;
        const float intersectionX = intersectionRayDistance * INVERSE_SQRT_TWO;
        const float halfArcRadians = std::asin(std::clamp(intersectionX / radius, 0.0f, 1.0f));

        const Vector3 home = ToWorld(0.0f, -0.018f, 0.0f);
        for (int i = 0; i < ARC_SEGMENTS; ++i)
        {
            const float t0 = static_cast<float>(i) / static_cast<float>(ARC_SEGMENTS);
            const float t1 = static_cast<float>(i + 1) / static_cast<float>(ARC_SEGMENTS);
            const float angle0 = -halfArcRadians + 2.0f * halfArcRadians * t0;
            const float angle1 = -halfArcRadians + 2.0f * halfArcRadians * t1;
            const Vector3 arc0 = ToWorld(
                std::sin(angle0) * radius,
                -0.018f,
                moundDistance + std::cos(angle0) * radius);
            const Vector3 arc1 = ToWorld(
                std::sin(angle1) * radius,
                -0.018f,
                moundDistance + std::cos(angle1) * radius);
            AddTriangle(mesh, home, arc0, arc1, INFIELD_DIRT);
        }
    }

    void AddPitcherMound(std::vector<Renderer::MeshVertex>& mesh)
    {
        constexpr int MOUND_SEGMENTS = 24;
        constexpr float TOP_RADIUS_METERS = 0.90f;
        const float centerForward = BaseballFieldDimensions::HOME_TO_PITCHING_RUBBER_METERS;
        const float bottomRadius = BaseballFieldDimensions::PITCHER_MOUND_RADIUS_METERS;
        const float topY = BaseballFieldDimensions::PITCHER_MOUND_HEIGHT_METERS;

        // 9ft半径の裾から高さ10インチへ上がる、低ポリゴンの円すい台としてマウンドを表現する
        for (int i = 0; i < MOUND_SEGMENTS; ++i)
        {
            const float angle0 = 2.0f * PI * static_cast<float>(i) / static_cast<float>(MOUND_SEGMENTS);
            const float angle1 = 2.0f * PI * static_cast<float>(i + 1) / static_cast<float>(MOUND_SEGMENTS);
            const Vector3 bottom0 = ToWorld(
                std::sin(angle0) * bottomRadius,
                -0.005f,
                centerForward + std::cos(angle0) * bottomRadius);
            const Vector3 bottom1 = ToWorld(
                std::sin(angle1) * bottomRadius,
                -0.005f,
                centerForward + std::cos(angle1) * bottomRadius);
            const Vector3 top1 = ToWorld(
                std::sin(angle1) * TOP_RADIUS_METERS,
                topY,
                centerForward + std::cos(angle1) * TOP_RADIUS_METERS);
            const Vector3 top0 = ToWorld(
                std::sin(angle0) * TOP_RADIUS_METERS,
                topY,
                centerForward + std::cos(angle0) * TOP_RADIUS_METERS);
            AddQuad(mesh, bottom0, bottom1, top1, top0, MOUND_DIRT);
        }
        AddDisk(mesh, 0.0f, centerForward, topY, TOP_RADIUS_METERS, MOUND_SEGMENTS, MOUND_DIRT);

        // 投手板は24インチ×6インチ。距離基準点と同じマウンド中心へ置く
        AddRectangularPrism(
            mesh,
            0.0f,
            centerForward,
            0.6096f,
            0.1524f,
            0.0f,
            topY,
            topY + 0.025f,
            CHALK_WHITE,
            BASE_SIDE);
    }

    void AddBases(std::vector<Renderer::MeshVertex>& mesh)
    {
        const float firstThirdAxis = BaseballFieldDimensions::BASE_PATH_METERS * INVERSE_SQRT_TWO;
        constexpr float BASE_ROTATION_RADIANS = PI * 0.25f;

        // ユーザー指定の15インチベースを、各塁間と平行になる45度向きで配置する
        const std::array<LocalFieldPoint, 3> baseCenters = {
            LocalFieldPoint{ +firstThirdAxis, firstThirdAxis },
            LocalFieldPoint{ 0.0f, BaseballFieldDimensions::HOME_TO_SECOND_BASE_METERS },
            LocalFieldPoint{ -firstThirdAxis, firstThirdAxis },
        };
        for (const LocalFieldPoint& center : baseCenters)
        {
            AddRectangularPrism(
                mesh,
                center.x,
                center.forward,
                BaseballFieldDimensions::BASE_SIZE_METERS,
                BaseballFieldDimensions::BASE_SIZE_METERS,
                BASE_ROTATION_RADIANS,
                0.012f,
                BaseballFieldDimensions::BASE_THICKNESS_METERS,
                CHALK_WHITE,
                BASE_SIDE);
        }
    }

    void AddRealBaseballBoardObjects(std::vector<Renderer::MeshVertex>& mesh)
    {
        // 停止位置で判定する床マットは芝より3.5cmだけ上へ置き、カメラを引いても色面を確認できるようにする
        for (const RealBaseballBoardFloorZone& zone : BOARD_FLOOR_ZONES)
        {
            const FieldColor zoneColor = GetBoardResultColor(zone.result);
            AddRectangularPrism(
                mesh,
                zone.centerX,
                zone.centerForward,
                zone.width,
                zone.depth,
                0.0f,
                0.008f,
                0.035f,
                zoneColor,
                zoneColor);
            AddRectangleOutline(mesh, zone.centerX, zone.centerForward, zone.width, zone.depth,
                0.12f, 0.038f, CHALK_WHITE);
        }

        // 描画と衝突判定はBOARD_DEFENDER_WALLSを共有するため、見えている板と当たり判定がずれない
        for (const RealBaseballBoardDefenderWall& wall : BOARD_DEFENDER_WALLS)
        {
            AddRectangularPrism(
                mesh,
                wall.centerX,
                wall.centerForward,
                wall.width,
                wall.depth,
                wall.rotationRadians,
                0.0f,
                wall.height,
                BOARD_OUT_RED,
                BOARD_OUT_RED);
        }
    }

    void AddBoxesAndFoulLines(std::vector<Renderer::MeshVertex>& mesh)
    {
        constexpr float HOME_PLATE_HALF_WIDTH_METERS = 0.432f * 0.5f;
        constexpr float BOX_TO_PLATE_GAP_METERS = 0.1524f;
        constexpr float HOME_PLATE_CENTER_FORWARD = 0.432f * 0.5f;
        constexpr float LINE_Y = 0.016f;

        const float batterBoxCenterX =
            HOME_PLATE_HALF_WIDTH_METERS +
            BOX_TO_PLATE_GAP_METERS +
            BaseballFieldDimensions::BATTER_BOX_WIDTH_METERS * 0.5f;
        AddRectangleOutline(
            mesh,
            -batterBoxCenterX,
            HOME_PLATE_CENTER_FORWARD,
            BaseballFieldDimensions::BATTER_BOX_WIDTH_METERS,
            BaseballFieldDimensions::BATTER_BOX_LENGTH_METERS,
            BaseballFieldDimensions::FOUL_LINE_WIDTH_METERS,
            LINE_Y,
            CHALK_WHITE);
        AddRectangleOutline(
            mesh,
            +batterBoxCenterX,
            HOME_PLATE_CENTER_FORWARD,
            BaseballFieldDimensions::BATTER_BOX_WIDTH_METERS,
            BaseballFieldDimensions::BATTER_BOX_LENGTH_METERS,
            BaseballFieldDimensions::FOUL_LINE_WIDTH_METERS,
            LINE_Y,
            CHALK_WHITE);

        AddRectangleOutline(
            mesh,
            0.0f,
            -BaseballFieldDimensions::CATCHER_BOX_LENGTH_METERS * 0.5f,
            BaseballFieldDimensions::CATCHER_BOX_WIDTH_METERS,
            BaseballFieldDimensions::CATCHER_BOX_LENGTH_METERS,
            BaseballFieldDimensions::FOUL_LINE_WIDTH_METERS,
            LINE_Y,
            CHALK_WHITE);

        const float wingDistance = BattedBallJudge::WING_FENCE_DISTANCE_METERS;
        const float wingAxis = wingDistance * INVERSE_SQRT_TWO;
        AddStrip(
            mesh,
            { 0.0f, 0.0f },
            { +wingAxis, wingAxis },
            BaseballFieldDimensions::FOUL_LINE_WIDTH_METERS,
            LINE_Y,
            CHALK_WHITE);
        AddStrip(
            mesh,
            { 0.0f, 0.0f },
            { -wingAxis, wingAxis },
            BaseballFieldDimensions::FOUL_LINE_WIDTH_METERS,
            LINE_Y,
            CHALK_WHITE);
    }

    void AddOutfieldAndFence(std::vector<Renderer::MeshVertex>& mesh)
    {
        constexpr int FIELD_SEGMENTS = 40;
        constexpr float FIELD_HALF_ANGLE_DEGREES = 58.0f;
        constexpr float FOUL_TERRITORY_MARGIN_METERS = 10.0f;
        constexpr float GROUND_Y = -0.030f;
        AddDisk(mesh, 0, 45, -0.042f, 210.0f, 80, GRASS_DARK);

        // フェンス外側まで少しだけ芝を伸ばし、画面端から空が見える隙間を防ぐ
        const Vector3 home = ToWorld(0.0f, GROUND_Y, 0.0f);
        for (int i = 0; i < FIELD_SEGMENTS; ++i)
        {
            const float angle0Degrees =
                -FIELD_HALF_ANGLE_DEGREES +
                2.0f * FIELD_HALF_ANGLE_DEGREES * static_cast<float>(i) / static_cast<float>(FIELD_SEGMENTS);
            const float angle1Degrees =
                -FIELD_HALF_ANGLE_DEGREES +
                2.0f * FIELD_HALF_ANGLE_DEGREES * static_cast<float>(i + 1) / static_cast<float>(FIELD_SEGMENTS);
            const float radius0 = BattedBallJudge::GetFenceDistanceMeters(
                std::clamp(angle0Degrees, -45.0f, 45.0f)) + FOUL_TERRITORY_MARGIN_METERS;
            const float radius1 = BattedBallJudge::GetFenceDistanceMeters(
                std::clamp(angle1Degrees, -45.0f, 45.0f)) + FOUL_TERRITORY_MARGIN_METERS;
            const float angle0 = angle0Degrees * DEGREES_TO_RADIANS;
            const float angle1 = angle1Degrees * DEGREES_TO_RADIANS;
            const Vector3 edge0 = ToWorld(
                std::sin(angle0) * radius0,
                GROUND_Y,
                std::cos(angle0) * radius0);
            const Vector3 edge1 = ToWorld(
                std::sin(angle1) * radius1,
                GROUND_Y,
                std::cos(angle1) * radius1);
            // 放射状の細い扇ではなく、奥行きを読める同心の芝刈り模様。
            for (int band = 0; band < 18; ++band)
            {
                const float nearRatio = static_cast<float>(band) / 18.0f;
                const float farRatio = static_cast<float>(band + 1) / 18.0f;
                AddQuad(mesh, home + (edge0 - home) * nearRatio, home + (edge0 - home) * farRatio,
                    home + (edge1 - home) * farRatio, home + (edge1 - home) * nearRatio,
                    band % 2 == 0 ? GRASS_DARK : GRASS_LIGHT);
            }
        }

        constexpr float FENCE_BOTTOM_Y = 0.0f;
        for (int i = 0; i < RealBaseballBoardRules::FENCE_SEGMENT_COUNT; ++i)
        {
            const float angle0Degrees =
                -BattedBallJudge::FAIR_HALF_ANGLE_DEGREES +
                2.0f * BattedBallJudge::FAIR_HALF_ANGLE_DEGREES *
                    static_cast<float>(i) /
                    static_cast<float>(RealBaseballBoardRules::FENCE_SEGMENT_COUNT);
            const float angle1Degrees =
                -BattedBallJudge::FAIR_HALF_ANGLE_DEGREES +
                2.0f * BattedBallJudge::FAIR_HALF_ANGLE_DEGREES *
                    static_cast<float>(i + 1) /
                    static_cast<float>(RealBaseballBoardRules::FENCE_SEGMENT_COUNT);
            const float angle0 = angle0Degrees * DEGREES_TO_RADIANS;
            const float angle1 = angle1Degrees * DEGREES_TO_RADIANS;
            const float radius0 = BattedBallJudge::GetFenceDistanceMeters(angle0Degrees);
            const float radius1 = BattedBallJudge::GetFenceDistanceMeters(angle1Degrees);
            const float x0 = std::sin(angle0) * radius0;
            const float forward0 = std::cos(angle0) * radius0;
            const float x1 = std::sin(angle1) * radius1;
            const float forward1 = std::cos(angle1) * radius1;

            // 高さ3m未満のフェンス面は、中央／左右のアウト、左右中間の三塁打、両翼の二塁打へ色分けする
            // 角度の中央点を判定に使い、物理衝突時のGetFencePanelResultと同じ並びを表示する
            const float middleAngleDegrees = (angle0Degrees + angle1Degrees) * 0.5f;
            const RealBaseballBoardResult fencePanelResult =
                RealBaseballBoardRules::GetFencePanelResult(middleAngleDegrees);
            const FieldColor fencePanelColor = GetBoardResultColor(fencePanelResult);
            AddQuad(
                mesh,
                ToWorld(x0, FENCE_BOTTOM_Y, forward0),
                ToWorld(x1, FENCE_BOTTOM_Y, forward1),
                ToWorld(x1, BattedBallJudge::FENCE_HEIGHT_METERS, forward1),
                ToWorld(x0, BattedBallJudge::FENCE_HEIGHT_METERS, forward0),
                fencePanelColor);
            // 上端の黄白色キャップと支柱が、高さ3mの衝突境界を見せる。
            AddQuad(mesh, ToWorld(x0, 2.90f, forward0), ToWorld(x1, 2.90f, forward1),
                ToWorld(x1, 3.02f, forward1), ToWorld(x0, 3.02f, forward0), CHALK_WHITE);
            AddRectangularPrism(mesh, x0, forward0, 0.14f, 0.18f, 0.0f, 0.0f, 3.02f,
                CHALK_WHITE, FENCE_GREEN_A);

            // フェンスの外に段床と座席列。プレイ領域外の背景なので衝突判定を持たない。
            for (int row = 0; row < 7; ++row)
            {
                const float offset = 5.0f + row * 2.0f;
                const float y = 3.2f + row * 0.85f;
                const Vector3 a = ToWorld(std::sin(angle0) * (radius0 + offset), y, std::cos(angle0) * (radius0 + offset));
                const Vector3 b = ToWorld(std::sin(angle1) * (radius1 + offset), y, std::cos(angle1) * (radius1 + offset));
                const Vector3 c = ToWorld(std::sin(angle1) * (radius1 + offset + 1.8f), y, std::cos(angle1) * (radius1 + offset + 1.8f));
                const Vector3 d = ToWorld(std::sin(angle0) * (radius0 + offset + 1.8f), y, std::cos(angle0) * (radius0 + offset + 1.8f));
                const FieldColor seat = (row % 3 == 0) ? FieldColor{0.34f, 0.40f, 0.41f, 1.0f} : FieldColor{0.12f, 0.22f, 0.28f, 1.0f};
                AddQuad(mesh, a, b, c, d, seat);
                AddQuad(mesh, a - Vector3{0, 0.85f, 0}, b - Vector3{0, 0.85f, 0},
                    b + Vector3{0, 0.55f, 0}, a + Vector3{0, 0.55f, 0}, seat);
            }
        }

        // 両翼端だけは黄色いファウルポールを置き、±45度の境界を遠景でも判別できるようにする
        const float wingAxis = BattedBallJudge::WING_FENCE_DISTANCE_METERS * INVERSE_SQRT_TWO;
        constexpr float FOUL_POLE_WIDTH_METERS = 0.16f;
        constexpr float FOUL_POLE_HEIGHT_METERS = 6.0f;
        AddRectangularPrism(
            mesh,
            -wingAxis,
            wingAxis,
            FOUL_POLE_WIDTH_METERS,
            FOUL_POLE_WIDTH_METERS,
            0.0f,
            0.0f,
            FOUL_POLE_HEIGHT_METERS,
            FOUL_POLE_YELLOW,
            FOUL_POLE_YELLOW);
        AddRectangularPrism(
            mesh,
            +wingAxis,
            wingAxis,
            FOUL_POLE_WIDTH_METERS,
            FOUL_POLE_WIDTH_METERS,
            0.0f,
            0.0f,
            FOUL_POLE_HEIGHT_METERS,
            FOUL_POLE_YELLOW,
            FOUL_POLE_YELLOW);
    }

    std::vector<Renderer::MeshVertex> BuildFieldMesh()
    {
        std::vector<Renderer::MeshVertex> mesh;
        mesh.reserve(1800);

        AddOutfieldAndFence(mesh);
        AddInfieldDirt(mesh);
        AddDisk(
            mesh,
            0.0f,
            0.0f,
            -0.014f,
            BaseballFieldDimensions::HOME_PLATE_DIRT_RADIUS_METERS,
            28,
            HOME_DIRT);
        AddPitcherMound(mesh);
        AddBoxesAndFoulLines(mesh);
        AddBases(mesh);
        AddHomePlate(mesh);
        // 土に小さな粒と整備跡を加える。固定乱数で作成は初回だけ、白線の下へ配置する。
        uint32_t seed = 1729;
        auto random = [&]() { seed = seed * 1664525u + 1013904223u; return static_cast<float>(seed >> 8) / 16777216.0f; };
        for (int i = 0; i < 4200; ++i)
        {
            const float x = (random() - 0.5f) * 66.0f;
            const float f = random() * 47.0f;
            const float moundDelta = f - BaseballFieldDimensions::HOME_TO_PITCHING_RUBBER_METERS;
            const float arc = BaseballFieldDimensions::INFIELD_GRASS_ARC_RADIUS_METERS;
            if (std::fabs(x) > f || x * x + moundDelta * moundDelta > arc * arc) continue;
            const float size = 0.018f + random() * 0.065f;
            const float shade = 0.88f + random() * 0.18f;
            AddTriangle(mesh, ToWorld(x, -0.016f, f), ToWorld(x + size, -0.016f, f),
                ToWorld(x, -0.016f, f + size * 0.6f),
                {INFIELD_DIRT.r * shade, INFIELD_DIRT.g * shade, INFIELD_DIRT.b * shade, 1.0f});
        }
        // 照明塔のシルエットで球場のスケールと左右の広がりを伝える。
        for (int side : {-1, 1})
        {
            for (int tower = 0; tower < 2; ++tower)
            {
                const float x = side * (tower == 0 ? 82.0f : 48.0f);
                const float f = tower == 0 ? 85.0f : 136.0f;
                const FieldColor steel{0.31f, 0.37f, 0.39f, 1.0f};
                AddRectangularPrism(mesh, x, f, 0.75f, 0.75f, 0, 0, 24, steel, steel);
                AddRectangularPrism(mesh, x, f, 8, 1.0f, 0, 23, 26, steel, steel);
                for (int lamp = 0; lamp < 6; ++lamp)
                    AddRectangularPrism(mesh, x - 3.2f + lamp * 1.28f, f - 0.6f, 0.8f, 0.2f, 0, 23.6f, 25.4f,
                        CHALK_WHITE, CHALK_WHITE);
            }
        }
        // 地面やベースより少し高い判定マットと守備壁は最後に追加し、深度競合で芝へ埋もれないようにする
        AddRealBaseballBoardObjects(mesh);
        return mesh;
    }
}

namespace
{
#include "BattingCenterMesh.inl"
#include "NeighborBatters.inl"
}

const std::array<RealBaseballBoardDefenderWall, 7>&
RealBaseballBoardRules::GetDefenderWalls() noexcept
{
    return BOARD_DEFENDER_WALLS;
}

const std::array<RealBaseballBoardFloorZone, 7>&
RealBaseballBoardRules::GetFloorZones() noexcept
{
    return BOARD_FLOOR_ZONES;
}

RealBaseballBoardResult RealBaseballBoardRules::GetFencePanelResult(
    float sprayAngleDegrees) noexcept
{
    if (!BattedBallJudge::IsFairAngle(sprayAngleDegrees))
    {
        return RealBaseballBoardResult::None;
    }

    // 描画中の32枚から接触角度が属する1枚を求め、その板の中央角度で結果を決めます。
    // 見えている青い三塁打板の端付近へ当たっても、隣の赤いアウト判定へずれなくなります。
    constexpr float FULL_FAIR_ANGLE_DEGREES =
        BattedBallJudge::FAIR_HALF_ANGLE_DEGREES * 2.0f;
    const float segmentWidthDegrees =
        FULL_FAIR_ANGLE_DEGREES / static_cast<float>(FENCE_SEGMENT_COUNT);
    const float normalizedAngle =
        (sprayAngleDegrees + BattedBallJudge::FAIR_HALF_ANGLE_DEGREES) /
        FULL_FAIR_ANGLE_DEGREES;
    const int segmentIndex = std::clamp(
        static_cast<int>(normalizedAngle * static_cast<float>(FENCE_SEGMENT_COUNT)),
        0,
        FENCE_SEGMENT_COUNT - 1);
    const float visiblePanelMiddleAngleDegrees =
        -BattedBallJudge::FAIR_HALF_ANGLE_DEGREES +
        (static_cast<float>(segmentIndex) + 0.5f) * segmentWidthDegrees;

    // 標準セットの「アウト3区画・三塁打2区画・二塁打2区画」を、実際に描いた板へ割り当てる
    const float absoluteAngleDegrees = std::fabs(visiblePanelMiddleAngleDegrees);
    if (absoluteAngleDegrees <= 7.0f)
    {
        return RealBaseballBoardResult::Out;
    }
    if (absoluteAngleDegrees <= 19.0f)
    {
        return RealBaseballBoardResult::Triple;
    }
    if (absoluteAngleDegrees <= 32.0f)
    {
        return RealBaseballBoardResult::Out;
    }
    return RealBaseballBoardResult::Double;
}

bool RealBaseballBoardRules::IsBallFairAtGround(
    const Vector3& worldPosition,
    float homePlatePointZ,
    float ballRadius) noexcept
{
    const float localX = worldPosition.x;
    const float localForward = homePlatePointZ - worldPosition.z;
    if (localForward < 0.0f)
    {
        // 本塁の尖った角より捕手側へ落ちた打球は、左右の白線より内側にはならない
        return false;
    }

    // 描画した左右の白線中心は |x| = forward の45度線です。
    // 線に直角な距離へ直すと(|x|-forward)/sqrt(2)になるため、白線半幅と球半径の合計までをフェアに含めます。
    const float safeBallRadius = (std::max)(ballRadius, 0.0f);
    const float fairLineReachPerpendicular =
        BaseballFieldDimensions::FOUL_LINE_WIDTH_METERS * 0.5f + safeBallRadius;
    const float outsideDistancePerpendicular =
        (std::fabs(localX) - localForward) * INVERSE_SQRT_TWO;
    return outsideDistancePerpendicular <= fairLineReachPerpendicular;
}

RealBaseballBoardResult RealBaseballBoardRules::GetStoppedBallResult(
    const Vector3& worldPosition,
    float homePlatePointZ,
    float ballRadius) noexcept
{
    const float localX = worldPosition.x;
    const float localForward = homePlatePointZ - worldPosition.z;
    const float distance = std::sqrt(
        localX * localX + localForward * localForward);
    if (distance <= 0.0001f)
    {
        return RealBaseballBoardResult::Out;
    }

    if (!IsBallFairAtGround(worldPosition, homePlatePointZ, ballRadius))
    {
        // 白線の外側はストライク数の処理へ渡すため、野球盤側では結果を確定しない
        return RealBaseballBoardResult::None;
    }

    // 練習場では10m以上転がったフェア打球をヒットとして扱う。
    return distance >= 10.0f ? RealBaseballBoardResult::Single : RealBaseballBoardResult::Out;
}

const char* RealBaseballBoardRules::GetResultLabel(
    RealBaseballBoardResult result) noexcept
{
    switch (result)
    {
    case RealBaseballBoardResult::Out:     return "アウト";
    case RealBaseballBoardResult::Single:  return "ヒット";
    case RealBaseballBoardResult::Double:  return "ツーベース";
    case RealBaseballBoardResult::Triple:  return "スリーベース";
    case RealBaseballBoardResult::HomeRun: return "ホームラン";
    case RealBaseballBoardResult::None:
    default:                               return "";
    }
}

namespace
{
    // 間隔・開始位相・球の飛行時間を打席別にずらす。中央の試合とは独立した実時間。
    struct Bay { int lane; float period, offset, flight, hand; };
    static constexpr Bay bays[] = {
        {-2,6.1f,1.8f,.54f, 1}, {-1,5.8f,3.1f,.48f,-1},
        { 1,6.6f, .4f,.58f, 1}, { 2,6.3f,4.4f,.51f,-1}
    };
    constexpr float neighborReleaseTime = 3.f;
    constexpr float neighborBallRadius = .037f;
    constexpr float gravity = 9.8f;

    struct NeighborFlight
    {
        Vector3 start, velocity, wallPoint, outgoing;
        float wallTime, stopTime;

        Vector3 Position(float age) const
        {
            const float t = (std::min)(age, stopTime);
            const bool afterWall = t >= wallTime;
            const float dt = afterWall ? t-wallTime : t;
            Vector3 p = (afterWall ? wallPoint : start) + (afterWall ? outgoing : velocity)*dt;
            p.y -= .5f*gravity*dt*dt;
            if (age >= stopTime) p.y = neighborBallRadius;
            return p;
        }
    };

    float TimeToGround(float height, float vy)
    {
        return (vy + std::sqrt(vy*vy + 2*gravity*(height-neighborBallRadius))) / gravity;
    }

    NeighborFlight MakeNeighborFlight(const Bay& bay, double cycle)
    {
        const float spread = static_cast<float>(std::sin(cycle*2.39996 + bay.lane));
        const float x = bay.lane * BattingCenter::BAY_WIDTH;
        const float speed = 22.f + bay.lane + 2.8f*spread;
        NeighborFlight flight{};
        flight.start = {x,1.04f,-.24f};
        flight.wallTime = (BattingCenter::FRONT - neighborBallRadius + flight.start.z)/speed;
        // ライナーと中央寄りの高い打球を混ぜ、外側の打席からも看板に届かせる。
        const bool lofted = spread > 0.f;
        const float vx = lofted ? (5.f*spread-x)/flight.wallTime : bay.hand*.6f+spread*.55f;
        flight.velocity = {vx,lofted ? 14.f+4.f*spread : 9.8f,-speed};
        flight.stopTime = TimeToGround(flight.start.y, flight.velocity.y);
        if (flight.wallTime >= flight.stopTime) return flight;

        flight.wallPoint = flight.start + flight.velocity*flight.wallTime;
        flight.wallPoint.y -= .5f*gravity*flight.wallTime*flight.wallTime;
        const bool hitBoard = BattingCenter::TargetAt(flight.wallPoint,0,neighborBallRadius)
            != RealBaseballBoardResult::Out;
        // プレイヤーと同じ看板判定・反発係数。ネットだけなら奥行き方向の勢いを吸収する。
        flight.outgoing = {hitBoard ? vx*.85f : 0.f,
            (flight.velocity.y-gravity*flight.wallTime)*(hitBoard ? .85f : 1.f),
            hitBoard ? speed*BattingCenter::SCORE_BOARD_RESTITUTION : 0.f};
        flight.stopTime = flight.wallTime + TimeToGround(flight.wallPoint.y,flight.outgoing.y);
        return flight;
    }
}

void BattingCenterActivity::StoreGroundBall(Vector3 localPosition, bool player)
{
    if (currentPlayerBall == next) currentPlayerBall = MAX_GROUND_BALLS;
    if (player) currentPlayerBall = next;
    groundBalls[next] = localPosition;
    next = (next + 1) % MAX_GROUND_BALLS;
    count = (std::min)(count + 1, MAX_GROUND_BALLS);
}

void BaseballFieldRenderer::UpdateNeighborBays(BattingCenterActivity& activity, float deltaTime, bool soundEnabled)
{
    const double previous = activity.elapsed;
    activity.elapsed += (std::max)(0.f, deltaTime);
    struct Impact { double time; Vector3 point,velocity; };
    std::vector<Impact> impacts;
    struct Landing { double time; Vector3 position; };
    std::vector<Landing> landings;
    for (unsigned i = 0; i < std::size(bays); ++i)
    {
        const auto& bay = bays[i];
        const double offset = static_cast<double>(bay.offset) - neighborReleaseTime - bay.flight;
        if (soundEnabled && std::floor((previous + offset) / bay.period) < std::floor((activity.elapsed + offset) / bay.period))
            StrikeoutAudio::PlayNeighborContact(i);
        const double lastCycle = std::floor((activity.elapsed + offset)/bay.period);
        for (double cycle = (std::max)(0.0,std::floor((previous + offset)/bay.period)); cycle <= lastCycle; ++cycle)
        {
            const auto flight = MakeNeighborFlight(bay,cycle);
            const double impact = cycle*bay.period-offset+flight.wallTime;
            if (flight.wallTime < flight.stopTime && previous < impact && impact <= activity.elapsed && activity.elapsed-impact<4.)
                impacts.push_back({impact,flight.wallPoint,flight.velocity});
            const double stop = cycle*bay.period-offset+flight.stopTime;
            if (previous < stop && stop <= activity.elapsed)
                landings.push_back({stop,flight.Position(flight.stopTime)});
        }
    }
    std::stable_sort(landings.begin(),landings.end(),[](const Landing& a,const Landing& b){return a.time<b.time;});
    for (const auto& landing : landings) activity.StoreGroundBall(landing.position);
    double clothTime=previous;
    std::sort(impacts.begin(),impacts.end(),[](const Impact& a,const Impact& b){return a.time<b.time;});
    for (const auto& impact : impacts)
    {
        for (auto& net : activity.nets) net.Advance(impact.time-clothTime);
        clothTime=impact.time;
        activity.HitNet(impact.point,{0,0,1},impact.velocity);
    }
    for (auto& net : activity.nets) net.Advance(activity.elapsed-clothTime);
}

void BaseballFieldRenderer::DrawNeighborBays(float homeZ, const BattingCenterActivity& activity, PitchAssetCache& assets)
{
    static std::vector<Renderer::MeshVertex> mesh;
    mesh.clear();
    constexpr FieldColor wood{.74f,.48f,.24f,1}, white{1,.98f,.92f,1};
    const auto drawBall = [&](Vector3 ball) {
        constexpr Vector3 radius{0,.037f,0};
        AddBaySegment(mesh,ball-radius,ball,0,.037f,white);
        AddBaySegment(mesh,ball,ball+radius,.037f,0,white);
    };
    for (size_t i = 0; i < activity.count; ++i)
        if (i != activity.currentPlayerBall) drawBall(activity.groundBalls[i] + Vector3{0,0,homeZ});
    for (const auto& bay : bays)
    {
        const float x = bay.lane * BattingCenter::BAY_WIDTH;
        const double clock = activity.elapsed + bay.offset;
        const float t = static_cast<float>(std::fmod(clock, bay.period));
        DrawBayScreen(x,homeZ,t,assets);
        const float sinceHit = t - neighborReleaseTime - bay.flight;
        const auto ease = [](float s) { s=std::clamp(s,0.f,1.f); return s*s*(3-2*s); };
        // コンタクト時に角度0となり、バットの芯が本塁を横切る。
        const float swing = -1.25f + 1.25f * ease((sinceHit+.19f)/.38f) * 2.f
            - 2.5f * ease((sinceHit-.42f)/.55f);
        const auto pos = [&](float side,float y,float forward) { return Vector3{x+side*bay.hand,y,homeZ-forward}; };
        const float lift=std::fabs(std::sin(swing));
        const Vector3 grip=pos(.59f,1.04f+.20f*lift,.24f+.18f*std::sin(swing));
        const Vector3 tip=grip+Vector3{-bay.hand*.85f*std::cos(swing),.48f*lift,-.70f*std::sin(swing)};
        AddBaySegment(mesh,grip,tip,.018f,.038f,wood);
        const Vector3 contact=pos(0,1.04f,.24f);
        if (t >= neighborReleaseTime && sinceHit < 0)
        {
            const Vector3 release{x+.36f,1.73f,homeZ-17.15f};
            const float p=(t-neighborReleaseTime)/bay.flight;
            Vector3 ball=release+(contact-release)*p;
            ball.y+=1.2f*p*(1-p);
            drawBall(ball);
        }
        const double hitClock = clock-neighborReleaseTime-bay.flight;
        if (hitClock >= 0)
        {
            const double cycle = std::floor(hitClock / bay.period);
            const auto flight = MakeNeighborFlight(bay,cycle);
            const float age = static_cast<float>(hitClock-cycle*bay.period);
            if (age < flight.stopTime)
            {
                const auto p=flight.Position(age);
                drawBall(p+activity.ClothBallOffset(p)+Vector3{0,0,homeZ});
            }
        }
    }
    Renderer::DrawTriangleMesh(mesh,{},{},{1,1,1});
}

BattingCenterActivity::BattingCenterActivity()
{
    constexpr float halfWidth = BattingCenter::HALF_WIDTH;
    const float backZ = -BattingCenter::BACK;
    const float frontZ = -BattingCenter::FRONT;
    const Vector3 across{2 * halfWidth, 0, 0};
    const Vector3 along{0, 0, frontZ - backZ};
    const Vector3 up{0, BattingCenter::HEIGHT, 0};

    // 先頭は得点看板を縫い付けた奥ネット。看板と網目は同じ質点を参照する。
    for (float z : {frontZ, backZ})
        nets.emplace_back(Vector3{-halfWidth, 0, z}, across, up);
    for (float x : {-halfWidth, halfWidth})
        nets.emplace_back(Vector3{x, 0, backZ}, along, up);
    nets.emplace_back(Vector3{-halfWidth, BattingCenter::HEIGHT, backZ}, across, along);

    for (int divider = -2; divider <= 1; ++divider)
    {
        const float x = (divider + 0.5f) * BattingCenter::BAY_WIDTH;
        nets.emplace_back(Vector3{x, 0, backZ}, Vector3{0, 0, BattingCenter::BACK - BattingCenter::DIVIDER_FRONT},
            Vector3{0, BattingCenter::DIVIDER_HEIGHT, 0});
    }
}

void BattingCenterActivity::HitNet(Vector3 local, Vector3 normal, Vector3 velocity)
{
    for (auto& panel : nets)
        if (panel.Contains(local,.08f) && std::fabs(Dot(normal,panel.normal))>.99f && Dot(normal,velocity)<-.15f)
            panel.Hit(local,Dot(velocity,panel.normal));
}

Vector3 BattingCenterActivity::ClothBallOffset(Vector3 local) const
{
    Vector3 offset{};
    for (const auto& panel : nets)
    {
        if (panel.depth.empty() || !panel.Contains(local,1.1f)) continue;
        const float distance=std::fabs(Dot(local-panel.origin,panel.normal));
        const float blend=std::clamp((1.1f-distance)/1.05f,0.f,1.f);
        offset+=panel.normal*(panel.Sample(local)*blend);
    }
    return offset;
}

void BaseballFieldRenderer::DrawNets(float homeZ, const BattingCenterActivity& activity)
{
    for (const auto& panel : activity.nets)
        Renderer::DrawNetPanel(panel.origin+Vector3{0,0,homeZ},panel.u*panel.width,panel.v*panel.height,
            panel.depth,panel.cols,panel.rows);
}

void BaseballFieldRenderer::Draw(float homePlatePointZ, bool shadowPass, int flashIndex, const BattingCenterActivity* activity)
{
    // 支柱や建屋は影を落とすが、細い網目は影マップのちらつきを避けるため除外。
    static std::array<SignFace, 4> faces;
    static size_t fieldSignBegin=0, shadowSignBegin=0;
    static auto fieldMesh = BuildBattingCenterMesh(false, &faces, &fieldSignBegin);
    static auto shadowMesh = BuildBattingCenterMesh(true, nullptr, &shadowSignBegin);
    static int previousFlash = -1;
    const bool flashChanged=!shadowPass && flashIndex!=previousFlash;
    if (flashChanged)
    {
        constexpr float brightness = BattingCenter::SIGN_BRIGHTNESS;
        for (int i = 0; i < static_cast<int>(faces.size()); ++i)
        {
            if (i != previousFlash && i != flashIndex) continue;
            const SignFace& face = faces[i];
            const FieldColor color = i == flashIndex ? FieldColor{brightness, brightness, brightness, 1} : face.color;
            for (size_t v = face.begin; v < face.end; ++v)
            {
                fieldMesh[v].r = color.r;
                fieldMesh[v].g = color.g;
                fieldMesh[v].b = color.b;
            }
        }
        previousFlash = flashIndex;
    }
    auto& mesh=shadowPass ? shadowMesh : fieldMesh;
    const size_t begin=shadowPass ? shadowSignBegin : fieldSignBegin;
    const auto* panel=activity ? &activity->nets.front() : nullptr;
    // Store grid coordinates once alongside the sign vertices. The shader samples
    // the same two grid triangles as the net, including lettering and shadows.
    static bool bound[2]{};
    if (!bound[shadowPass])
    {
        const float width=2*BattingCenter::HALF_WIDTH, height=BattingCenter::HEIGHT;
        const float cols=std::ceil(width/FacilityCloth::SPACING), rows=std::ceil(height/FacilityCloth::SPACING);
        for (size_t i=begin;i<mesh.size();++i)
        {
            const auto& p=mesh[i].position;
            mesh[i].normal={(p.x/width+.5f)*cols,p.y/height*rows,-2.f};
        }
        bound[shadowPass]=true;
    }
    const bool bent=panel && !panel->depth.empty() && Renderer::UploadClothGrid(
        panel->depth,panel->cols,panel->rows,panel->width,panel->height);
    static Microsoft::WRL::ComPtr<ID3D11Buffer> buffers[2];
    Renderer::DrawFieldMesh(buffers[shadowPass],mesh,flashChanged ? begin : mesh.size(),begin,homePlatePointZ,bent);
}
}
