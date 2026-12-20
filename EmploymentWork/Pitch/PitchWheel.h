#pragma once
#include <algorithm>
#include <cmath>
#include <vector>
namespace PitchScenes::PitchWheel {
    inline constexpr float HOVER_EXPAND_PIXELS = 22.0f;
    inline constexpr float HOVER_RESPONSE = 14.0f;
    inline float OuterRadius(float hover) { return 220.0f+HOVER_EXPAND_PIXELS*hover; }
    inline int SectorAt(float angle, const std::vector<float>& angles) {
        int selected=-1;
        float best=10.0f;
        for (int i=0;i<static_cast<int>(angles.size());++i) {
            const float d=std::fabs(std::remainder(angle-angles[i],6.2831853f));
            if (d<best) { best=d; selected=i; }
        }
        return selected;
    }
    // 到達までの実時間に対するセンターの基準割合。負=引っ張り、正=流し。
    inline constexpr float TIMING_CENTER_RATIO = 0.65f;
    inline float Timing(float clickSeconds, float arrivalSeconds)
    {
        const float centerSeconds = arrivalSeconds * TIMING_CENTER_RATIO;
        const float timingRangeSeconds = (std::max)(arrivalSeconds * 0.5f, 0.0001f);
        return std::clamp((clickSeconds - centerSeconds) / timingRangeSeconds, -1.0f, 1.0f);
    }
    inline constexpr float MAX_SIDE_OFFSET_METERS = 10.0f;

    // リアルスピード版の打ち分け調整（初心者ON/OFF共通）。
    namespace RealSpeedTiming {
        // リリース～到達時間の何割でクリックすると正面へ飛ぶか。
        // 0.70なら到達時間の70%。大きくすると正面を狙うタイミングが遅くなる。
        inline constexpr float CENTER_RATIO = 0.70f;
        // 正面の基準から最大の左右幅へ達する時間差（到達時間に対する割合）。
        // 大きくすると左右に飛びにくくなり、タイミング判定が緩やかになる。
        inline constexpr float RANGE_RATIO = 0.50f;
        // 看板面で正面から左右へずれる最大距離（m）。
        inline constexpr float MAX_SIDE_OFFSET_METERS = 10.0f;
        static_assert(CENTER_RATIO >= 0.0f && CENTER_RATIO <= 1.0f);
        static_assert(RANGE_RATIO > 0.0f && MAX_SIDE_OFFSET_METERS >= 0.0f);

        inline float Evaluate(float clickSeconds, float arrivalSeconds)
        {
            const float centerSeconds = arrivalSeconds * CENTER_RATIO;
            const float rangeSeconds = (std::max)(arrivalSeconds * RANGE_RATIO, 0.0001f);
            return std::clamp((clickSeconds - centerSeconds) / rangeSeconds, -1.0f, 1.0f);
        }
    }
    struct Layout {
        float x,y,s;
        float halfW() const {return 60*s;}
        float halfH() const {return 90*s;}
        float radius() const {return 178*s;}
    };
    inline Layout Get(float w,float h) {return {w*.5f,h*.5f,(std::min)(w/1280.f,h/720.f)};}
    inline float Angle(int i,int count) {return -1.57079633f+6.2831853f*i/count;}
}
