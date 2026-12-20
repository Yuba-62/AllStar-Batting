#pragma once
#include <algorithm>
#include "Core/Input.h"
#include "Rendering/Renderer.h"
namespace PitchScenes::SelectionUi {
struct Rect {float x,y,w,h;};
inline float Scale(){return (std::min)(Renderer::GetScreenWidth()/1280.f,Renderer::GetScreenHeight()/720.f);}
inline Rect Box(float x,float y,float w,float h){const float s=Scale();return {Renderer::GetScreenWidth()*.5f+x*s,Renderer::GetScreenHeight()*.5f+y*s,w*s,h*s};}
inline bool Hover(Rect r){auto p=Input::GetMousePosition();return p.x>=r.x&&p.x<=r.x+r.w&&p.y>=r.y&&p.y<=r.y+r.h;}
inline bool Click(Rect r){return Input::IsKeyPressed(VK_LBUTTON)&&Hover(r);}
inline Rect ResultAction(int index){return Box(-456+index*312,232,288,64);}
inline void TitleButtonFrame(Rect r, float s, float glow, bool selected = false)
{
    if (selected)
        Renderer::DrawFilledRect(r.x,r.y,r.w,r.h,.70f,.89f,.82f,.98f);
    else
        Renderer::DrawFilledRect(r.x,r.y,r.w,r.h,.035f,.20f,.18f,.94f);
    const auto edge = [&](float x0,float y0,float x1,float y1) {
        Renderer::DrawLine(x0,y0,x1,y1,12*s,.12f,.85f,1,.10f*glow);
        Renderer::DrawLine(x0,y0,x1,y1,6*s,.22f,.92f,1,.25f*glow);
        Renderer::DrawLine(x0,y0,x1,y1,1.5f*s,.3f+.6f*glow,.65f+.35f*glow,.6f+.4f*glow,1);
    };
    edge(r.x,r.y,r.x+r.w,r.y);
    edge(r.x,r.y+r.h,r.x+r.w,r.y+r.h);
    edge(r.x,r.y,r.x,r.y+r.h);
    edge(r.x+r.w,r.y,r.x+r.w,r.y+r.h);
}
inline Rect Previous(){return Box(-390,-65,76,90);} inline Rect Next(){return Box(314,-65,76,90);}
inline Rect Start(){return Box(-150,110,300,64);}
inline Rect BackButton()
{
    const float scale = Scale();
    return {Renderer::GetScreenWidth() - 158.0f * scale,
        Renderer::GetScreenHeight() - 62.0f * scale, 140.0f * scale, 44.0f * scale};
}
inline Rect StrikeoutThrowButton()
{
    auto rect = BackButton();
    rect.y -= rect.h + 12.0f * Scale();
    return rect;
}
inline Rect StrikeoutCamera()
{
    const float scale = Scale();
    auto rect = Box(0,-318,250,166);
    rect.x = Renderer::GetScreenWidth() - 272*scale;
    return rect;
}
inline Rect StrikeoutPitchOption(size_t index, size_t count)
{
    const auto camera = StrikeoutCamera();
    const float scale = Scale();
    const float firstRowY = camera.y + 204.0f * scale;
    // 球種が多いときも「投げる」の上に余白を残す。
    const float availableHeight = (std::min)(390.0f * scale,
        StrikeoutThrowButton().y - firstRowY - 12.0f * scale);
    const float rowHeight = (std::min)(32.0f * scale,
        availableHeight / static_cast<float>((std::max)(count, size_t{1})));
    return {camera.x, firstRowY + static_cast<float>(index) * rowHeight,
        camera.w, rowHeight - 4.0f * scale};
}
inline Rect PitchChoice(size_t index, size_t count, bool battingPractice)
{
    auto rect = StrikeoutPitchOption(index, count);
    if (battingPractice) rect.x = 22.f * Scale();
    return rect;
}
inline Rect PracticeThrowButton(){return Box(-135,195,270,56);}
inline Rect ZoneAnswer(bool strike){return Box(385, strike ? -76.f : 12.f, 220, 66);}
inline Rect Beginner(){return Box(100,35,300,64);}
inline Rect Right(){return Box(-300,-60,260,150);} inline Rect Left(){return Box(40,-60,260,150);}
inline void Button(Rect r,const char* label,bool selected=false,bool beginner=false){
 const bool hot=Hover(r);const float s=Scale();
 if(hot){r.x-=3*s;r.y-=3*s;r.w+=6*s;r.h+=6*s;}
 Renderer::DrawFilledRect(r.x,r.y,r.w,r.h,beginner?(selected?.18f:.06f):(selected?.24f:.035f),beginner?(selected?.46f:.20f):(selected?.47f:.16f),beginner?(selected?.16f:.09f):(selected?.52f:.22f),.96f);
 const auto edge=[&](float a,float b,float c,float d){
  if(hot){Renderer::DrawLine(a,b,c,d,10*s,beginner?1.f:.2f,.85f,beginner?.15f:1.f,.16f);Renderer::DrawLine(a,b,c,d,5*s,beginner?1.f:.4f,.95f,beginner?.35f:1.f,.35f);}
  Renderer::DrawLine(a,b,c,d,1.5f*s,beginner?1.f:(hot?.8f:.3f),beginner?.88f:(hot?1.f:.65f),beginner?.25f:(hot?1.f:.75f),1);
 };
 edge(r.x,r.y,r.x+r.w,r.y);edge(r.x,r.y+r.h,r.x+r.w,r.y+r.h);edge(r.x,r.y,r.x,r.y+r.h);edge(r.x+r.w,r.y,r.x+r.w,r.y+r.h);
 const float font=26*s;Renderer::DrawTextUtf8(r.x+(r.w-Renderer::MeasureTextUtf8(label,font))*.5f,r.y+(r.h-font)*.5f,label,font,1,beginner?.94f:1.f,beginner?.48f:1.f);
}
inline void Center(const char* label,float y,float font){const float s=Scale();font*=s;const float available=580*s; font*=(std::min)(1.f,available/(std::max)(1.f,Renderer::MeasureTextUtf8(label,font)));Renderer::DrawTextUtf8((Renderer::GetScreenWidth()-Renderer::MeasureTextUtf8(label,font))*.5f,Renderer::GetScreenHeight()*.5f+y*s,label,font,1,1,1);}
}
