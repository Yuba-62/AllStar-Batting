#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include "Core/Vector3.h"

namespace PitchScenes::StrikeoutBoard
{
    inline constexpr float Tile = .30f;
    inline constexpr float Top = 1.35f;
    inline constexpr float Bottom = Top - 3*Tile;
    inline constexpr float CenterHeight = (Top + Bottom)*.5f;
    inline constexpr int PanelCount = 9;

    // Z はホームベース面からの相対位置。描画と衝突は同じ箱を使う。
    struct Box
    {
        Vector3 center;
        Vector3 size;
    };

    inline constexpr std::array<Box, 2> Feet{{
        {{-.44f,Bottom*.5f,.04f},{.07f,Bottom,.10f}},
        {{ .44f,Bottom*.5f,.04f},{.07f,Bottom,.10f}}
    }};

    inline constexpr Box VerticalBar(int index)
    {
        return {{(index-1.5f)*Tile,CenterHeight,0},{.035f,.94f,.08f}};
    }

    inline constexpr Box HorizontalBar(int index)
    {
        return {{0,Top-index*Tile,0},{.94f,.035f,.08f}};
    }

    inline constexpr std::array<Box, 4> OuterFrame{
        VerticalBar(0), VerticalBar(3), HorizontalBar(0), HorizontalBar(3)
    };

    inline constexpr Box Panel(int index, bool cleared)
    {
        const float width = cleared ? .29f : .265f;
        return {{(index%3-1)*Tile,Top-(index/3+.5f)*Tile,cleared ? .046f : .025f},
            {width,width,.035f}};
    }

    struct Contact
    {
        float fraction = 1.0f;
        Vector3 center{};
        Vector3 normal{};
        int panel = -1;
        bool hit = false;
        unsigned panelMask = 0;
    };

    inline void SweepBox(const Box& box, const Vector3& from, const Vector3& movement,
        float radius, int panel, Contact& nearest)
    {
        const Vector3 half = box.size*.5f;
        const Vector3 low = box.center-half;
        const Vector3 high = box.center+half;
        // 球の中心から箱の最近点を求め、接触面まで進む。
        // 角でも最近点との距離を使うので、半径分だけ広げた四角い判定より正確。
        float fraction = 0.0f;
        for (int iteration = 0; iteration < 16 && fraction <= nearest.fraction; ++iteration)
        {
            const Vector3 center = from+movement*fraction;
            const Vector3 closest{
                std::clamp(center.x,low.x,high.x),
                std::clamp(center.y,low.y,high.y),
                std::clamp(center.z,low.z,high.z)};
            const Vector3 offset = center-closest;
            const float distance = std::sqrt(LengthSquared(offset));
            if (distance <= .000001f) return;
            const Vector3 normal = offset/distance;
            const float approach = -Dot(movement,normal);
            if (approach <= .000001f) return;
            if (distance <= radius+.0001f)
            {
                nearest = {fraction,closest+normal*radius,normal,panel,true};
                return;
            }
            fraction += (distance-radius)/approach;
        }
    }

    inline Contact FindContact(const Vector3& from, const Vector3& to, float homeZ,
        float radius, const std::array<bool, PanelCount>& cleared)
    {
        const Vector3 localStart = from - Vector3{0,0,homeZ};
        const Vector3 movement = to-from;
        Contact contact;
        for (const auto& foot : Feet) SweepBox(foot,localStart,movement,radius,-1,contact);
        for (const auto& bar : OuterFrame)
            SweepBox(bar,localStart,movement,radius,-1,contact);
        for (int i = 0; i < PanelCount; ++i)
            SweepBox(Panel(i,cleared[i]),localStart,movement,radius,cleared[i] ? -1 : i,contact);
        if (contact.panel >= 0)
        {
            // 接触時のボールの幅がかかるパネルをすべて得点に含める。
            for (int i = 0; i < PanelCount; ++i)
            {
                if (cleared[i]) continue;
                const Box box = Panel(i,false);
                const float dx = (std::max)(0.f, std::fabs(contact.center.x-box.center.x)-box.size.x*.5f);
                const float dy = (std::max)(0.f, std::fabs(contact.center.y-box.center.y)-box.size.y*.5f);
                if (dx*dx + dy*dy <= radius*radius + .000001f)
                    contact.panelMask |= 1u << i;
            }
        }
        if (contact.hit) contact.center.z += homeZ;
        return contact;
    }
}
