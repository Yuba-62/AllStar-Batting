#include "Pitch/PitchTunnelScene.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "Core/Input.h"
#include "Pitch/BaseballField.h"
#include "Pitch/PitchDebugScene.h"
#include "Pitch/PitchModeStrategy.h"
#include "Pitch/PitchScenes.h"
#include "Pitch/PitchTunnelTrajectory.h"
#include "Rendering/Renderer.h"

namespace PitchScenes
{
namespace
{
    const char* PitchName(const char* id)
    {
        if (!std::strcmp(id,"FAST")) return "ストレート";
        if (!std::strcmp(id,"F-FAST")) return "高回転ストレート";
        if (!std::strcmp(id,"P-FAST")) return "標準ストレート";
        if (!std::strcmp(id,"K-FAST")) return "低回転ストレート";
        if (!std::strcmp(id,"J-FAST")) return "ジャイロ直球";
        if (!std::strcmp(id,"FORK")) return "フォーク";
        if (!std::strcmp(id,"SPLIT")) return "スプリット";
        if (!std::strcmp(id,"SLIDER")) return "スライダー";
        if (!std::strcmp(id,"T-SLIDER")) return "縦スライダー";
        if (!std::strcmp(id,"SWEEPER")) return "スイーパー";
        if (!std::strcmp(id,"CURVE")) return "カーブ";
        if (!std::strcmp(id,"S-CURVE")) return "スローカーブ";
        if (!std::strcmp(id,"CUTTER")) return "カットボール";
        if (!std::strcmp(id,"SINKER")) return "シンカー";
        if (!std::strcmp(id,"TWOSEAM")) return "ツーシーム";
        if (!std::strcmp(id,"ONE-SEAM")) return "ワンシーム";
        if (!std::strcmp(id,"CHANGE") || !std::strcmp(id,"CHANGEUP")) return "チェンジアップ";
        if (!std::strcmp(id,"F-KNUCK")) return "高速ナックル";
        if (!std::strcmp(id,"S-KNUCK")) return "低速ナックル";
        return id;
    }
    void Text(float x,float y,const char* label,float size=20,float r=0.94f,float g=0.95f,float b=1.0f)
    { Renderer::DrawTextUtf8(x,y,label,size,r,g,b); }
}
int PitchTunnelScene::FastIndex(int player) const
{
    const auto& profile = PitchCatalog::GetPlayerProfile(player);
    for (size_t i=0;i<profile.pitchCount;++i)
        if (!std::strcmp(profile.pitches[i].name,"FAST")) return static_cast<int>(i);
    // 比較用直球は、カタログの回転数を変更しても最高回転が基準になる。
    if (!std::strcmp(profile.name,"FAST HIKAKU"))
    {
        int reference = -1;
        for (size_t i=0;i<profile.pitchCount;++i)
        {
            if (!std::strstr(profile.pitches[i].name,"-FAST")) continue;
            if (reference<0 || profile.pitches[i].physics.spinRateRpm>profile.pitches[reference].physics.spinRateRpm)
                reference=static_cast<int>(i);
        }
        return reference;
    }
    return -1;
}
void PitchTunnelScene::BuildPitchGroups()
{
    m_groups.clear();
    for(size_t player=0;player<PitchCatalog::GetPlayerProfileCount();++player)
    {
        const auto& profile=PitchCatalog::GetPlayerProfile(player);
        if(std::strstr(profile.name,"HIKAKU")) continue; // 比較用の架空設定を選手一覧へ混ぜない。
        for(size_t pitch=0;pitch<profile.pitchCount;++pitch)
        {
            const char* id=profile.pitches[pitch].name;
            if(!std::strcmp(id,"FAST") || std::strstr(id,"-FAST")) continue;
            const std::string name=!std::strcmp(id,"CHANGEUP")?"CHANGE":id;
            auto group=std::find_if(m_groups.begin(),m_groups.end(),[&](const PitchGroup& g){return g.name==name;});
            if(group==m_groups.end()) { m_groups.push_back({name,{}}); group=m_groups.end()-1; }
            group->entries.push_back({static_cast<int>(player),static_cast<int>(pitch)});
        }
    }
    // 選手間比較なので、異なる選手が2人以上登録されている球種を表示する。
    m_groups.erase(std::remove_if(m_groups.begin(),m_groups.end(),[](const PitchGroup& g){
        return std::none_of(g.entries.begin(),g.entries.end(),[&](const PitchEntry& e){return e.player!=g.entries.front().player;});
    }),m_groups.end());
}
void PitchTunnelScene::ChangeGroupMember(bool reference,int direction)
{
    const auto& entries=m_groups[m_group].entries;
    int& index=reference?m_referenceMember:m_comparedMember;
    const int other=reference?m_comparedMember:m_referenceMember;
    const int count=static_cast<int>(entries.size());
    do { index=(index+direction+count)%count; } while(entries[index].player==entries[other].player);
}
void PitchTunnelScene::Init()
{
    SetClearColor(0.25f,0.46f,0.65f,1);
    BuildPitchGroups();
    BuildComparison();
    ApplyView();
}
void PitchTunnelScene::ChangePlayer(int direction)
{
    const int count = static_cast<int>(PitchCatalog::GetPlayerProfileCount());
    for (int i=0;i<count;++i)
    {
        m_player=(m_player+direction+count)%count;
        if (FastIndex(m_player)>=0 && PitchCatalog::GetPlayerProfile(m_player).pitchCount>1) break;
    }
    m_pitch=-1;
    BuildComparison();
}
void PitchTunnelScene::BuildComparison()
{
    if(m_samePitch)
    {
        const auto& entries=m_groups[m_group].entries;
        m_referenceEntry=entries[m_referenceMember];
        m_comparedEntry=entries[m_comparedMember];
    }
    else
    {
        const auto& profile=PitchCatalog::GetPlayerProfile(m_player);
        const int fast=FastIndex(m_player);
        m_choices.clear();
        for(size_t i=0;i<profile.pitchCount;++i) if(static_cast<int>(i)!=fast) m_choices.push_back(static_cast<int>(i));
        if(std::find(m_choices.begin(),m_choices.end(),m_pitch)==m_choices.end()) m_pitch=m_choices.front();
        m_referenceEntry={m_player,fast};
        m_comparedEntry={m_player,m_pitch};
    }
    PitchDebugScene probe(m_assets,CreateManualPitchModeStrategy(),BattingControlMode::MeetCursor);
    probe.m_isPredictionOnly=true;
    MagnusPhysicsParameters referenceParameters;
    const PhysicsState referenceLaunch = probe.PrepareTunnelPitch(
        m_referenceEntry.player, m_referenceEntry.pitch, referenceParameters);
    m_fastSpeed = std::sqrt(LengthSquared(referenceLaunch.velocity));
    m_fast = PitchTunnelTrajectory::Trace(referenceLaunch, referenceParameters, HOME_Z);
    m_release = referenceLaunch.position;
    m_tunnel = PitchTunnelTrajectory::AtZ(m_fast, TUNNEL_Z);

    MagnusPhysicsParameters comparedParameters;
    PhysicsState comparedLaunch = probe.PrepareTunnelPitch(
        m_comparedEntry.player, m_comparedEntry.pitch, comparedParameters);
    m_breakingSpeed = std::sqrt(LengthSquared(comparedLaunch.velocity));
    if (m_matchTunnel)
    {
        comparedLaunch = PitchTunnelTrajectory::Fit(m_release, m_tunnel, m_breakingSpeed, comparedParameters);
    }
    else
    {
        // 初速の大きさは球種ごとの値を使い、位置と投げ出し方向を青の球にそろえる。
        comparedLaunch.position = m_release;
        comparedLaunch.velocity = referenceLaunch.velocity * (m_breakingSpeed / (std::max)(m_fastSpeed, 0.0001f));
    }
    m_breaking = PitchTunnelTrajectory::Trace(comparedLaunch, comparedParameters, HOME_Z);
    m_referenceMovement = PitchTunnelTrajectory::MeasureMovement(referenceLaunch, m_fast.back(), referenceParameters.gravity.y);
    m_comparedMovement = PitchTunnelTrajectory::MeasureMovement(comparedLaunch, m_breaking.back(), comparedParameters.gravity.y);
    m_playTime=0.0f;
}
void PitchTunnelScene::ApplyView()
{
    if(m_view==0) { GetCamera().SetPosition({0,1.5f,HOME_Z+3.2f}); GetCamera().SetTarget({0,1.45f,0}); GetCamera().SetFieldOfView(42); }
    else { GetCamera().SetPosition({14,5,11}); GetCamera().SetTarget({0,1.3f,11}); GetCamera().SetFieldOfView(70); }
    GetCamera().SetNearFar(0.04f,420);
    m_cameraController.SetFreeView(GetCamera().GetPosition(), GetCamera().GetTarget());
}
void PitchTunnelScene::GoBack()
{
    ChangeToTitleScene(TitleMenu::Main, 2);
}

void PitchTunnelScene::Update(float deltaTime)
{
    BaseballFieldRenderer::UpdateNeighborBays(m_centerActivity, deltaTime);
    if (Input::IsKeyPressed('T'))
    {
        m_matchTunnel = !m_matchTunnel;
        BuildComparison();
    }
    if(Input::IsKeyPressed('F'))
    {
        m_samePitch=false;
        for(size_t i=0;i<PitchCatalog::GetPlayerProfileCount();++i)
            if(!std::strcmp(PitchCatalog::GetPlayerProfile(i).name,"FAST HIKAKU"))
            { m_player=static_cast<int>(i); m_pitch=-1; BuildComparison(); break; }
    }
    if(Input::IsKeyPressed('B') && !m_groups.empty())
    {
        m_samePitch=!m_samePitch;
        if(m_samePitch && m_groups[m_group].entries[m_referenceMember].player==m_groups[m_group].entries[m_comparedMember].player)
            ChangeGroupMember(false,1);
        BuildComparison();
    }
    const int direction=Input::IsKeyPressed(VK_RIGHT)?1:Input::IsKeyPressed(VK_LEFT)?-1:0;
    const int playerDirection=Input::IsKeyPressed(VK_DOWN)?1:Input::IsKeyPressed(VK_UP)?-1:0;
    if(m_samePitch)
    {
        bool changed=false;
        if(direction)
        {
            m_group=(m_group+direction+static_cast<int>(m_groups.size()))%static_cast<int>(m_groups.size());
            m_referenceMember=0; m_comparedMember=0; ChangeGroupMember(false,1); changed=true;
        }
        if(playerDirection) { ChangeGroupMember(false,playerDirection); changed=true; }
        const int referenceDirection=Input::IsKeyPressed('X')?1:Input::IsKeyPressed('Z')?-1:0;
        if(referenceDirection) { ChangeGroupMember(true,referenceDirection); changed=true; }
        if(changed) BuildComparison();
    }
    else
    {
        if(playerDirection) ChangePlayer(playerDirection);
        if(direction)
        {
            int index=static_cast<int>(std::find(m_choices.begin(),m_choices.end(),m_pitch)-m_choices.begin());
            index=(index+direction+static_cast<int>(m_choices.size()))%static_cast<int>(m_choices.size());
            m_pitch=m_choices[index]; BuildComparison();
        }
    }
    if(Input::IsKeyPressed('V')) { m_view=1-m_view; ApplyView(); }
    if(Input::IsKeyPressed(VK_SPACE)) m_paused=!m_paused;
    if(Input::IsKeyPressed('R')) m_playTime=0;
    if(!m_paused) m_playTime=std::fmod(m_playTime+(std::max)(deltaTime,0.0f),5.2f);
    // 再生停止や球種の変更とは独立して、通常シーンと同じ入力を処理する。
    const float progress=std::clamp(m_playTime/3.6f,0.0f,1.0f);
    const float z=m_release.z+(HOME_Z-m_release.z)*progress;
    const Vector3 lookTarget=(PitchTunnelTrajectory::AtZ(m_fast,z)+PitchTunnelTrajectory::AtZ(m_breaking,z))*0.5f;
    const PitchCameraFrameData frame={lookTarget,m_release,(m_fastSpeed+m_breakingSpeed)*0.5f};
    m_cameraController.Update(deltaTime,GetCamera(),frame,HOME_Z,PitchDebugScene::BATTER_EYE_SIDE_X_METERS);
}
bool PitchTunnelScene::Project(const Vector3& p,float& x,float& y) const
{
    using namespace DirectX;
    XMFLOAT4 clip;
    const float w=static_cast<float>(Renderer::GetScreenWidth()),h=static_cast<float>(Renderer::GetScreenHeight());
    XMStoreFloat4(&clip,XMVector4Transform(XMVectorSet(p.x,p.y,p.z,1),GetCamera().GetViewMatrix()*GetCamera().GetProjectionMatrix(w/h)));
    if(clip.w<=0.01f || clip.z<0) return false;
    x=(clip.x/clip.w*0.5f+0.5f)*w; y=(-clip.y/clip.w*0.5f+0.5f)*h; return true;
}

void PitchTunnelScene::DrawMeasurements(float x, float y, float currentSeparation) const
{
    constexpr float width = 344.0f;
    Renderer::DrawFilledRect(x, y, width, 440, 0.02f, 0.045f, 0.065f, 0.94f);
    Text(x + 16, y + 12, "ホーム通過位置の差（橙 − 青）", 20);

    char line[96];
    if (m_referenceMovement && m_comparedMovement)
    {
        const Vector3 offset = m_breaking.back() - m_fast.back();
        const float horizontal = -offset.x; // 捕手から見て右を正にそろえる。
        const float vertical = offset.y;
        std::snprintf(line, sizeof(line), "横 %+.1f cm / 縦 %+.1f cm", horizontal * 100, vertical * 100);
        Text(x + 16, y + 42, line, 18);
        std::snprintf(line, sizeof(line), "到達点間の距離 %.1f cm", std::hypot(horizontal, vertical) * 100);
        Text(x + 16, y + 66, line, 16);

        const float extent = (std::max)(0.25f, (std::max)(std::fabs(horizontal), std::fabs(vertical)));
        const float scale = 47.0f / extent;
        const float centerX = x + width * 0.5f;
        const float centerY = y + 148.0f;
        const float comparedX = centerX + horizontal * scale;
        const float comparedY = centerY - vertical * scale;
        Renderer::DrawLine(centerX - 120, centerY, centerX + 120, centerY, 1, 0.4f, 0.45f, 0.5f, 0.6f);
        Renderer::DrawLine(centerX, centerY - 54, centerX, centerY + 54, 1, 0.4f, 0.45f, 0.5f, 0.6f);
        Renderer::DrawLine(centerX, centerY, comparedX, comparedY, 2, 1, 0.65f, 0.3f, 1);
        Renderer::DrawFilledCircle(centerX, centerY, 7, 0.25f, 0.85f, 1, 1);
        Renderer::DrawFilledCircle(comparedX, comparedY, 5, 1, 0.48f, 0.12f, 1);
    }
    else
    {
        Text(x + 16, y + 42, "ホーム通過位置を計測できません", 16);
    }
    Text(x + 16, y + 211, "捕手視点  横＋は右 / 縦＋は上", 15);
    Renderer::DrawLine(x + 16, y + 234, x + width - 16, y + 234, 1, 0.4f, 0.45f, 0.5f, 0.6f);

    constexpr float referenceColumn = 151.0f;
    constexpr float comparedColumn = 216.0f;
    constexpr float differenceColumn = 277.0f;
    Text(x + 16, y + 244, "球種ごとの計測 (cm)", 15);
    Text(x + referenceColumn, y + 244, "青", 15, 0.25f, 0.85f, 1);
    Text(x + comparedColumn, y + 244, "橙", 15, 1, 0.48f, 0.12f);
    Text(x + differenceColumn, y + 244, "橙 − 青", 15);

    using PitchTunnelTrajectory::PitchMovement;
    auto movementRow = [&](float row, const char* label, float PitchMovement::* field)
    {
        Text(x + 16, y + row, label, 16);
        auto drawValue = [&](float column, float value)
        {
            // 表示精度未満の差はゼロにそろえ、符号付きの負のゼロを避ける。
            const float centimeters = value * 100.0f;
            std::snprintf(line, sizeof(line), "%+.1f", std::fabs(centimeters) < 0.05f ? 0.0f : centimeters);
            Text(x + column, y + row, line, 16);
        };
        if (m_referenceMovement) drawValue(referenceColumn, (*m_referenceMovement).*field);
        else Text(x + referenceColumn, y + row, "—", 16);
        if (m_comparedMovement) drawValue(comparedColumn, (*m_comparedMovement).*field);
        else Text(x + comparedColumn, y + row, "—", 16);
        if (m_referenceMovement && m_comparedMovement)
            drawValue(differenceColumn, (*m_comparedMovement).*field - (*m_referenceMovement).*field);
        else Text(x + differenceColumn, y + row, "—", 16);
    };
    movementRow(269, "横変化", &PitchMovement::horizontalMeters);
    movementRow(293, "縦変化（IVB）", &PitchMovement::inducedVerticalMeters);
    movementRow(317, "縦の落差（下＋）", &PitchMovement::verticalDropMeters);
    Text(x + 16, y + 342, "IVBは重力のみで落ちる球との高さの差", 14);

    const auto& reference = PitchCatalog::GetPlayerProfile(m_referenceEntry.player).pitches[m_referenceEntry.pitch];
    const auto& compared = PitchCatalog::GetPlayerProfile(m_comparedEntry.player).pitches[m_comparedEntry.pitch];
    std::snprintf(line, sizeof(line), "初速 %.0f / %.0f km/h    回転 %.0f / %.0f rpm",
        m_fastSpeed * 3.6f, m_breakingSpeed * 3.6f, reference.physics.spinRateRpm, compared.physics.spinRateRpm);
    Text(x + 16, y + 373, line, 15);
    std::snprintf(line, sizeof(line), "現在の差 %.1f cm%s", currentSeparation * 100, m_paused ? "（停止中）" : "");
    Text(x + 16, y + 402, line, 16);
}

void PitchTunnelScene::Draw()
{
    const float w=static_cast<float>(Renderer::GetScreenWidth()),h=static_cast<float>(Renderer::GetScreenHeight());
    Renderer::SetCamera(GetCamera());
    Renderer::PrepareSunShadows(HOME_Z);
    for(int i=0;i<2;++i) { Renderer::BeginSunShadowPass(i); BaseballFieldRenderer::Draw(HOME_Z, true, -1, &m_centerActivity); }
    Renderer::EndSunShadowPass();
    BaseballFieldRenderer::Draw(HOME_Z, false, -1, &m_centerActivity);
    BaseballFieldRenderer::DrawNeighborBays(HOME_Z, m_centerActivity, m_assets);
    // 同じ前進距離で同期する比較。実際の球速差はHUDへ明示する。
    const float progress=std::clamp(m_playTime/3.6f,0.0f,1.0f);
    const float currentZ=m_release.z+(HOME_Z-m_release.z)*progress;
    auto path=[&](const std::vector<Vector3>& points,float red,float green,float blue)
    {
        for(size_t i=1;i<points.size();++i)
        {
            const float alpha=points[i].z<=currentZ?1.0f:0.15f;
            Renderer::DrawDebugLine3D(points[i-1],points[i],red,green,blue,alpha);
        }
    };
    path(m_fast,0.25f,0.85f,1); path(m_breaking,1,0.48f,0.12f);
    // ホーム到達面。トンネル比較中は、通過点をそろえた断面も表示する。
    for(float z : {TUNNEL_Z,HOME_Z})
    {
        if (z == TUNNEL_Z && !m_matchTunnel) continue;
        const float half=z==TUNNEL_Z?0.16f:0.216f;
        const float cy=z==TUNNEL_Z?m_tunnel.y:0.86f;
        const float cx=z==TUNNEL_Z?m_tunnel.x:0.0f;
        const float hy=z==TUNNEL_Z?0.16f:0.34f;
        const Vector3 corners[]={{cx-half,cy-hy,z},{cx+half,cy-hy,z},{cx+half,cy+hy,z},{cx-half,cy+hy,z}};
        for(int i=0;i<4;++i) Renderer::DrawDebugLine3D(corners[i],corners[(i+1)%4],0.9f,0.92f,0.65f,0.7f);
    }
    BaseballFieldRenderer::DrawNets(HOME_Z, m_centerActivity);
    const Vector3 f=PitchTunnelTrajectory::AtZ(m_fast,currentZ), b=PitchTunnelTrajectory::AtZ(m_breaking,currentZ);
    float x,y;
    if(Project(f,x,y)) Renderer::DrawFilledCircle(x,y,7,0.25f,0.85f,1,1);
    if(Project(b,x,y)) { Renderer::DrawFilledCircle(x,y,5,1,0.48f,0.12f,1); }
    // 上部の説明と操作。背景の動きに影響されない濃色パネル。
    Renderer::DrawFilledRect(0,0,w,142,0.02f,0.045f,0.065f,0.94f);
    Text(24,16,"ピッチトンネル比較",30);
    const auto& profile=PitchCatalog::GetPlayerProfile(m_referenceEntry.player);
    const auto& otherProfile=PitchCatalog::GetPlayerProfile(m_comparedEntry.player);
    char line[256];
    const auto& reference=profile.pitches[m_referenceEntry.pitch];
    const auto& compared=otherProfile.pitches[m_comparedEntry.pitch];
    const bool fastComparison=!std::strcmp(profile.name,"FAST HIKAKU");
    if(m_samePitch)
        std::snprintf(line,sizeof(line),"%s比較  青：%s #%d / 橙：%s #%d",PitchName(reference.name),PitchCatalog::GetJapanesePlayerName(profile.name),m_referenceEntry.pitch+1,PitchCatalog::GetJapanesePlayerName(otherProfile.name),m_comparedEntry.pitch+1);
    else std::snprintf(line,sizeof(line),"%s  /  %s vs %s",fastComparison?"ストレート比較":PitchCatalog::GetJapanesePlayerName(profile.name),PitchName(reference.name),PitchName(compared.name)); Text(24,57,line,m_samePitch?18.0f:21.0f);
    Text(24,92,m_matchTunnel ?
        "トンネル比較   同じリリース位置・ホーム6 m手前の通過点をそろえる" :
        "変化量計測   同じリリース位置・投げ出し方向で比較",17);
    Text(24,116,m_samePitch?
        "同じ球種の選手間比較（左右の投球腕・回転軸を反映）  距離をそろえたスロー表示":fastComparison?
        "青：最高回転の直球（基準）  オレンジ：比較する直球  距離をそろえたスロー表示":
        "青：ストレート   オレンジ：変化球   距離をそろえたスロー表示（球速差は同期）",15);
    DrawMeasurements(w - 368, 156, std::sqrt(LengthSquared(b - f)));
    Renderer::DrawFilledRect(0,h-100,w,100,0.02f,0.045f,0.065f,0.96f);
    Text(20,h-90,m_samePitch?
        "B：通常比較へ  ← →：球種  Z/X：青の選手  ↑ ↓：橙の選手  F：直球比較":
        "B：球種別の選手比較  ← →：比較球  ↑ ↓：投手  F：直球比較",17);
    Text(20,h-62,"T：変化量計測／トンネル比較  SPACE：停止/再開  R：最初から  V：捕手/側面  Backspace：戻る",17);
    Text(20,h-34,"カメラ W/S：上下回転  A/D：左右回転  Q/E：ズーム  C：リセット  Shift：自由/右打者/左打者",17);
}
}
