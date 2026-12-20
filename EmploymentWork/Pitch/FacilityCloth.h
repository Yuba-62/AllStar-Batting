#pragma once
#include "Core/Vector3.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace PitchScenes
{
// 張った防球ネットの各質点は面の法線方向に運動する。外周はフレームに固定。
struct FacilityCloth
{
    static constexpr float SPACING = .35f;
    static constexpr float STEP = 1.f/120.f;
    Vector3 origin, u, v, normal;
    float width, height;
    int cols, rows;
    std::vector<float> depth, velocity;
    double remainder = 0;

    FacilityCloth(Vector3 base, Vector3 across, Vector3 up)
        : origin(base), width(std::sqrt(LengthSquared(across))), height(std::sqrt(LengthSquared(up))),
          cols(static_cast<int>(std::ceil(width/SPACING))+1), rows(static_cast<int>(std::ceil(height/SPACING))+1)
    {
        u=across/width; v=up/height; normal=Cross(u,v);
    }
    bool Contains(Vector3 p, float tolerance) const
    {
        const auto d=p-origin;
        return std::fabs(Dot(d,normal))<=tolerance && Dot(d,u)>=-tolerance && Dot(d,u)<=width+tolerance &&
            Dot(d,v)>=-tolerance && Dot(d,v)<=height+tolerance;
    }
    void Hit(Vector3 point, float normalSpeed)
    {
        if (depth.empty()) { depth.resize(cols*rows); velocity.resize(cols*rows); }
        const auto d=point-origin;
        const float x=Dot(d,u), y=Dot(d,v);
        for (int j=1;j<rows-1;++j) for (int i=1;i<cols-1;++i)
        {
            const float dx=i*width/(cols-1)-x, dy=j*height/(rows-1)-y;
            const float r2=dx*dx+dy*dy;
            if (r2<1.2f) velocity[j*cols+i]+=std::clamp(normalSpeed*.8f,-20.f,20.f)*std::exp(-r2/.18f);
        }
    }
    void Advance(double dt)
    {
        if (depth.empty()) return;
        remainder+=dt;
        float* const heights=depth.data();
        float* const speeds=velocity.data();
        // 長時間停止後は減衰しきった状態へ直接戻す。
        while (remainder>=STEP && remainder<4.0)
        {
            remainder-=STEP;
            float peak=0;
            for (int j=1;j<rows-1;++j) for (int i=1;i<cols-1;++i)
            {
                const int k=j*cols+i;
                const float z=heights[k];
                const float axial=heights[k-1]+heights[k+1]+heights[k-cols]+heights[k+cols]-4*z;
                const float diagonal=heights[k-cols-1]+heights[k-cols+1]+heights[k+cols-1]+heights[k+cols+1]-4*z;
                speeds[k]+=(100.f*axial+32.f*diagonal-34.f*z-6.8f*speeds[k])*STEP;
                peak=(std::max)(peak,std::fabs(z)+std::fabs(speeds[k]));
            }
            for (size_t k=0;k<depth.size();++k) heights[k]+=speeds[k]*STEP;
            if (peak<=.002f) { depth.clear(); velocity.clear(); remainder=0; return; }
        }
        if (remainder>=4.0) { depth.clear(); velocity.clear(); remainder=0; }
    }
    struct Weights
    {
        int a,b,c;
        float wa,wb,wc;
        template<class T> T Read(const std::vector<T>& values) const
        {
            return values[a]*wa+values[b]*wb+values[c]*wc;
        }
    };
    Weights Locate(Vector3 p) const
    {
        const auto d=p-origin;
        const float x=std::clamp(Dot(d,u)/width,0.f,1.f)*(cols-1);
        const float y=std::clamp(Dot(d,v)/height,0.f,1.f)*(rows-1);
        const int i=(std::min)(int(x),cols-2), j=(std::min)(int(y),rows-2);
        const int k=j*cols+i;
        const float a=x-i,b=y-j;
        if (a>=b) return {k,k+1,k+cols+1,1-a,a-b,b};
        return {k,k+cols,k+cols+1,1-b,b-a,a};
    }
    float Sample(Vector3 p) const
    {
        return depth.empty() ? 0.f : Locate(p).Read(depth);
    }
};
}
