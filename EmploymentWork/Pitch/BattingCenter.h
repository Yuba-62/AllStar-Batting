#pragma once

#include <algorithm>
#include <cmath>
#include <array>
#include "Pitch/BaseballField.h"
#include "Core/Vector3.h"

namespace PitchScenes
{
    // 本塁を原点とし、forwardは投球機に向かう距離。描画とネット衝突で共有する。
    struct BattingCenter final
    {
        static constexpr float HALF_WIDTH = 12.5f;
        static constexpr float FRONT = 44.0f;
        static constexpr float BACK = -4.0f;
        static constexpr float HEIGHT = 22.0f;
        static constexpr float BAY_WIDTH = 5.0f;
        static constexpr float DIVIDER_FRONT = 4.0f;
        static constexpr float DIVIDER_HEIGHT = 3.5f;

        // 全得点看板共通。面に垂直な速度のうち、跳ね返りに残す割合。
        static constexpr float SCORE_BOARD_RESTITUTION = 0.25f;
        static_assert(0.0f <= SCORE_BOARD_RESTITUTION && SCORE_BOARD_RESTITUTION <= 1.0f);

        // ネットの反発設定。打球ごとに初期化し、接触するたびに次回の係数を減らす。
        static constexpr float NET_RESTITUTION_INITIAL = 0.18f;
        static constexpr float NET_RESTITUTION_MULTIPLIER = 0.50f;
        static constexpr float NET_RESTITUTION_MIN = 0.02f;
        static_assert(0 <= NET_RESTITUTION_MIN && NET_RESTITUTION_MIN <= NET_RESTITUTION_INITIAL &&
            NET_RESTITUTION_INITIAL <= 1 && 0 <= NET_RESTITUTION_MULTIPLIER && NET_RESTITUTION_MULTIPLIER <= 1);

        static constexpr float SIGN_BRIGHTNESS = 1.5f; // 看板専用の明るさ補正
        static constexpr float SIGN_FLASH_PERIOD = 0.4f; // 点滅周期（秒）
        struct Target
        {
            float x, y, width, height;
            RealBaseballBoardResult result;
            const wchar_t* label;
            float r, g, b;
        };
        // 看板全体：ネット幅・高さに対する割合。上端からの余白はメートル。
        static constexpr float BOARD_WIDTH_RATIO = 2.0f / 3.0f;
        static constexpr float BOARD_HEIGHT_RATIO = 2.0f / 3.0f;
        static constexpr float BOARD_TOP_MARGIN = 0.0f;
        // 各領域の幅・高さは看板全体に対する割合。中心高さは下端=0、上端=1。
        static constexpr float HR_WIDTH = .05f, HR_HEIGHT = .06f, HR_CENTER = .82f;
        static constexpr float TRIPLE_WIDTH = .65f, TRIPLE_HEIGHT = .35f, TRIPLE_CENTER = .71f;
        static constexpr float DOUBLE_WIDTH = .75f, DOUBLE_HEIGHT = .55f, DOUBLE_CENTER = .61f;
        static const std::array<Target, 4>& Targets()
        {
            constexpr float width=HALF_WIDTH*2*BOARD_WIDTH_RATIO;
            constexpr float height=HEIGHT*BOARD_HEIGHT_RATIO;
            constexpr float bottom=HEIGHT-BOARD_TOP_MARGIN-height;
            constexpr float hitHeight=height*(DOUBLE_CENTER+DOUBLE_HEIGHT*.5f);
            // 内側から優先判定。ヒットは外側全体から他の領域を除いた部分。
            static const std::array<Target, 4> targets = {{
                {0,bottom+height*HR_CENTER,width*HR_WIDTH,height*HR_HEIGHT,RealBaseballBoardResult::HomeRun,L"ホームラン",.85f,.12f,.12f},
                {0,bottom+height*TRIPLE_CENTER,width*TRIPLE_WIDTH,height*TRIPLE_HEIGHT,RealBaseballBoardResult::Triple,L"3B",.9f,.48f,.12f},
                {0,bottom+height*DOUBLE_CENTER,width*DOUBLE_WIDTH,height*DOUBLE_HEIGHT,RealBaseballBoardResult::Double,L"2B",.55f,.65f,.12f},
                {0,bottom+hitHeight*.5f,width,hitHeight,RealBaseballBoardResult::Single,L"ヒット",.08f,.42f,.24f},
            }};
            return targets;
        }        static int Points(RealBaseballBoardResult result)
        {
            switch(result) {
            case RealBaseballBoardResult::Single: return 1;
            case RealBaseballBoardResult::Double: return 2;
            case RealBaseballBoardResult::Triple: return 3;
            case RealBaseballBoardResult::HomeRun: return 10;
            default: return 0;
            }
        }
        static RealBaseballBoardResult TargetAt(const Vector3& contact, float homeZ, float radius)
        {
            if (std::fabs((homeZ-contact.z) - (FRONT-radius)) > 0.001f)
                return RealBaseballBoardResult::Out;
            for(const auto& t : Targets()) {

                const float dx=(contact.x-t.x)/(t.width*.5f);
                const float dy=(contact.y-t.y)/(t.height*.5f);
                if(dx*dx+dy*dy <= 1.0f) return t.result;            }
            return RealBaseballBoardResult::Out;
        }

        // 線分で最初のネット接触を求め、高速打球のすり抜けを防ぐ。
        static bool ClipToNet(const Vector3& from, Vector3& to, float homeZ, float radius,
            Vector3* contactNormal = nullptr)
        {
            const Vector3 a{from.x, from.y, homeZ - from.z};
            const Vector3 b{to.x, to.y, homeZ - to.z};
            float first = 2.0f;
            const auto plane = [&](int axis, float boundary, float low, float high, bool divider) {
                const float start = axis == 0 ? a.x : axis == 1 ? a.y : a.z;
                const float end = axis == 0 ? b.x : axis == 1 ? b.y : b.z;
                if (std::fabs(end - start) < 0.000001f) return;
                const float t = (boundary - start) / (end - start);
                if (t < 0.0f || t > 1.0f || t >= first) return;
                const Vector3 p = a + (b - a) * t;
                if (divider && (p.z < low || p.z > high || p.y > DIVIDER_HEIGHT + radius)) return;
                first = t;
                if (contactNormal)
                {
                    const float sign = end > start ? -1.0f : 1.0f;
                    *contactNormal = {axis == 0 ? sign : 0.0f, axis == 1 ? sign : 0.0f,
                        axis == 2 ? -sign : 0.0f};
                }
            };
            if (b.x > HALF_WIDTH - radius) plane(0, HALF_WIDTH - radius, 0, 0, false);
            if (b.x < -HALF_WIDTH + radius) plane(0, -HALF_WIDTH + radius, 0, 0, false);
            if (b.y > HEIGHT - radius) plane(1, HEIGHT - radius, 0, 0, false);
            if (b.z > FRONT - radius) plane(2, FRONT - radius, 0, 0, false);
            if (b.z < BACK + radius) plane(2, BACK + radius, 0, 0, false);
            for (int i = -2; i <= 1; ++i)
            {
                const float x = (i + 0.5f) * BAY_WIDTH;
                if ((x - a.x) * (b.x - a.x) <= 0.0f) continue;
                const float edge = x + (a.x < x ? -radius : radius);
                plane(0, edge, BACK, DIVIDER_FRONT + radius, true);
            }
            if (first > 1.0f) return false;
            to = from + (to - from) * first;
            return true;
        }
    };
}
