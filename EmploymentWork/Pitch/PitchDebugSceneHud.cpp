#include "Pitch/SelectionUi.h"
#include "Pitch/PitchWheel.h"
#include "Pitch/PlayerPitchDescriptions.h"
#include "Pitch/PitchDebugScene.h"
#include "Pitch/BaseballField.h"
#include "Pitch/BattingCenter.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "Core/Input.h"

#include "Pitch/PitchModeStrategy.h"
#include "Pitch/PitchVisualConstants.h"
#include "Pitch/PitchAimMarker.h"
#include "Pitch/PitchAssetCache.h"
#include "Pitch/StrikeoutBoard.h"

namespace PitchScenes
{
namespace
{
    // 物理計算では英字の球種IDを使い続け、画面へ出す時だけ日本語名へ変換する
    const char* GetJapanesePitchName(const char* pitchName)
    {
        if (pitchName == nullptr) { return "不明"; }
        if (std::strcmp(pitchName, "FAST") == 0) { return "ストレート"; }
        if (std::strcmp(pitchName, "F-FAST") == 0) { return "高回転ストレート"; }
        if (std::strcmp(pitchName, "P-FAST") == 0) { return "標準ストレート"; }
        if (std::strcmp(pitchName, "K-FAST") == 0) { return "低回転ストレート"; }
        if (std::strcmp(pitchName, "J-FAST") == 0) { return "ジャイロ直球"; }
        if (std::strcmp(pitchName, "SWEEPER") == 0) { return "スイーパー"; }
        if (std::strcmp(pitchName, "CURVE") == 0) { return "カーブ"; }
        if (std::strcmp(pitchName, "S-CURVE") == 0) { return "スローカーブ"; }
        if (std::strcmp(pitchName, "FORK") == 0) { return "フォーク"; }
        if (std::strcmp(pitchName, "SINKER") == 0) { return "シンカー"; }
        if (std::strcmp(pitchName, "CUTTER") == 0) { return "カットボール"; }
        if (std::strcmp(pitchName, "TWOSEAM") == 0) { return "ツーシーム"; }
        if (std::strcmp(pitchName, "ONE-SEAM") == 0) { return "ワンシーム"; }
        if (std::strcmp(pitchName, "SPLIT") == 0) { return "スプリット"; }
        if (std::strcmp(pitchName, "SLIDER") == 0) { return "スライダー"; }
        if (std::strcmp(pitchName, "T-SLIDER") == 0) { return "縦スライダー"; }
        if (std::strcmp(pitchName, "CHANGE") == 0 || std::strcmp(pitchName, "CHANGEUP") == 0) { return "チェンジアップ"; }
        if (std::strcmp(pitchName, "F-KNUCK") == 0) { return "高速ナックル"; }
        if (std::strcmp(pitchName, "S-KNUCK") == 0) { return "低速ナックル"; }
        if (std::strcmp(pitchName, "YAMASLIDER") == 0) { return "山本型スライダー"; }
        if (std::strcmp(pitchName, "SASAKISLIDER") == 0) { return "佐々木型スライダー"; }
        if (std::strcmp(pitchName, "DALSLIDER") == 0) { return "ダルビッシュ型スライダー"; }
        if (std::strcmp(pitchName, "SENGASLIDER") == 0) { return "千賀型スライダー"; }
        if (std::strcmp(pitchName, "SUGANOSLIDER") == 0) { return "菅野型スライダー"; }
        if (std::strcmp(pitchName, "TANAKASLIDER") == 0) { return "田中型スライダー"; }
        if (std::strcmp(pitchName, "FUJINAMISLIDER") == 0) { return "藤浪型スライダー"; }
        if (std::strcmp(pitchName, "MAEDASLIDER") == 0) { return "前田型スライダー"; }
        if (std::strcmp(pitchName, "JAIROSLIDER") == 0) { return "ジャイロスライダー"; }
        return pitchName;
    }

    // 選択円では区画に収まる短い表記を使う。
    const char* GetPitchWheelLabel(const char* name)
    {
        if (std::strcmp(name,"CUTTER")==0) return "カット";
        if (std::strcmp(name,"SLIDER")==0) return "スラ";
        if (std::strcmp(name,"T-SLIDER")==0) return "縦スラ";
        if (std::strcmp(name,"SPLIT")==0) return "SFF";
        if (std::strcmp(name,"CHANGE")==0 || std::strcmp(name,"CHANGEUP")==0) return "チェンジ";
        if (std::strcmp(name,"TWOSEAM")==0) return "2シーム";
        if (std::strcmp(name,"ONE-SEAM")==0) return "1シーム";
        if (std::strcmp(name,"S-CURVE")==0) return "遅カーブ";
        if (std::strcmp(name,"F-KNUCK")==0) return "速ナックル";
        if (std::strcmp(name,"S-KNUCK")==0) return "遅ナックル";
        if (std::strcmp(name,"F-FAST")==0) return "高回転直球";
        if (std::strcmp(name,"P-FAST")==0) return "標準直球";
        if (std::strcmp(name,"K-FAST")==0) return "低回転直球";
        if (std::strcmp(name,"YAMASLIDER")==0) return "山本スラ";
        if (std::strcmp(name,"SASAKISLIDER")==0) return "佐々木スラ";
        if (std::strcmp(name,"DALSLIDER")==0) return "ダルスラ";
        if (std::strcmp(name,"SENGASLIDER")==0) return "千賀スラ";
        if (std::strcmp(name,"SUGANOSLIDER")==0) return "菅野スラ";
        if (std::strcmp(name,"TANAKASLIDER")==0) return "田中スラ";
        if (std::strcmp(name,"FUJINAMISLIDER")==0) return "藤浪スラ";
        if (std::strcmp(name,"MAEDASLIDER")==0) return "前田スラ";
        if (std::strcmp(name,"JAIROSLIDER")==0) return "ジャイロスラ";
        return GetJapanesePitchName(name);
    }

    using PitchCatalog::GetJapanesePlayerName;

    // UI全体で共有する、球場スコアボードを意識した濃紺・生成り・縫い目赤の配色です。
    // パネルごとにネオン色を変えず、球種色や判定色だけを情報として使えるようにします。
    constexpr float UI_NAVY_R = 0.025f;
    constexpr float UI_NAVY_G = 0.070f;
    constexpr float UI_NAVY_B = 0.100f;
    constexpr float UI_CREAM_R = 0.94f;
    constexpr float UI_CREAM_G = 0.89f;
    constexpr float UI_CREAM_B = 0.75f;
    constexpr float UI_STITCH_RED_R = 0.68f;
    constexpr float UI_STITCH_RED_G = 0.16f;
    constexpr float UI_STITCH_RED_B = 0.13f;

    // 中継テロップとスコア表示で共用する角型パネルです。
    // 左の赤帯を野球ボールの縫い目、上下の生成り線を球場スコアボードの枠として統一します。
    void DrawScoreboardPanel(float x, float y, float width, float height, float accentR, float accentG, float accentB, float alpha)
    {
        Renderer::DrawFilledRect(x, y, width, height, UI_NAVY_R, UI_NAVY_G, UI_NAVY_B, alpha);
        Renderer::DrawFilledRect(x, y, 6.0f, height, accentR, accentG, accentB, 1.0f);
        Renderer::DrawLine(x + 6.0f, y, x + width, y, 1.5f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 0.86f);
        Renderer::DrawLine(x + 6.0f, y + height, x + width, y + height, 1.5f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 0.70f);
    }
}

bool PitchDebugScene::UsesMouseMeetCursor() const
{
    return m_pitchMode->UsesRandomPitchSelection() && m_battingSystem.UsesMeetCursor();
}

Vector3 PitchDebugScene::GetNineGridMarkerPosition() const
{
    return PitchAimMarker::DuringFlight(m_nineGridStraightArrival, m_nineGridActualArrival,
        m_isNineGridStraightPitch, m_rockState.position.z, GetReleasePoint3D().z,
        CATCHER_Z_METERS, BATTING_CONTACT_PLANE_Z_METERS);
}

void PitchDebugScene::DrawMachinePitchLabel() const
{
    if (m_battingControlMode != BattingControlMode::NineGrid || !UsesAutomaticBattingSelection()) return;
    // 中央打席の番号バーを看板と同色の面で覆い、その手前に今回の球種を描く。
    // 看板はBattingCenterMesh.inlの中央打席（奥行き20.6m、高さ2.8～3.48m）。
    const float z = STRIKE_ZONE_Z_METERS - 20.48f;
    Renderer::DrawCube({0, 3.14f, z}, {2.46f, .64f, .01f}, .06f, .10f, .12f, 1);
    if ((!m_isBeginnerMode && !IsZoneQuiz()) || CanChangeSelectedPlayer() || m_isBatterSelectionActive) return;
    Renderer::DrawPanelText3D({0, 3.14f, z + .01f}, 2.24f, .46f,
        GetJapanesePitchName(GetCurrentPitchSetting().name), .95f, .66f, .15f);
}

void PitchDebugScene::DrawLadderPitcherIntro() const
{
    const auto panel = SelectionUi::Box(-330, -95, 660, 190);
    DrawScoreboardPanel(panel.x, panel.y, panel.w, panel.h, .92f, .65f, .20f, .98f);
    const bool finalPitcher = m_ladderStage + 1 == m_ladderPitchers.size();
    SelectionUi::Center(finalPitcher ? "最終戦　次の対戦投手" : "次の対戦投手", -70, 23);
    SelectionUi::Center(GetJapanesePlayerName(GetCurrentPlayerProfile().name), -27, 40);
    char stage[80];
    std::snprintf(stage, sizeof(stage), "%zu人目 / 全%zu人　　%zu球種",
        m_ladderStage + 1, m_ladderPitchers.size(), GetPitchSettingCount());
    SelectionUi::Center(stage, 39, 21);
}

void PitchDebugScene::DrawNineGridHud(float width, float height) const
{
    if (m_battingControlMode != BattingControlMode::NineGrid || m_isReplayActive ||
        CanChangeSelectedPlayer() || m_isBatterSelectionActive || m_isAtBatEndActive) return;
    if (m_isLadder && !m_showMatchResults)
    {
        char status[192];
        std::snprintf(status, sizeof(status), "%zu人目　%s（%zu球種）　%d / %d 点　%d / %d 球",
            m_ladderStage + 1, GetJapanesePlayerName(GetCurrentPlayerProfile().name),
            GetPitchSettingCount(), m_score, LADDER_POINTS_PER_PITCHER, m_matchPitchNumber, MATCH_PITCH_LIMIT);
        SelectionUi::Center(status, -318, 20);
    }
    if (IsQuiz())
    {
        char prompt[160];
        const bool feedback = m_quizFeedbackSeconds > 0.f;
        std::snprintf(prompt, sizeof(prompt), "%s　第%d問 / %d問",
            IsZoneQuiz() ? "ストライク・ボール見極め" : "球種当てクイズ",
            m_matchPitchNumber + (feedback ? 0 : 1), QuizLength());
        SelectionUi::Center(prompt, -310, 24);
        if (feedback)
        {
            const bool strike = IsZoneQuiz() && m_battingSystem.IsBallInsideStrikeZone(
                m_nineGridActualArrival, BASEBALL_REAL_RADIUS_METERS);
            const bool correct = IsZoneQuiz() ? m_quizPickedStrike == strike : m_selectedBattingPitch == m_pitchType;
            const char* answer = IsZoneQuiz() ? (strike ? "ストライク" : "ボール") : GetPitchWheelLabel(GetCurrentPitchSetting().name);
            std::snprintf(prompt, sizeof(prompt), "%s　正解は%s", correct ? "正解！" : "不正解", answer);
            if (ShowingZoneReplay())
            {
                SelectionUi::Center("リプレイ　捕手から見たコース", -255, 22);
                SelectionUi::Center(prompt, 260, 26);
                if (ZoneReplayProgress() >= 1.f) SelectionUi::Center("白球がゾーンを通過した位置", 305, 18);
            }
            else SelectionUi::Center(prompt, 0, 32);
            return;
        }
        if (IsZoneQuiz())
        {
            if (CanAnswerPitchQuiz())
            {
                SelectionUi::Button(SelectionUi::ZoneAnswer(true), "ストライク");
                SelectionUi::Button(SelectionUi::ZoneAnswer(false), "ボール");
            }
            return;
        }
    }
    if (CanChoosePracticePitch())
    {
        DrawPitchChoiceButtons();
        SelectionUi::Button(SelectionUi::PracticeThrowButton(), "投げる");
        SelectionUi::Center("球種を選び、スペースキー または「投げる」で投球", 270, 17);
        return;
    }
    if (IsPitchSpinCloseUpActive())
    {
        SelectionUi::Center(IsNineGridPractice() ? GetPitchWheelLabel(GetCurrentPitchSetting().name) : "ボールの回転を見て球種を予想", 282.0f, 17.0f);
        return;
    }
    const bool awaitingRelease = m_isAutoPitchSequenceActive && !m_isPitching;
    if (!awaitingRelease && !m_isPitching && !CanAnswerPitchQuiz()) return;
    const bool showPitchWheel = IsQuiz() ? CanAnswerPitchQuiz() : m_isPitching && !m_isRealSpeedMode;
    const auto l=PitchWheel::Get(width,height);
    const int count=static_cast<int>(GetPitchSettingCount());
    const int hovered=m_pitchWheelHovered;
    // 描画とクリック判定は同じ扇形を使う。
    for(int segment=0;showPitchWheel && segment<720;++segment) {
        const float a=6.2831853f*(segment+.5f)/720;
        const int sector=PitchWheel::SectorAt(a,m_pitchWheelAngles);
        const bool selected = m_nineGridChoice == NineGridChoice::Swing && sector == m_selectedBattingPitch;
        const bool hover=sector==hovered;
        const float outer=PitchWheel::OuterRadius(m_pitchWheelHoverAmounts[sector])*l.s;
        // 深緑のパネル。選択済みは淡いミント色で表示。
        Renderer::DrawLine(l.x+std::cos(a)*140*l.s,l.y+std::sin(a)*140*l.s,
            l.x+std::cos(a)*outer,l.y+std::sin(a)*outer,2.2f*l.s,
            selected?.40f:(hover?.10f:.035f),selected?.64f:(hover?.32f:.20f),
            selected?.58f:(hover?.29f:.18f),selected?.62f:.94f);
    }
    for(int i=0;showPitchWheel && i<count;++i) {
        const float a=m_pitchWheelAngles[i];
        float previous=6.2831853f,next=6.2831853f;
        for(int j=0;j<count;++j) if(i!=j) {
            const float d=std::fmod(m_pitchWheelAngles[j]-a+6.2831853f,6.2831853f);
            next=(std::min)(next,d); previous=(std::min)(previous,6.2831853f-d);
        }
        const float expansion=PitchWheel::HOVER_EXPAND_PIXELS*m_pitchWheelHoverAmounts[i]*l.s;
        const float glow=m_pitchWheelHoverAmounts[i];
        const float start=a-previous*.5f,end=a+next*.5f;
        const float outer=220*l.s+expansion;
        const auto edge=[&](float x0,float y0,float x1,float y1) {
            if(glow>.001f) {
                Renderer::DrawLine(x0,y0,x1,y1,12*l.s,.12f,.85f,1,.09f*glow);
                Renderer::DrawLine(x0,y0,x1,y1,7*l.s,.22f,.92f,1,.20f*glow);
                Renderer::DrawLine(x0,y0,x1,y1,3*l.s,.65f,1,1,.75f*glow);
            }
            Renderer::DrawLine(x0,y0,x1,y1,1.2f*l.s,.30f+.60f*glow,.65f+.35f*glow,.60f+.40f*glow,.95f);
        };
        for(float border : {start,end})
            edge(l.x+std::cos(border)*140*l.s,l.y+std::sin(border)*140*l.s,
                l.x+std::cos(border)*outer,l.y+std::sin(border)*outer);
        for(int part=0;part<48;++part) {
            const float a0=start+(end-start)*part/48,a1=start+(end-start)*(part+1)/48;
            for(float radius : {140*l.s,outer})
                edge(l.x+std::cos(a0)*radius,l.y+std::sin(a0)*radius,
                    l.x+std::cos(a1)*radius,l.y+std::sin(a1)*radius);
        }
        // 左右の境界の中間角・内外周の中間半径に文字の中心を合わせる。
        const float labelAngle=a+(next-previous)*.25f;
        const float labelRadius=180*l.s+expansion*.5f;
        const float x=l.x+std::cos(labelAngle)*labelRadius,y=l.y+std::sin(labelAngle)*labelRadius;
        const char* name=GetPitchWheelLabel(GetCurrentPitchSettings()[i].name);
        const float halfSpan=(std::min)((previous+next)*.25f,1.57079633f);
        const float available=(std::min)(68*l.s+expansion,2*labelRadius*std::sin(halfSpan)*.8f);
        const float font=18*l.s*(std::min)(1.0f,available/(std::max)(Renderer::MeasureTextUtf8(name,18*l.s),1.0f));
        Renderer::DrawTextUtf8(x-Renderer::MeasureTextUtf8(name,font)*.5f,y-font*.5f,name,font,1,1,1);
    }
    if (IsQuiz())
    {
        if (showPitchWheel) SelectionUi::Center("球種をクリックして回答", 282, 18);
        return;
    }
    Renderer::DrawFilledRect(l.x-l.halfW(),l.y-l.halfH(),l.halfW()*2,l.halfH()*2,.8f,.9f,1,.08f);
    if(showPitchWheel && m_nineGridChoice != NineGridChoice::Take) Renderer::DrawFilledRect(
        l.x-l.halfW()+m_nineGridColumn*2*l.halfW()/3,
        l.y-l.halfH()+m_nineGridRow*2*l.halfH()/3,
        2*l.halfW()/3,2*l.halfH()/3,1,1,1,.20f);
    for(int i=0;i<=3;++i){
        const float x=l.x-l.halfW()+2*l.halfW()*i/3,y=l.y-l.halfH()+2*l.halfH()*i/3;
        Renderer::DrawLine(x,l.y-l.halfH(),x,l.y+l.halfH(),1,1,1,1,.45f);
        Renderer::DrawLine(l.x-l.halfW(),y,l.x+l.halfW(),y,1,1,1,1,.45f);
    }
    if (m_isRealSpeedMode && m_hasRealSpeedAim) {
        const auto aim = m_battingSystem.GetAimPosition();
        const float x = l.x - aim.x / (STRIKE_ZONE_WIDTH_METERS * .5f) * l.halfW();
        const float y = l.y - (aim.y - STRIKE_ZONE_CENTER_HEIGHT_METERS) / (STRIKE_ZONE_HEIGHT_METERS * .5f) * l.halfH();
        Renderer::DrawLine(x-7*l.s,y,x+7*l.s,y,2*l.s,1,.66f,.15f,1);
        Renderer::DrawLine(x,y-7*l.s,x,y+7*l.s,2*l.s,1,.66f,.15f,1);
    }
    const Vector3 marker = awaitingRelease ? m_nineGridStraightArrival : GetNineGridMarkerPosition();
    const float mx=l.x-marker.x/(STRIKE_ZONE_WIDTH_METERS*.5f)*l.halfW();
    const float my=l.y-(marker.y-STRIKE_ZONE_CENTER_HEIGHT_METERS)/(STRIKE_ZONE_HEIGHT_METERS*.5f)*l.halfH();
    if (awaitingRelease)
    {
        // 映像と同じ時計で縮め、リリース時には白い点の縁へ重なる。
        constexpr float startRadiusPixels = 112.0f;
        constexpr float endRadiusPixels = 6.0f;
        const float videoTime = GetPitcherVideoTime(Renderer::GetFrameRemainderSeconds());
        const float progress = PitchAimMarker::Ease(videoTime / PITCHER_VIDEO_RELEASE_SECONDS);
        const float radius = (startRadiusPixels + (endRadiusPixels - startRadiusPixels) * progress) * l.s;
        Renderer::DrawCircleOutline(mx,my,radius,5.0f*l.s,.02f,.06f,.09f,.72f);
        Renderer::DrawCircleOutline(mx,my,radius,2.4f*l.s,.80f,.98f,1.0f,.96f);
    }
    // ゾーン外の直球予測点も同じ縮尺で描画する。
    Renderer::DrawFilledCircle(mx,my,6*l.s,0,0,0,.85f);
    Renderer::DrawFilledCircle(mx,my,4*l.s,1,1,1,1);
    if (awaitingRelease && !m_isRealSpeedMode) return;
    Renderer::DrawTextUtf8(l.x-200*l.s,l.y+260*l.s,
        m_isRealSpeedMode ? "リアルスピード：ゾーン内をクリックして狙う" :
        m_isBeginnerMode ? "初心者モード：球種は自動選択　WASD：9枠選択" :
        "円をクリック：球種・打ち分け　WASD：9枠選択",14*l.s,1,1,1);
    Renderer::DrawTextUtf8(l.x-200*l.s,l.y+280*l.s,
        m_isRealSpeedMode ? (m_isPitching ? "クリック受付中 / 早いと引っ張り・遅いと流し打ち" : "投球開始からクリック可能 / タイミングで左右に打ち分け") :
        UsesAutomaticBattingSelection() ? "枠を合わせるだけで自動打撃 / 到達まで変更可能" :
        m_nineGridChoice == NineGridChoice::Take ? "見送り / 円をクリックして再選択" :
        (m_nineGridChoice == NineGridChoice::Swing ? "到達まで変更可能 / 右クリック：見送り" : "球種をクリックしてください / 右クリック：見送り"),14*l.s,1,1,1);
}
Vector3 PitchDebugScene::GetMouseMeetLayout(float width, float height) const
{
    // x/yは右側ゾーンの中心、zは1メートルあたりの画面ピクセル数。
    const float scale = (std::min)(height * 0.42f / STRIKE_ZONE_HEIGHT_METERS,
        width * 0.30f / STRIKE_ZONE_WIDTH_METERS) * MEET_ZONE_DISPLAY_SCALE;
    const float halfZoneWidth = STRIKE_ZONE_WIDTH_METERS * scale * 0.5f;
    // 背景パネルも画面内に収める範囲で配置する。
    const float panelRight = std::clamp(width - MEET_ZONE_RIGHT_MARGIN_PIXELS + 16.0f,
        width * 0.40f, width);
    const float centerY = std::clamp(height * MEET_ZONE_CENTER_Y_RATIO,
        height * 0.30f, height * 0.70f);
    return { panelRight - 16.0f - halfZoneWidth, centerY, scale };
}

std::array<float, 4> PitchDebugScene::GetMouseMeetPanel(float width, float height) const
{
    const Vector3 layout = GetMouseMeetLayout(width, height);
    const float zoneWidth = STRIKE_ZONE_WIDTH_METERS * layout.z;
    const float zoneHeight = STRIKE_ZONE_HEIGHT_METERS * layout.z;
    return {
        layout.x - zoneWidth * 0.5f - MEET_PANEL_PADDING_X + MEET_PANEL_OFFSET_X,
        layout.y - zoneHeight * 0.5f - MEET_PANEL_PADDING_Y - MEET_PANEL_HEADER_HEIGHT + MEET_PANEL_OFFSET_Y,
        zoneWidth + MEET_PANEL_PADDING_X * 2.0f,
        zoneHeight + MEET_PANEL_PADDING_Y * 2.0f + MEET_PANEL_HEADER_HEIGHT
    };
}

void PitchDebugScene::UpdateMouseMeetCursor()
{
    if (!UsesMouseMeetCursor() || m_isReplayActive || m_isWaitingAfterPitch ||
        m_isBattedBallFlying || m_battingSystem.IsHitStopActive()) return;
    const float width = static_cast<float>(Renderer::GetScreenWidth());
    const float height = static_cast<float>(Renderer::GetScreenHeight());
    const POINT mouse = Input::GetMousePosition();
    // 右側の操作パネル内だけで照準を動かす。左側の映像や画面外では位置を保持する。
    const Vector3 layout = GetMouseMeetLayout(width, height);
    const auto panel = GetMouseMeetPanel(width, height);
    // 枠をずらした場合もゾーン全域で操作できるよう、両方を含む範囲を使う。
    const float halfWidth = STRIKE_ZONE_WIDTH_METERS * layout.z * 0.5f;
    const float halfHeight = STRIKE_ZONE_HEIGHT_METERS * layout.z * 0.5f;
    if (mouse.x < (std::min)(panel[0], layout.x - halfWidth) ||
        mouse.x > (std::max)(panel[0] + panel[2], layout.x + halfWidth) ||
        mouse.y < (std::min)(panel[1], layout.y - halfHeight) ||
        mouse.y > (std::max)(panel[1] + panel[3], layout.y + halfHeight)) return;
    if (layout.z <= 0.0f) return;
    m_battingSystem.SetAimPosition(
        // 捕手は+Z側から-Z方向を見るので、画面右はワールド-X。
        -(static_cast<float>(mouse.x) - layout.x) / layout.z * MEET_MOUSE_SENSITIVITY,
        STRIKE_ZONE_CENTER_HEIGHT_METERS -
        (static_cast<float>(mouse.y) - layout.y) / layout.z * MEET_MOUSE_SENSITIVITY);
}

void PitchDebugScene::DrawBatterEyeWipe(float width, float height) const
{
    if (m_battingControlMode == BattingControlMode::NineGrid) return;
    const bool mouseMeet = UsesMouseMeetCursor();
    if (!mouseMeet && m_cameraController.GetViewMode() == CameraViewMode::Free) return;

    const Vector3 mouseLayout = GetMouseMeetLayout(width, height);
    const auto panel = GetMouseMeetPanel(width, height);
    const float headerHeight = mouseMeet ? MEET_PANEL_HEADER_HEIGHT : 42.0f;
    const float WIPE_WIDTH = mouseMeet ? panel[2] : 220.0f;
    const float WIPE_HEIGHT = mouseMeet ? panel[3] : 260.0f;

    const float wipeX = mouseMeet ? panel[0] : (width > WIPE_WIDTH + 48.0f) ? 24.0f : 12.0f;
    const float desiredWipeY = height - WIPE_HEIGHT - 72.0f;
    const float wipeY = mouseMeet ? panel[1] : (desiredWipeY > 118.0f) ? desiredWipeY : 118.0f;

    // ストライクゾーンは生成りの記録紙、見出しは濃紺の中継テロップとして描きます。
    Renderer::DrawFilledRect(wipeX, wipeY, WIPE_WIDTH, WIPE_HEIGHT, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 0.88f);
    Renderer::DrawFilledRect(wipeX, wipeY, WIPE_WIDTH, headerHeight, UI_NAVY_R, UI_NAVY_G, UI_NAVY_B, 0.98f);
    Renderer::DrawFilledRect(wipeX, wipeY, 5.0f, headerHeight, UI_STITCH_RED_R, UI_STITCH_RED_G, UI_STITCH_RED_B, 1.0f);
    Renderer::DrawLine(wipeX, wipeY, wipeX + WIPE_WIDTH, wipeY, 2.0f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 0.90f);
    Renderer::DrawLine(wipeX, wipeY + WIPE_HEIGHT, wipeX + WIPE_WIDTH, wipeY + WIPE_HEIGHT, 2.0f, UI_NAVY_R, UI_NAVY_G, UI_NAVY_B, 0.96f);

    const char* viewLabel = mouseMeet ? "捕手目線" : (m_cameraController.GetViewMode() == CameraViewMode::RightBatter) ? "右打者目線" : "左打者目線";
    DrawText5x7(wipeX + 16.0f, wipeY + 12.0f, viewLabel, 2.0f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 1.0f);

    // ワイプ内に描くストライクゾーンの高さ。横幅は3D側の実寸比率から自動計算する
    constexpr float ZONE_HEIGHT_PIXELS = 154.0f;
    const float pixelsPerMeter = mouseMeet ? mouseLayout.z : ZONE_HEIGHT_PIXELS / STRIKE_ZONE_HEIGHT_METERS;
    const float zoneWidthPixels = STRIKE_ZONE_WIDTH_METERS * pixelsPerMeter;
    const float zoneHeightPixels = STRIKE_ZONE_HEIGHT_METERS * pixelsPerMeter;

    const float zoneLeft = mouseMeet ? mouseLayout.x - zoneWidthPixels * 0.5f : wipeX + (WIPE_WIDTH - zoneWidthPixels) * 0.5f;
    const float zoneTop = mouseMeet ? mouseLayout.y - zoneHeightPixels * 0.5f : wipeY + 68.0f;
    const float zoneRight = zoneLeft + zoneWidthPixels;
    const float zoneBottom = zoneTop + zoneHeightPixels;
    const float zoneCenterX = (zoneLeft + zoneRight) * 0.5f;
    const float zoneCenterY = (zoneTop + zoneBottom) * 0.5f;

    // ストライクゾーン外枠。実際の3Dゾーンと同じく、見失いにくい黒線で描く
    Renderer::DrawLine(zoneLeft, zoneTop, zoneRight, zoneTop, 4.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    Renderer::DrawLine(zoneRight, zoneTop, zoneRight, zoneBottom, 4.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    Renderer::DrawLine(zoneRight, zoneBottom, zoneLeft, zoneBottom, 4.0f, 0.0f, 0.0f, 0.0f, 1.0f);
    Renderer::DrawLine(zoneLeft, zoneBottom, zoneLeft, zoneTop, 4.0f, 0.0f, 0.0f, 0.0f, 1.0f);

    // ストライクゾーンを3x3で確認するための内側の線
    for (int i = 1; i <= 2; ++i)
    {
        const float verticalX = zoneLeft + zoneWidthPixels * static_cast<float>(i) / 3.0f;
        Renderer::DrawLine(verticalX, zoneTop, verticalX, zoneBottom, 2.0f, 0.0f, 0.0f, 0.0f, 0.75f);

        const float horizontalY = zoneTop + zoneHeightPixels * static_cast<float>(i) / 3.0f;
        Renderer::DrawLine(zoneLeft, horizontalY, zoneRight, horizontalY, 2.0f, 0.0f, 0.0f, 0.0f, 0.75f);
    }

    // 3D空間上の実際のストライクゾーン中心。3D描画側のDrawStrikeZone3Dと同じ基準点にする
    const Vector3 zoneCenter3D = { 0.0f, STRIKE_ZONE_CENTER_HEIGHT_METERS, STRIKE_ZONE_Z_METERS };
    // ミート操作パネルはカメラや打者の左右に依存しない捕手目線で統一する。
    const float horizontalSign = mouseMeet ? -1.0f : 1.0f;

    if (ShouldDrawPitchAimCross())
    {
        // 自動投球の準備中はこのブロックへ入らず、投球開始時に3D側と同時表示する
        const Vector3 target3D = GetAimCrossPosition3D();

        const float targetX = zoneCenterX + horizontalSign * (target3D.x - zoneCenter3D.x) * pixelsPerMeter;
        const float targetY = zoneCenterY - (target3D.y - zoneCenter3D.y) * pixelsPerMeter;

        // 狙い位置の赤い十字。3D側の十字サイズ0.18mも同じスケールでピクセルへ変換する
        const float targetCrossSizePixels = 0.18f * pixelsPerMeter;
        Renderer::DrawLine(targetX - targetCrossSizePixels, targetY, targetX + targetCrossSizePixels, targetY, 5.0f, 1.0f, 0.04f, 0.06f, 1.0f);
        Renderer::DrawLine(targetX, targetY - targetCrossSizePixels, targetX, targetY + targetCrossSizePixels, 5.0f, 1.0f, 0.04f, 0.06f, 1.0f);
    }



    // 黒点は打撃用の表示軌道。低めへの照準や遠近による大移動を除き、最後は赤十字へ一致させる。
    const BattingResult result = m_battingSystem.GetResult();
    const bool caughtPitch = m_isWaitingAfterPitch &&
        (result == BattingResult::TakenStrike || result == BattingResult::TakenBall ||
            result == BattingResult::SwingAndMiss);
    if (mouseMeet && !m_isReplayActive && !m_isBattedBallFlying && (m_isPitching || caughtPitch))
    {
        constexpr float BALL_MARKER_RADIUS_PIXELS = 6.0f;
        const Vector3 target = GetAimCrossPosition3D();
        const Vector3 release = GetReleasePoint3D();
        const float progress = std::clamp((m_rockState.position.z - release.z) /
            (std::max)(STRIKE_ZONE_Z_METERS - release.z, 0.001f), 0.0f, 1.0f);
        const char* pitchName = GetCurrentPitchSetting().name;
        const bool fastball = std::strcmp(pitchName, "FAST") == 0 || std::strstr(pitchName, "-FAST") != nullptr;

        // 予測軌道の中央とリリース→到達点の直線との差から曲がる方向を取る。
        // 単なる高低の狙い分けを除去し、フォークは下、スライダーはその投手の曲がる側へ動く。
        const Vector3 midpoint = GetTrajectoryPositionAtZ((release.z + STRIKE_ZONE_Z_METERS) * 0.5f);
        Vector3 offset = (midpoint - (release + target) * 0.5f) * 4.0f;
        offset.z = 0.0f;
        const float length = std::sqrt(LengthSquared(offset));
        const float maxOffset = fastball ? MEET_FAST_MARKER_MAX_OFFSET_METERS : MEET_BREAK_MARKER_MAX_OFFSET_METERS;
        if (length > maxOffset && length > 0.0001f) offset = offset * (maxOffset / length);
        const float movementProgress = fastball ? progress : std::clamp(
            (progress - MEET_BREAK_MARKER_START_PROGRESS) / (1.0f - MEET_BREAK_MARKER_START_PROGRESS), 0.0f, 1.0f);
        const float eased = movementProgress * movementProgress * (3.0f - 2.0f * movementProgress);
        const Vector3 markerPosition = target + offset * (1.0f - eased);
        const float ballX = zoneCenterX + horizontalSign * markerPosition.x * pixelsPerMeter;
        const float ballY = zoneCenterY - (markerPosition.y - zoneCenter3D.y) * pixelsPerMeter;
        // 黒いグリッドと重なっても判別できる細い白縁。ボール球はゾーン外にも表示する。
        Renderer::DrawFilledCircle(ballX, ballY, BALL_MARKER_RADIUS_PIXELS + 1.5f, 1.0f, 1.0f, 1.0f, 1.0f);
        Renderer::DrawFilledCircle(ballX, ballY, BALL_MARKER_RADIUS_PIXELS, 0.0f, 0.0f, 0.0f, 1.0f);
    }
}

void PitchDebugScene::DrawPlayerSelectorHud(float width, float height) const
{
    // 手動投球では矢印キーを投球照準へ使うため、この選手変更UIはA/Sの自動打撃2モードだけに表示する
    if (!m_pitchMode->UsesRandomPitchSelection())
    {
        return;
    }

    (void)height;
    constexpr float RIGHT_MARGIN = 24.0f;
    constexpr float PANEL_HEIGHT = 58.0f;
    constexpr float PANEL_Y = 24.0f;
    const float availableWidth = (std::max)(width - 2.0f * RIGHT_MARGIN, 280.0f);
    const float panelWidth = (std::min)(availableWidth, 370.0f);
    const float panelX = width - panelWidth - RIGHT_MARGIN;

    DrawScoreboardPanel(
        panelX,
        PANEL_Y,
        panelWidth,
        PANEL_HEIGHT,
        UI_STITCH_RED_R,
        UI_STITCH_RED_G,
        UI_STITCH_RED_B,
        0.95f);

    char playerLine[192] = {};
    std::snprintf(
        playerLine,
        sizeof(playerLine),
        "選手　%s",
        GetJapanesePlayerName(GetCurrentPlayerProfile().name));
    DrawText5x7(
        panelX + 16.0f,
        PANEL_Y + 7.0f,
        playerLine,
        2.0f,
        UI_CREAM_R,
        UI_CREAM_G,
        UI_CREAM_B,
        1.0f);

    const char* selectionGuide = nullptr;
    if (CanChangeSelectedPlayer())
    {
        selectionGuide = "← →：選手切替　Enter：勝負開始";
    }
    else if (m_isPlayerSelectionLocked)
    {
        selectionGuide = "打席中：選手変更不可　（一打席終了後に変更可能）";
    }
    else
    {
        // 打席終了直後の結果表示・リプレイ待ちでは、次の通常画面へ戻ってから変更を受け付ける
        selectionGuide = "打席終了：リプレイ終了後に選手変更可能";
    }
    DrawText5x7(
        panelX + 16.0f,
        PANEL_Y + 34.0f,
        selectionGuide,
        1.35f,
        m_isPlayerSelectionLocked ? 0.76f : 0.92f,
        m_isPlayerSelectionLocked ? 0.52f : 0.70f,
        m_isPlayerSelectionLocked ? 0.18f : 0.20f,
        1.0f);
}

void PitchDebugScene::DrawPitchTypeSelector(float width, float height) const
{
    // 高さは画面サイズに左右されないため、未使用のheightを明示して警告を防ぎます。
    (void)height;

    const size_t pitchSettingCount = GetPitchSettingCount();
    if (pitchSettingCount == 0)
    {
        return;
    }

    // 自動打撃では常時表示する選手パネルの下へ置き、球種公開後も2つのUIが重ならないようにする
    const float topMargin = m_pitchMode->UsesRandomPitchSelection() ? 78.0f : 24.0f;
    constexpr float SIDE_MARGIN = 24.0f;
    constexpr float PREFERRED_SLOT_WIDTH = 82.0f;
    constexpr float MINIMUM_SLOT_WIDTH = 30.0f;
    const float slotHeight = 32.0f;
    const float slotGap = 5.0f;

    const float pitchCount = static_cast<float>(pitchSettingCount);
    const float availableWidth = width - 2.0f * SIDE_MARGIN;
    const float widthAfterGaps = availableWidth - slotGap * (pitchCount - 1.0f);
    const float fittedSlotWidth = widthAfterGaps / pitchCount;

    // 球種が多い投手でも右端からはみ出さないよう、各タブの横幅を空き領域に合わせて自動調整します。
    const float slotWidth = (fittedSlotWidth < MINIMUM_SLOT_WIDTH)
        ? MINIMUM_SLOT_WIDTH
        : ((fittedSlotWidth < PREFERRED_SLOT_WIDTH) ? fittedSlotWidth : PREFERRED_SLOT_WIDTH);
    const float totalWidth = slotWidth * pitchCount + slotGap * (pitchCount - 1.0f);
    const float startX = (std::max)(SIDE_MARGIN, (width - totalWidth) * 0.5f);
    const float y = topMargin;

    for (size_t i = 0; i < pitchSettingCount; ++i)
    {
        const PitchSetting& setting = GetCurrentPitchSettings()[i];

        const float x = startX + static_cast<float>(i) * (slotWidth + slotGap);

        const bool isSelected = static_cast<int>(i) == m_pitchType;

        // 選択中は生成り、未選択は濃紺にして、ネオン発光ではなく紙のラインアップ表に近い強弱を付けます。
        Renderer::DrawFilledRect(
            x,
            y,
            slotWidth,
            slotHeight,
            isSelected ? UI_CREAM_R : UI_NAVY_R,
            isSelected ? UI_CREAM_G : UI_NAVY_G,
            isSelected ? UI_CREAM_B : UI_NAVY_B,
            isSelected ? 0.98f : 0.88f);
        Renderer::DrawFilledRect(x, y + slotHeight - 4.0f, slotWidth, 4.0f, setting.r, setting.g, setting.b, 1.0f);
        Renderer::DrawLine(x, y, x + slotWidth, y, 1.0f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, isSelected ? 1.0f : 0.45f);

        char pitchSlotLabel[64] = {};
        if (i < 9)
        {
            std::snprintf(
                pitchSlotLabel,
                sizeof(pitchSlotLabel),
                "%d %s",
                static_cast<int>(i) + 1,
                GetJapanesePitchName(setting.name));
        }
        else
        {
            std::snprintf(pitchSlotLabel, sizeof(pitchSlotLabel), "%s", GetJapanesePitchName(setting.name));
        }

        // 長い日本語球種名は枠内へ自動縮小し、隣の球種タブへはみ出さないようにします。
        constexpr float MAX_LABEL_SCALE = 1.15f;
        const float measuredLabelWidth = Renderer::MeasureTextUtf8(pitchSlotLabel, MAX_LABEL_SCALE * 7.0f);
        const float labelScale = (measuredLabelWidth > slotWidth - 10.0f)
            ? MAX_LABEL_SCALE * (slotWidth - 10.0f) / measuredLabelWidth
            : MAX_LABEL_SCALE;
        DrawText5x7(
            x + 5.0f,
            y + 7.0f,
            pitchSlotLabel,
            labelScale,
            isSelected ? UI_NAVY_R : UI_CREAM_R,
            isSelected ? UI_NAVY_G : UI_CREAM_G,
            isSelected ? UI_NAVY_B : UI_CREAM_B,
            1.0f);
    }
}

void PitchDebugScene::DrawProgressMeter(float width, float height) const
{
    const float meterX = 34.0f;

    const float meterY = height - 52.0f;

    const float meterWidth = width * 0.22f;

    const float meterHeight = 12.0f;
    Renderer::DrawFilledRect(meterX, meterY, meterWidth, meterHeight, 0.16f, 0.18f, 0.22f, 1.0f);
    Renderer::DrawFilledRect(meterX, meterY, meterWidth * GetProgress(), meterHeight, 0.9f, 0.28f, 0.36f, 1.0f);
}

void PitchDebugScene::DrawPhysicsPanel(float width, float height, const PitchSetting& setting) const
{
    // 右側のスコアボード型パネルに、現在選択中の球種とボール物理パラメータを表示します。
    const float panelWidth = 230.0f;

    // 初速/終速、投手利き腕、リリース高さ、SSW/バタつき/ナックル表示を入れるため、数値行が収まる高さにする
    const float panelHeight = 460.0f;
    // Windows.h由来のmax/minマクロと衝突しないよう、三項演算子で位置を決めている
    const float desiredX = width - panelWidth - 24.0f;

    const float desiredY = height - panelHeight - 76.0f;

    const float x = (desiredX > 18.0f) ? desiredX : 18.0f;

    const float y = (desiredY < 118.0f) ? desiredY : 118.0f;

    // 計測値は装飾色の多いカードではなく、球場の速度計・球種表示をまとめた一枚のスコアボードとして描きます。
    DrawScoreboardPanel(
        x,
        y,
        panelWidth,
        panelHeight,
        UI_STITCH_RED_R,
        UI_STITCH_RED_G,
        UI_STITCH_RED_B,
        0.93f);
    Renderer::DrawFilledRect(x + 6.0f, y, panelWidth - 6.0f, 4.0f, setting.r, setting.g, setting.b, 1.0f);

    char line[128] = {};
    const char* displayedPitchName = GetJapanesePitchName(setting.name);
    constexpr float PITCH_TITLE_MAX_SCALE = 3.0f;
    const float pitchTitleWidth = Renderer::MeasureTextUtf8(displayedPitchName, PITCH_TITLE_MAX_SCALE * 7.0f);
    const float pitchTitleScale = (pitchTitleWidth > panelWidth - 28.0f)
        ? PITCH_TITLE_MAX_SCALE * (panelWidth - 28.0f) / pitchTitleWidth
        : PITCH_TITLE_MAX_SCALE;
    DrawText5x7(x + 14.0f, y + 14.0f, displayedPitchName, pitchTitleScale, setting.r, setting.g, setting.b, 1.0f);

    std::snprintf(line, sizeof(line), "初速　%3.0f km/h", GetPitchInitialSpeedKmh(setting));
    DrawText5x7(x + 14.0f, y + 48.0f, line, 2.0f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 1.0f);

    // 終速。finalSpeedKmhの指定を反映したRK4予測軌道から、捕手到達時の実速度を表示する
    std::snprintf(line, sizeof(line), "終速　%3.0f km/h", GetDisplayedFinalSpeedKmh(setting));
    DrawText5x7(x + 14.0f, y + 72.0f, line, 2.0f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 1.0f);

    std::snprintf(line, sizeof(line), "回転数　%4.0f rpm", setting.physics.spinRateRpm);
    DrawText5x7(x + 14.0f, y + 96.0f, line, 2.0f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 1.0f);

    // 1秒あたりの回転数
    // rpmは1分間の回転数なので、60で割ると実際に1秒で何回転しているかが分かる
    std::snprintf(line, sizeof(line), "毎秒 %.1f回転", setting.physics.spinRateRpm / 60.0f);
    DrawText5x7(x + 140.0f, y + 100.0f, line, 1.0f, 0.70f, 0.71f, 0.65f, 1.0f);

    // 回転効率。総回転数のうち、マグヌス効果に使える有効回転の割合を表示する
    std::snprintf(line, sizeof(line), "回転効率　%3.0f%%", std::clamp(setting.physics.spinEfficiency, 0.0f, 1.0f) * 100.0f);
    DrawText5x7(x + 14.0f, y + 120.0f, line, 2.0f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 1.0f);

    // 実際に物理計算へ使っている回転軸角度
    // 左投手では横方向を自動ミラーした後の角度を表示し、設定値と挙動のズレを見つけやすくする
    std::snprintf(line, sizeof(line), "回転軸　%3.0f度", GetPitcherAdjustedMovementAngleDegrees(setting.physics.spinAxisDegrees));
    DrawText5x7(x + 14.0f, y + 144.0f, line, 2.0f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 1.0f);

    std::snprintf(line, sizeof(line), "横変化　%+4.0f px", setting.physics.horizontalBreakPixels);
    DrawText5x7(x + 14.0f, y + 168.0f, line, 2.0f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 1.0f);

    std::snprintf(line, sizeof(line), "縦変化　%+3.0f px", setting.physics.verticalBreakPixels);
    DrawText5x7(x + 14.0f, y + 192.0f, line, 2.0f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 1.0f);

    std::snprintf(line, sizeof(line), "重力　%4.0f", setting.physics.gravityPixelsPerSecondSq);
    DrawText5x7(x + 14.0f, y + 216.0f, line, 2.0f, 0.70f, 0.71f, 0.65f, 0.95f);

    // 距離、初速、終速、空気抵抗、変化量をRK4で反映したあと、実際に投球アニメーションへ使っている秒数を表示する
    std::snprintf(line, sizeof(line), "到達時間　%4.2f秒", (std::max)(m_pitchDurationSeconds, 0.0f));
    DrawText5x7(x + 14.0f, y + 240.0f, line, 2.0f, 0.70f, 0.71f, 0.65f, 0.95f);

    std::snprintf(line, sizeof(line), "投手　%s", GetPitcherThrowHandLabel());
    DrawText5x7(x + 14.0f, y + 264.0f, line, 2.0f, 0.70f, 0.71f, 0.65f, 0.95f);

    // 投手板中心から見た現在球種のリリースポイント横ズレ
    std::snprintf(line, sizeof(line), "リリース横　%+4.2f m", GetPitcherReleaseSideOffsetX());
    DrawText5x7(x + 14.0f, y + 288.0f, line, 2.0f, 0.70f, 0.71f, 0.65f, 0.95f);

    std::snprintf(line, sizeof(line), "リリース高　%4.2f m", GetCurrentReleaseHeightMeters());
    DrawText5x7(x + 14.0f, y + 312.0f, line, 2.0f, 0.70f, 0.71f, 0.65f, 0.95f);

    // 現在の球種に入っているシームシフトウェイク係数
    std::snprintf(line, sizeof(line), "縫い目効果　%.3f", m_rockParameters.seamShiftedWakeCoefficient * m_rockParameters.seamShiftedWakeStability);
    DrawText5x7(x + 14.0f, y + 336.0f, line, 2.0f, 0.70f, 0.71f, 0.65f, 0.95f);

    // 現在の球種に入っているバタつき効果係数
    std::snprintf(line, sizeof(line), "微振動　%.3f", m_rockParameters.flutterCoefficient * m_rockParameters.flutterStability);
    DrawText5x7(x + 14.0f, y + 360.0f, line, 2.0f, 0.70f, 0.71f, 0.65f, 0.95f);

    // 現在の球種に入っているナックル後流係数
    std::snprintf(line, sizeof(line), "ナックル効果　%.3f", m_rockParameters.knuckleWakeCoefficient);
    DrawText5x7(x + 14.0f, y + 384.0f, line, 2.0f, 0.70f, 0.71f, 0.65f, 0.95f);

    std::snprintf(line, sizeof(line), "選手　%s", GetJapanesePlayerName(GetCurrentPlayerProfile().name));
    DrawText5x7(x + 14.0f, y + 408.0f, line, 1.6f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 1.0f);

    std::snprintf(line, sizeof(line), "投球モード　%s", m_pitchMode->GetDisplayName());
    DrawText5x7(x + 14.0f, y + 432.0f, line, 2.0f, 0.70f, 0.71f, 0.65f, 0.95f);
}

void PitchDebugScene::DrawFieldLabels(float, float) const
{
    // 旧球場の守備壁・床ゾーン用ラベルは表示しない。
}

float PitchDebugScene::GetHomeRunCelebrationAge() const
{
    if (!m_homeRunCelebrationStarted) return 10.0f;
    if (!m_isReplayActive) return m_homeRunCelebrationAge;
    if (m_homeRunReplayEventTime < 0 || m_replayPlaybackTimeSeconds < m_homeRunReplayEventTime) return 10.0f;
    return m_replayPlaybackTimeSeconds - m_homeRunReplayEventTime;
}

void PitchDebugScene::DrawHomeRunCelebration(float width, float height) const
{
    const float age = GetHomeRunCelebrationAge();
    if (!m_feedbackEnabled || age >= 3.2f) return;
    const float fade = std::clamp((3.2f - age) / 0.6f, 0.0f, 1.0f);
    const float enter = 1.0f - std::exp(-age * 18.0f);
    // 初撃は端だけを光らせ、打球の進行方向を白い全画面フラッシュで隠さない。
    for (int i = 0; i < 16; ++i)
    {
        const float alpha = std::exp(-age * 5.0f) * (1.0f - i / 16.0f) * 0.22f;
        Renderer::DrawFilledRect(i * 5.0f, 0, 5, height, 1, 0.69f, 0.12f, alpha);
        Renderer::DrawFilledRect(width - (i + 1) * 5.0f, 0, 5, height, 1, 0.69f, 0.12f, alpha);
    }
    // 固定個数・固定乱数の花火。毎フレーム生成せず時刻から位置を求める。
    for (int burst = 0; burst < 4; ++burst)
    {
        const float t = age - burst * 0.19f;
        if (t < 0 || t > 1.8f) continue;
        const float cx = width * (burst % 2 == 0 ? 0.18f : 0.82f);
        const float cy = height * (burst < 2 ? 0.25f : 0.38f);
        for (int ray = 0; ray < 22; ++ray)
        {
            const float a = ray * 6.2831853f / 22 + burst * 0.35f;
            const float speed = 45.0f + (ray * 17 % 65);
            const float r = speed * t;
            const float drop = 25 * t * t;
            Renderer::DrawLine(cx + std::cos(a) * r, cy + std::sin(a) * r + drop,
                cx + std::cos(a) * (r + 7), cy + std::sin(a) * (r + 7) + drop,
                2.3f, 1, ray % 3 == 0 ? 0.96f : 0.70f, 0.24f, (1 - t / 1.8f) * fade);
        }
    }
    const float panelW = (std::min)(width - 80, 620.0f);
    const float x = (width - panelW) * 0.5f;
    const float y = height * 0.18f + (1 - enter) * 24;
    Renderer::DrawSprite(x, y, panelW, 146, m_assets.GetScoreboardTexture(), 1, 1, 1, fade);
    Renderer::DrawFilledRect(x, y, panelW * enter, 4, 1, 0.74f, 0.18f, fade);
    Renderer::DrawFilledRect(x, y + 143, panelW, 3, 1, 0.74f, 0.18f, fade);
    const char* eyebrow = m_homeRunCalledAtContact ? "確信の一打 / NO DOUBT" : "フェンスを越えた！";
    const auto centered = [&](const char* text, float py, float size, float r, float g, float b) {
        const float tx = (width - Renderer::MeasureTextUtf8(text, size)) * 0.5f;
        Renderer::DrawTextUtf8(tx + 2, py + 3, text, size, 0, 0, 0, fade * 0.6f);
        Renderer::DrawTextUtf8(tx, py, text, size, r, g, b, fade);
    };
    centered(eyebrow, y + 15, 15, 0.91f, 0.93f, 0.96f);
    centered("HOME RUN", y + 37, 58, 1, 0.78f, 0.22f);
    centered("ホームラン", y + 108, 21, 1, 0.97f, 0.86f);
}

void PitchDebugScene::DrawPitchChoiceButtons() const
{
    const float scale = SelectionUi::Scale();
    const size_t pitchCount = GetPitchSettingCount();
    for (size_t i = 0; i < pitchCount; ++i)
    {
        const auto rect = SelectionUi::PitchChoice(i,pitchCount,IsNineGridPractice());
        const bool selected = static_cast<int>(i) == m_pitchType;
        const float glow = SelectionUi::Hover(rect) ? 1.0f : 0.0f;
        SelectionUi::TitleButtonFrame(rect,scale,glow,selected);
        const float font = (std::min)(16*scale,rect.h*.75f);
        Renderer::DrawTextUtf8(rect.x+9*scale,rect.y+(rect.h-font)*.5f,
            GetPitchWheelLabel(GetCurrentPitchSettings()[i].name),font,
            selected ? .04f : 1.0f,selected ? .18f : 1.0f,selected ? .15f : 1.0f);
    }
}

void PitchDebugScene::DrawStrikeout() const
{
    const Vector3 release = GetReleasePoint3D();
    Camera pitcherCamera = GetCamera();
    pitcherCamera.SetPosition(release + Vector3{0,.10f,.15f});
    pitcherCamera.SetTarget({0, StrikeoutBoard::CenterHeight, STRIKE_ZONE_Z_METERS});
    pitcherCamera.SetFieldOfView(19.0f);
    Renderer::SetCamera(pitcherCamera);
    DrawSimpleField3D();
    if (CanChangeSelectedPlayer())
    {
        BaseballFieldRenderer::DrawNets(STRIKE_ZONE_Z_METERS, m_centerActivity);
        DrawPlayerSelectionOverlay(Renderer::GetScreenWidth(),Renderer::GetScreenHeight());
        return;
    }
    constexpr Vector3 boardOrigin{0,0,STRIKE_ZONE_Z_METERS};
    const auto drawBox = [&](const StrikeoutBoard::Box& box, float r, float g, float b) {
        Renderer::DrawCube(boardOrigin+box.center,box.size,r,g,b,1);
    };
    for (const auto& foot : StrikeoutBoard::Feet)
        drawBox(foot,.12f,.12f,.13f);
    for (const auto& bar : StrikeoutBoard::OuterFrame)
        drawBox(bar,.85f,.055f,.045f);
    for (int i = 0; i < StrikeoutBoard::PanelCount; ++i)
    {
        const bool flashing = (m_strikeoutPanelMask & (1u << i)) && m_strikeoutFlashTime > 0;
        if (m_strikeoutHit[i] && (!flashing || static_cast<int>(m_strikeoutFlashTime*14)%2 == 0))
        {
            // 番号が消えた後も、ボールを受ける無地の裏板を見せる。
            drawBox(StrikeoutBoard::Panel(i,true),.047f,.053f,.065f);
            continue;
        }
        const auto panel = StrikeoutBoard::Panel(i,false);
        drawBox(panel,flashing?.90f:.07f,flashing?.48f:.08f,.10f);
        const char number[] = {static_cast<char>('1'+i),0};
        Renderer::DrawPanelText3D(boardOrigin+Vector3{panel.center.x,panel.center.y,.002f},
            .16f,.19f,number,1,.84f,.26f,true);
    }
    if (m_showMatchResults)
    {
        BaseballFieldRenderer::DrawNets(STRIKE_ZONE_Z_METERS, m_centerActivity);
        DrawMatchResults();
        return;
    }
    if (m_isPractice)
    {
        const bool straight = std::strstr(GetCurrentPitchSetting().name, "FAST") != nullptr;
        for (size_t i = 1; i < m_rockTrajectory.size(); ++i)
        {
            const Vector3 from = m_rockTrajectory[i-1].position;
            Vector3 to = m_rockTrajectory[i].position;
            if (from.z >= STRIKE_ZONE_Z_METERS) break;
            if (HasCrossedStrikeZonePlane(from,to))
                to = InterpolateToStrikeZonePlane(from,to,GetStrikeZoneCrossingRatio(from,to));
            Renderer::DrawDebugLine3D(from,to,straight ? 1.f : .60f,1.f,straight ? 1.f : .10f,1.f);
        }
    }
    const Vector3 aim = GetRockTargetPoint3D() + Vector3{0, 0, -0.07f};
    const float halfSize = STRIKEOUT_AIM_SIZE_METERS * 0.5f;
    const Vector3 horizontalArm{halfSize, 0, 0};
    const Vector3 verticalArm{0, halfSize, 0};
    Renderer::DrawDebugLine3D(aim - horizontalArm, aim + horizontalArm, 1, .12f, .10f, 1);
    Renderer::DrawDebugLine3D(aim - verticalArm, aim + verticalArm, 1, .12f, .10f, 1);
    DrawPitchEffects(pitcherCamera);
    if (m_isPitching) DrawRockModel3D(GetCurrentPitchSetting());
    BaseballFieldRenderer::DrawNets(STRIKE_ZONE_Z_METERS, m_centerActivity);

    const float scale = SelectionUi::Scale();
    const auto inset = SelectionUi::StrikeoutCamera();
    Renderer::DrawFilledRect(inset.x-2*scale,inset.y-2*scale,inset.w+4*scale,inset.h+4*scale,.75f,.48f,.20f,1);
    Renderer::DrawFilledRect(inset.x,inset.y,inset.w,inset.h,.065f,.10f,.14f,1);
    Renderer::ClearDepth();
    Camera front = pitcherCamera;
    front.SetPosition({0, 1.45f, release.z+4.3f});
    front.SetTarget({0, 1.45f, release.z});
    front.SetFieldOfView(46.0f);
    Renderer::SetViewport(inset.x,inset.y,inset.w,inset.h);
    Renderer::SetCamera(front);
    DrawPitchingMachine3D(1.0f);
    if (m_isPitching) DrawRockModel3D(GetCurrentPitchSetting());
    Renderer::ResetViewport();
    Renderer::SetCamera(pitcherCamera);
    Renderer::DrawTextUtf8(inset.x,inset.y-24*scale,"ピッチングマシン正面",17*scale);

    const auto heading = SelectionUi::Box(-620,-317,0,0);
    Renderer::DrawTextUtf8(heading.x,heading.y,m_isPractice ? "ストラックアウト練習" : "ストラックアウト",26*scale);
    Renderer::DrawTextUtf8(heading.x,heading.y+36*scale,
        GetJapanesePlayerName(GetCurrentPlayerProfile().name),19*scale);
    Renderer::DrawTextUtf8(inset.x,inset.y+177*scale,"球種選択",17*scale);
    DrawPitchChoiceButtons();
    const int hits = static_cast<int>(std::count(m_strikeoutHit.begin(),m_strikeoutHit.end(),true));
    char score[64];
    if (m_isPractice) std::snprintf(score,sizeof(score),"%d 点   /   %d・9 枚   /   %d 球",m_score,hits,m_matchPitchNumber);
    else std::snprintf(score,sizeof(score),"%d 点   /   %d・9 枚   /   %d・%d 球",m_score,hits,m_matchPitchNumber,STRIKEOUT_PITCH_LIMIT);
    SelectionUi::Center(score,-310,29);
    SelectionUi::Center("球種をクリック   WASD 照準   「投げる」／SPACE で投球",282,17);
    SelectionUi::Center(m_soundEnabled
        ? "変化球で命中すると ＋5点   R リセット   F3 音 ON"
        : "変化球で命中すると ＋5点   R リセット   F3 音 OFF",310,16);
    if (m_isAtBatEndActive)
    {
        DrawAtBatEndLabel(Renderer::GetScreenWidth(), Renderer::GetScreenHeight());
        return;
    }

    const auto throwButton = SelectionUi::StrikeoutThrowButton();
    const bool enabled = CanStartStrikeoutPitch();
    const bool hovered = enabled && SelectionUi::Hover(throwButton);
    const float opacity = enabled ? 1.0f : 0.55f;
    Renderer::DrawFilledRect(throwButton.x, throwButton.y, throwButton.w, throwButton.h,
        hovered ? 0.41f : 0.27f, 0.075f, 0.095f, 0.97f);
    const auto drawEdge = [&](float x0, float y0, float x1, float y1) {
        Renderer::DrawLine(x0, y0, x1, y1, 1.5f * scale,
            hovered ? 0.97f : 0.72f, hovered ? 0.56f : 0.34f, 0.40f, opacity);
    };
    const float right = throwButton.x + throwButton.w;
    const float bottom = throwButton.y + throwButton.h;
    drawEdge(throwButton.x, throwButton.y, right, throwButton.y);
    drawEdge(throwButton.x, bottom, right, bottom);
    drawEdge(throwButton.x, throwButton.y, throwButton.x, bottom);
    drawEdge(right, throwButton.y, right, bottom);
    constexpr const char* label = "投げる";
    const float font = 26.0f * scale;
    const float textWidth = Renderer::MeasureTextUtf8(label, font);
    Renderer::DrawTextUtf8(throwButton.x + (throwButton.w - textWidth) * 0.5f,
        throwButton.y + (throwButton.h - font) * 0.5f, label, font, 1.0f, 0.94f, 0.92f, opacity);
}

void PitchDebugScene::DrawMatchResults() const
{
    const float scale = SelectionUi::Scale();
    Renderer::DrawFilledRect(0,0,Renderer::GetScreenWidth(),Renderer::GetScreenHeight(),.015f,.04f,.045f,.82f);
    const auto panel = SelectionUi::Box(-480,-306,960,626);
    const auto& frame = m_assets.GetResultFrameTexture();
    if (frame.shaderResourceView)
        Renderer::DrawSprite(panel.x,panel.y,panel.w,panel.h,&frame);
    else
        DrawScoreboardPanel(panel.x,panel.y,panel.w,panel.h,.74f,.48f,.18f,.98f);
    const bool ladderClear = m_isLadder && m_score >= LADDER_POINTS_PER_PITCHER;
    const char* heading = m_isStrikeout ? "ストラックアウト リザルト" : "打撃リザルト";
    if (m_isLadder) heading = ladderClear ? "投手勝ち抜き　クリア！" : "投手勝ち抜き　挑戦終了";
    if (IsQuiz()) heading = IsZoneQuiz() ? "ストライク・ボール見極め リザルト" : "球種当てクイズ リザルト";
    SelectionUi::Center(heading,-284,32);
    SelectionUi::Center(GetJapanesePlayerName(GetCurrentPlayerProfile().name),-235,22);
    char summary[96];
    std::snprintf(summary,sizeof(summary),"合計  %d 点     %zu / %d 球",m_score,m_completedPitchHistory.size(),
        m_isStrikeout ? STRIKEOUT_PITCH_LIMIT : MATCH_PITCH_LIMIT);
    if (m_isLadder) std::snprintf(summary,sizeof(summary),"%zu人抜き　%d / %d 点",
        m_ladderStage + (ladderClear ? 1 : 0), m_score, LADDER_POINTS_PER_PITCHER);
    if (IsQuiz())
        std::snprintf(summary,sizeof(summary),"%d問中%d問正解",QuizLength(),m_quizCorrectCount);
    SelectionUi::Center(summary,IsQuiz() ? -84 : -190,32);
    if (m_isStrikeout && HasClearedStrikeoutBoard())
        SelectionUi::Center("全パネルクリア！",-147,21);

    const auto drawText = [scale](float x,float y,const char* value,float font) {
        const auto pos = SelectionUi::Box(x,y,0,0);
        Renderer::DrawTextUtf8(pos.x,pos.y,value,font*scale,.96f,.94f,.84f);
    };
    if (IsQuiz())
    {
        std::snprintf(summary,sizeof(summary),"正答率 %d%%",100*m_quizCorrectCount/QuizLength());
        SelectionUi::Center(summary,4,42);
    }
    else if (m_isLadder)
    {
        for (size_t i = 0; i <= m_ladderStage; ++i)
        {
            const auto& player = PitchCatalog::GetPlayerProfile(m_ladderPitchers[i]);
            char label[128];
            std::snprintf(label,sizeof(label),"%zu人目　%s（%zu球種）",i+1,GetJapanesePlayerName(player.name),player.pitchCount);
            drawText(-420.f + (i % 2)*430.f, -105.f + (i / 2)*58.f,label,20);
        }
    }
    else for (int column = 0; column < 2; ++column)
    {
        const float x = -442.0f + column*456.0f;
        drawText(x+12,-120,"球",17);
        drawText(x+62,-120,"球種",17);
        drawText(x+290,-120,"結果",17);
        drawText(x+390,-120,"得点",17);
        const int rows = m_isStrikeout ? 8 : 5;
        for (int row = 0; row < rows; ++row)
        {
            const size_t index = column*rows+row;
            if (index >= m_completedPitchHistory.size()) break;
            const auto& pitch = m_completedPitchHistory[index];
            const float y = -84.0f + row*(m_isStrikeout ? 35.0f : 51.0f);
            const auto stripe = SelectionUi::Box(x,y-7,428,m_isStrikeout ? 31.0f : 42.0f);
            Renderer::DrawFilledRect(stripe.x,stripe.y,stripe.w,stripe.h,.14f,.23f,.34f,row%2 ? .48f : .74f);
            char number[16], points[16];
            std::snprintf(number,sizeof(number),"%02zu",index+1);
            std::snprintf(points,sizeof(points),"%d",pitch.points);
            drawText(x+12,y,number,17);
            drawText(x+62,y,GetJapanesePitchName(pitch.pitch.c_str()),17);
            const float resultWidth = Renderer::MeasureTextUtf8(pitch.result.c_str(),16*scale);
            const float resultFont = 16*(std::min)(1.0f,94*scale/(std::max)(resultWidth,1.0f));
            drawText(x+290,y,pitch.result.c_str(),resultFont);
            drawText(x+390,y,points,17);
        }
    }
    const char* labels[] = {"タイトルへ",m_isLadder ? "対戦準備へ" : "選手選択へ","リトライ"};
    for (int i = 0; i < 3; ++i)
    {
        const auto button = SelectionUi::ResultAction(i);
        SelectionUi::TitleButtonFrame(button,scale,SelectionUi::Hover(button) ? 1.0f : 0.0f);
        const float font = 25*scale;
        const float width = Renderer::MeasureTextUtf8(labels[i],font);
        Renderer::DrawTextUtf8(button.x+(button.w-width)*.5f,button.y+(button.h-font)*.5f,labels[i],font);
    }
}

void PitchDebugScene::DrawPlayerSelectionOverlay(float width,float height) const
{
    Renderer::DrawFilledRect(0,0,width,height,.015f,.035f,.055f,.42f);
    const auto panel=SelectionUi::Box(-420,-200,840,410);
    Renderer::DrawFilledRect(panel.x,panel.y,panel.w,panel.h,.025f,.09f,.13f,.93f);
    SelectionUi::Center(m_isLadder ? "投手勝ち抜き　最初の対戦投手" : m_isStrikeout ? "投手を選択" : "対戦投手を選択",-165,26);
    SelectionUi::Center(GetJapanesePlayerName(GetCurrentPlayerProfile().name),-90,40);
    SelectionUi::Center(PlayerPitchDescriptions::Get(GetCurrentPlayerProfile().name),-20,20);
    char number[64];std::snprintf(number,sizeof(number),"%d / %zu",m_playerIndex+1,PitchCatalog::GetPlayerProfileCount());
    if (m_isLadder)
    {
        std::snprintf(number,sizeof(number),"%zu球種　%d球以内に%d点で突破",GetPitchSettingCount(),MATCH_PITCH_LIMIT,LADDER_POINTS_PER_PITCHER);
        SelectionUi::Center(number,55,20);
    }
    else
    {
        SelectionUi::Center(number,55,20);
        SelectionUi::Button(SelectionUi::Previous(),"←");
        SelectionUi::Button(SelectionUi::Next(),"→");
    }
    const bool supportsBeginner = !IsQuiz() && m_battingControlMode == BattingControlMode::NineGrid;
    if (m_isRealSpeedMode && !IsZoneQuiz()) SelectionUi::Center(m_isBeginnerMode
        ? "リアルスピード / 初心者ON：球種表示あり"
        : "リアルスピード / 初心者OFF：球種表示なし",-125,18);
    SelectionUi::Button(SelectionUi::Start(),"始める");
    if (supportsBeginner) SelectionUi::Button(SelectionUi::Beginner(),
        m_isBeginnerMode ? "初心者モード：ON" : "初心者モード：OFF",m_isBeginnerMode,true);
}
void PitchDebugScene::DrawBatterSelectionOverlay(float width,float height) const
{
    Renderer::DrawFilledRect(0,0,width,height,.015f,.035f,.055f,.42f);
    const auto panel=SelectionUi::Box(-420,-200,840,410);
    Renderer::DrawFilledRect(panel.x,panel.y,panel.w,panel.h,.025f,.09f,.13f,.93f);
    SelectionUi::Center("打席を選択",-150,32);
    SelectionUi::Center(IsZoneQuiz() ? "投球を見て、ストライクかボールを選ぼう" : m_isRealSpeedMode ? (m_isBeginnerMode
        ? "初心者ON：球種表示あり / クリックで照準"
        : "初心者OFF：球種表示なし / クリックで照準") :
        m_isBeginnerMode ? "初心者モード / 球種は自動選択・WASDで枠を移動" : "クリックして勝負開始",-100,18);
    SelectionUi::Button(SelectionUi::Right(),"右打席");
    SelectionUi::Button(SelectionUi::Left(),"左打席");
}
void PitchDebugScene::DrawBroadcastHud(float width, float height) const
{
    const auto text = [](float x, float y, const char* value, float size, bool paper = false) {
        Renderer::DrawTextUtf8(x, y, value, size, paper ? 0.17f : 0.96f, paper ? 0.21f : 0.93f, paper ? 0.17f : 0.81f);
    };
    char line[256]{};
    // 球場の吊り下げスコア板。得点だけは差し替え式の黒い数字板にする。
    Renderer::DrawSprite(22, 20, 364, 110, m_assets.GetScoreboardTexture());
    text(38, 31, "BATTING CENTER", 12);
    Renderer::DrawFilledRect(38, 54, 75, 62, 0.015f, 0.035f, 0.025f, 1);
    std::snprintf(line, sizeof(line), "%02d", m_score);
    text(48, 58, line, 37);
    text(121, 79, "得点", 13);
    const char* labels[] = {"B", "S", "O"};
    const int counts[] = {m_ballCount, m_strikeCount, m_outCount};
    if (m_pitchMode->UsesRandomPitchSelection())
    {
        if (m_isLadder) std::snprintf(line,sizeof(line),"目標 %d 点",LADDER_POINTS_PER_PITCHER);
        else if (m_isPractice) std::snprintf(line, sizeof(line), "練習  %d 球", m_matchPitchNumber);
        else std::snprintf(line, sizeof(line), "%d / %d 球", m_matchPitchNumber, MATCH_PITCH_LIMIT);
        text(164, 61, line, 17);
    }
    else for (int row = 0; row < 3; ++row)
    {
        text(171, 48 + row * 22.0f, labels[row], 14);
        for (int dot = 0; dot < (row == 0 ? 3 : 2); ++dot)
        {
            const bool on = dot < counts[row];
            Renderer::DrawFilledCircle(201 + dot * 19.0f, 59 + row * 22.0f, 6.5f, 0.02f, 0.035f, 0.025f, 1);
            Renderer::DrawFilledCircle(201 + dot * 19.0f, 59 + row * 22.0f, 4.5f,
                on ? (row == 0 ? 0.37f : 1.0f) : 0.12f, on ? (row == 2 ? 0.25f : 0.80f) : 0.19f, on ? 0.20f : 0.13f, 1);
        }
    }
    text(282, 63, "看板得点", 14);
    text(280, 87, "1 / 2 / 3 / 10", 12);
    // 選手名は紙の名札。スコア板とは材質・縦幅を変え、同形カードの反復を避ける。
    const float px = width - 324;
    Renderer::DrawSprite(px, 24, 302, 89, m_assets.GetPaperTexture());
    text(px + 17, 34, "本日の対戦投手", 12, true);
    text(px + 17, 51, GetJapanesePlayerName(GetCurrentPlayerProfile().name), 23, true);
    if (ShouldRevealPitchInformation())
        std::snprintf(line, sizeof(line), "%s  %.0f km/h", GetJapanesePitchName(GetCurrentPitchSetting().name), GetPitchInitialSpeedKmh(GetCurrentPitchSetting()));
    else std::snprintf(line, sizeof(line), "%s", CanChangeSelectedPlayer() ? "← → 選手変更" : "球種は打撃後に公開");
    text(px + 17, 86, line, 13, true);
    Renderer::DrawSprite(px, 119, 302, 270, m_assets.GetPaperTexture());
    text(px + 17, 129, "投球履歴", 16, true);
    for(size_t i=0;i<m_completedPitchHistory.size();++i) {
        std::snprintf(line,sizeof(line),"%2d：%s",((m_isPractice || m_isLadder) ? m_matchPitchNumber - static_cast<int>(m_completedPitchHistory.size()) : 0) + static_cast<int>(i+1),
            GetJapanesePitchName(m_completedPitchHistory[i].pitch.c_str()));
        text(px + 17, 155 + static_cast<float>(i)*22, line, 16, true);
    }

    // 的の凡例は細い看板一本。右下には大きなカードを置かない。
    const float scoreKeyY = height - 87 - 22*SelectionUi::Scale();
    Renderer::DrawSprite(width - 392, scoreKeyY, 370, 38, m_assets.GetScoreboardTexture());
    text(width - 377, scoreKeyY + 11, "看板命中：HIT +1 / 2B +2 / 3B +3 / HR +10", 13);
    Renderer::DrawFilledRect(0, height - 33, width, 33, 0.025f, 0.07f, 0.045f, 0.95f);
    text(22, height - 25, m_canSkipAfterFarWall && !m_isReplayActive && !m_isAtBatEndActive
        ? (!m_isPractice && !m_isLadder && m_pitchMode->UsesRandomPitchSelection() && m_matchPitchNumber >= MATCH_PITCH_LIMIT
            ? "ENTER / 左クリック：最終結果へ" : "ENTER / 左クリック：次の投球へ")
        : IsManualRearView() ? "後方視点　WASD 上下左右移動　Home カメラ位置リセット　SPACE 投球　P 視点切替" :
        !m_pitchMode->UsesRandomPitchSelection() ? "B/N 選手   矢印 投球位置   X 打撃   SPACE 投球   P 視点切替   捕手視点は WASD 移動   F4 マシン表示切替" :
        m_isRealSpeedMode ? "リアルスピード   左クリック 照準   投球開始から指定可能 / スイングは自動" :
        m_isBeginnerMode ? "初心者モード   WASD 打撃枠   球種選択・スイングは自動" :
        "WASD 打撃枠   左クリック 球種   右クリック 見送り   SHIFT 視点", 13);
    std::snprintf(line, sizeof(line), "F1 分析   F2 演出 %s   F3 音 %s", m_feedbackEnabled ? "ON" : "OFF", m_soundEnabled ? "ON" : "OFF");
    text(width - Renderer::MeasureTextUtf8(line, 12) - 22 - 158*SelectionUi::Scale(), height - 24, line, 12);
}

void PitchDebugScene::DrawAtBatEndLabel(float width, float height) const
{
    DrawGrowingLabel("終了！", m_atBatEndTimer, width, height, 1.0f, 0.85f, 0.35f);
}

void PitchDebugScene::DrawPitchCallLabel(float width, float height) const
{
    // 打球結果やリプレイでは出さず、捕手到達後の確定した判定を表示する。
    if (!m_isWaitingAfterPitch || m_isPitching || m_isReplayActive ||
        m_pitchArrivedTimer >= AT_BAT_END_GROW_SECONDS + AT_BAT_END_HOLD_SECONDS) return;
    const BattingResult result = m_battingSystem.GetResult();
    if (result == BattingResult::TakenStrike || result == BattingResult::SwingAndMiss)
        DrawGrowingLabel("ストライク", m_pitchArrivedTimer, width, height, 1.0f, 1.0f, 0.0f, STRIKE_LABEL_SIZE_SCALE);
    else if (result == BattingResult::TakenBall)
        DrawGrowingLabel(m_pitchMode->UsesRandomPitchSelection() ? "見極め +1点" : "ボール",
            m_pitchArrivedTimer, width, height, 0.15f, 1.0f, 0.25f, BALL_LABEL_SIZE_SCALE);
}

void PitchDebugScene::DrawGrowingLabel(const char* label, float timer, float width, float height,
    float r, float g, float b, float sizeScale) const
{
    const float progress = AT_BAT_END_GROW_SECONDS > 0.0f
        ? std::clamp(timer / AT_BAT_END_GROW_SECONDS, 0.0f, 1.0f) : 1.0f;
    // 終了表示と判定表示で同じ拡大速度・上限・保持時間を使う。
    const float easedProgress = 1.0f - (1.0f - progress) * (1.0f - progress);
    const float fontSize = AT_BAT_END_INITIAL_FONT_SIZE + (AT_BAT_END_MAX_FONT_SIZE - AT_BAT_END_INITIAL_FONT_SIZE) * easedProgress;
    const float screenScale = (std::min)(1.0f, (std::min)(width / 1280.0f, height / 720.0f));
    // 「ストライク」も画面左右に余白を残して収まるよう、長い文字だけ上限を縮める。
    const float textWidth = Renderer::MeasureTextUtf8(label, AT_BAT_END_MAX_FONT_SIZE);
    const float fitScale = (std::min)(screenScale, width * 0.90f / (std::max)(textWidth, 1.0f));
    Renderer::DrawCenteredScaledTextUtf8(width * 0.5f, height * 0.5f, label,
        AT_BAT_END_MAX_FONT_SIZE, fontSize / AT_BAT_END_MAX_FONT_SIZE * fitScale * sizeScale, r, g, b);
}

void PitchDebugScene::DrawPhaseLabel(const char* label, float width, float height) const
{
    const float fontSize = 48.0f;
    const float textWidth = Renderer::MeasureTextUtf8(label, fontSize);
    const float cx = width * 0.5f, cy = height * 0.30f;
    Renderer::DrawFilledRect(cx - textWidth * 0.5f - 28.0f, cy - 12.0f,
        textWidth + 56.0f, 80.0f, 0.025f, 0.07f, 0.10f, 0.88f);
    Renderer::DrawTextUtf8(cx - textWidth * 0.5f, cy, label, fontSize,
        1.0f, 0.85f, 0.35f);
}

void PitchDebugScene::DrawPlayFeedback(float width, float height) const
{
    if (m_showAnalysis)
    {
    const char* options = m_showAnalysis ? "F1：分析を閉じる" : "F1：投球分析";
    char settings[160] = {};
    std::snprintf(settings, sizeof(settings), "%s   F2：演出 %s   F3：音 %s", options,
        m_feedbackEnabled ? "ON" : "OFF", m_soundEnabled ? "ON" : "OFF");
    const float settingsWidth = Renderer::MeasureTextUtf8(settings, 12.0f);
    Renderer::DrawTextUtf8(width - settingsWidth - 18.0f - 158*SelectionUi::Scale(),
        height - 25.0f, settings, 12.0f, 0.94f, 0.89f, 0.75f);

    // 判定に不要な数値は隠し、投球公開後は球種と速度だけを短く提示する。
    if (!m_showAnalysis && ShouldRevealPitchInformation())
    {
        char pitch[128] = {};
        std::snprintf(pitch, sizeof(pitch), "%s   %.0f km/h", GetJapanesePitchName(GetCurrentPitchSetting().name),
            GetPitchInitialSpeedKmh(GetCurrentPitchSetting()));
        DrawScoreboardPanel(24.0f, 24.0f, 280.0f, 62.0f, 0.68f, 0.16f, 0.13f, 0.92f);
        Renderer::DrawTextUtf8(40.0f, 32.0f, "PITCH / 投球", 11.0f, 0.75f, 0.78f, 0.76f);
        Renderer::DrawTextUtf8(40.0f, 51.0f, pitch, 18.0f, 0.94f, 0.89f, 0.75f);
    }
    }
    if (!m_feedbackEnabled) return;

    if (GetHomeRunCelebrationAge() < 3.2f) return;
    const float t = m_contactFeedbackAge;
    if (t >= 1.1f) return;
    const float quality = m_battingSystem.GetContactQuality();
    const float green = quality >= 0.85f ? 0.76f : 0.91f;
    const float blue = quality >= 0.85f ? 0.24f : 0.90f;
    const float fade = std::clamp((1.1f - t) / 0.30f, 0.0f, 1.0f);
    // 固定フォントサイズで位置をイージング。毎フレーム異なる文字テクスチャを作らない。
    const char* label = quality >= 0.85f ? "JUST MEET" : quality >= 0.55f ? "GOOD CONTACT" : "CONTACT";
    const float labelY = height * 0.22f - 14.0f * std::exp(-t * 24.0f);
    const float labelWidth = Renderer::MeasureTextUtf8(label, 34.0f);
    Renderer::DrawTextUtf8((width - labelWidth) * 0.5f + 2.0f, labelY + 2.0f, label, 34.0f, 0.02f, 0.05f, 0.07f, fade);
    Renderer::DrawTextUtf8((width - labelWidth) * 0.5f, labelY, label, 34.0f, 1.0f, green, blue, fade);
    const char* hint = quality >= 0.85f ? "芯で捉えた！" : quality >= 0.55f ? "いい当たり" : "芯を狙って、もう一球";
    Renderer::DrawTextUtf8((width - Renderer::MeasureTextUtf8(hint, 16.0f)) * 0.5f, labelY + 45.0f,
        hint, 16.0f, 1.0f, 0.95f, 0.82f, fade);

    if (t >= 0.30f) return;
    using namespace DirectX;
    const XMMATRIX vp = GetCamera().GetViewMatrix() * GetCamera().GetProjectionMatrix(width / height);
    XMFLOAT4 clip;
    XMStoreFloat4(&clip, XMVector4Transform(XMVectorSet(m_contactFeedbackPosition.x,
        m_contactFeedbackPosition.y, m_contactFeedbackPosition.z, 1.0f), vp));
    if (clip.w <= 0.01f || clip.z < 0.0f) return;
    const float cx = (clip.x / clip.w * 0.5f + 0.5f) * width;
    const float cy = (0.5f - clip.y / clip.w * 0.5f) * height;
    // 白球そのものを隠さず、接触位置の周囲だけに放射線を広げる。
    const float alpha = (1.0f - t / 0.30f) * 0.85f;
    const float radius = 14.0f + t * (170.0f + quality * 110.0f);
    for (int i = 0; i < 12; ++i)
    {
        const float angle = i * 6.2831853f / 12.0f + 0.13f;
        const float outer = radius + (8.0f + quality * 17.0f) * (1.0f - t / 0.30f);
        Renderer::DrawLine(cx + std::cos(angle) * radius, cy + std::sin(angle) * radius,
            cx + std::cos(angle) * outer, cy + std::sin(angle) * outer, 2.5f, 1.0f, green, blue, alpha);
    }
}

void PitchDebugScene::DrawBattingHud(float width, float height) const
{
    // 投球物理パネルと分離し、操作説明と打撃結果を一か所で確認できるようにする
    const float PANEL_WIDTH = (std::min)(760.0f, width - 24.0f);
    // 回転数と回転軸も表示するため、従来の3行から4行へ広げ
    constexpr float PANEL_HEIGHT = 106.0f;
    const float panelX = (std::max)(width * 0.5f - PANEL_WIDTH * 0.5f, 12.0f);
    const float panelY = (std::max)(height - 170.0f, 12.0f);
    const bool hitStopActive = m_battingSystem.IsHitStopActive();
    const float borderR = hitStopActive ? 0.96f : UI_STITCH_RED_R;
    const float borderG = hitStopActive ? 0.68f : UI_STITCH_RED_G;
    const float borderB = hitStopActive ? 0.12f : UI_STITCH_RED_B;

    // 操作と結果を同じ中継テロップ枠へ収め、ヒットストップ中だけ左帯を得点灯の黄色へ変えます。
    DrawScoreboardPanel(
        panelX,
        panelY,
        PANEL_WIDTH,
        PANEL_HEIGHT,
        borderR,
        borderG,
        borderB,
        0.94f);

    // UTF-8の日本語は1文字が複数バイトになるため、表示用バッファには十分な余裕を持たせる
    char battingControls[256] = {};
    if (m_pitchMode->UsesRandomPitchSelection())
    {
        // A/Sの自動投球は3・2・1のカウント後に開始する。
        std::snprintf(
            battingControls,
            sizeof(battingControls),
            "矢印：9枠選択　Enter / 5秒：確定・自動スイング　T：軌道%s",
            m_isBattedBallTrailVisible ? "表示" : "非表示");
    }
    else
    {
        std::snprintf(
            battingControls,
            sizeof(battingControls),
            // 手動投球だけで使えるB/Nの選手切り替えを、実際の入力と同じ順序で案内する。
            IsManualRearView() ? "WASD：後方カメラ移動　Home：位置リセット　SPACE：投球　T：軌道%s" :
            "B/N：選手　X：タイミング打撃　SPACE：投球　T：軌道%s　F4：マシン表示切替",
            m_isBattedBallTrailVisible ? "表示" : "非表示");
    }
    const float controlsWidth = Renderer::MeasureTextUtf8(battingControls, 2.1f * 7.0f);
    const float controlsScale = 2.1f * (std::min)(1.0f, (PANEL_WIDTH - 28.0f) / (std::max)(controlsWidth, 1.0f));
    DrawText5x7(
        panelX + 14.0f,
        panelY + 12.0f,
        battingControls,
        controlsScale,
        UI_CREAM_R,
        UI_CREAM_G,
        UI_CREAM_B,
        1.0f);

    char line[192] = {};
    std::snprintf(
        line,
        sizeof(line),
        "結果：%s　タイミング：%s",
        m_battingSystem.GetResultLabel(),
        m_battingSystem.GetTimingLabel());
    DrawText5x7(panelX + 14.0f, panelY + 35.0f, line, 1.8f, borderR, borderG, borderB, 1.0f);

    const BattingResult result = m_battingSystem.GetResult();

    if (m_pitchMode->UsesRandomPitchSelection() &&
        result != BattingResult::Fair &&
        result != BattingResult::Foul)
    {
        if (m_isAutoPitchSequenceActive)
        {
            DrawText5x7(panelX + 14.0f, panelY + 60.0f, "白球を見て、構えて待とう", 1.8f, 0.72f, 0.92f, 1.0f, 1.0f);
        }
    }

    // 接触後だけ、打球速度、打球角度、芯に近かった割合を表示する
    if (result == BattingResult::Fair || result == BattingResult::Foul)
    {
        std::snprintf(
            line,
            sizeof(line),
            "打球速度 %3.0f km/h　打球角 %+3.0f度　ミート %2.0f%%",
            m_battingSystem.GetExitSpeedKmh(),
            m_battingSystem.GetLaunchAngleDegrees(),
            m_battingSystem.GetContactQuality() * 100.0f);
        DrawText5x7(panelX + 14.0f, panelY + 58.0f, line, 1.45f, 1.0f, 0.86f, 0.38f, 1.0f);

        // 0度は純粋なバックスピン。角度の正負が変わると、左右のサイドスピン方向も反転する
        std::snprintf(
            line,
            sizeof(line),
            "回転数 %4.0f rpm　回転軸 %+4.0f度",
            m_battingSystem.GetSpinRateRpm(),
            m_battingSystem.GetSpinAxisDegrees());
        DrawText5x7(panelX + 14.0f, panelY + 81.0f, line, 1.55f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 0.94f);
    }
}

void PitchDebugScene::DrawGameStatusHud(float width, float height) const
{
    (void)width;

    // 左下の空き帯へ、テレビ中継のスコアバグを意識した横長パネルを置きます。
    // 高さと幅は既存ワイプ・中央打撃パネルに重ならない58x330pxのまま維持します。
    constexpr float PANEL_X = 18.0f;
    constexpr float PANEL_WIDTH = 330.0f;
    constexpr float PANEL_HEIGHT = 58.0f;
    const float panelY = (std::max)(height - PANEL_HEIGHT - 8.0f, 12.0f);

    DrawScoreboardPanel(
        PANEL_X,
        panelY,
        PANEL_WIDTH,
        PANEL_HEIGHT,
        UI_STITCH_RED_R,
        UI_STITCH_RED_G,
        UI_STITCH_RED_B,
        0.94f);

    // 左区画は得点を大きく一つだけ表示し、B/S/Oと混ざらない優先順位にします。
    char line[160] = {};
    DrawText5x7(PANEL_X + 15.0f, panelY + 7.0f, "得点", 1.15f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 0.84f);
    std::snprintf(line, sizeof(line), "%d", m_score);
    DrawText5x7(PANEL_X + 46.0f, panelY + 18.0f, line, 3.0f, 0.96f, 0.70f, 0.16f, 1.0f);
    Renderer::DrawLine(PANEL_X + 96.0f, panelY + 7.0f, PANEL_X + 96.0f, panelY + 51.0f, 1.5f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 0.55f);

    // B/S/Oは数字列ではなく球場表示と同じランプにし、現在カウントを一目で読めるようにします。
    const float countLabelX = PANEL_X + 98.0f;
    const float firstCountLightX = PANEL_X + 123.0f;
    const auto drawCountLights = [panelY, countLabelX, firstCountLightX](const char* label, float rowY, int count, float r, float g, float b)
    {
        PitchDebugScene::DrawText5x7(countLabelX, panelY + rowY - 5.0f, label, 1.15f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 0.92f);
        for (int lightIndex = 0; lightIndex < 3; ++lightIndex)
        {
            const bool isLit = lightIndex < count;
            Renderer::DrawFilledCircle(
                firstCountLightX + static_cast<float>(lightIndex) * 15.0f,
                panelY + rowY,
                4.7f,
                isLit ? r : 0.16f,
                isLit ? g : 0.18f,
                isLit ? b : 0.18f,
                isLit ? 1.0f : 0.86f,
                16);
        }
    };
    drawCountLights("B", 11.0f, m_ballCount, 0.20f, 0.72f, 0.30f);
    drawCountLights("S", 29.0f, m_strikeCount, 0.92f, 0.66f, 0.10f);
    drawCountLights("O", 47.0f, m_outCount, 0.78f, 0.16f, 0.12f);

    DrawText5x7(PANEL_X + 215, panelY + 10, "看板得点", 1.3f, UI_CREAM_R, UI_CREAM_G, UI_CREAM_B, 1);
    DrawText5x7(PANEL_X + 210, panelY + 32, "1 / 2 / 3 / 10", 1.15f, .96f, .70f, .16f, 1);
}
void PitchDebugScene::DrawBattedBallOutcomeOverlay(float width, float height) const
{
    // 野球盤結果がまだ再生時刻へ到達していないリプレイでは、先に確定したFAIR/FOULだけを表示する
    const bool boardResultVisible =
        m_realBaseballBoardResult != RealBaseballBoardResult::None &&
        (!m_isReplayActive ||
            (m_replayBoardResultTimeSeconds >= 0.0f &&
                m_replayPlaybackTimeSeconds >= m_replayBoardResultTimeSeconds));
    const bool landingResultVisible =
        m_battedBallOutcome != BattedBallOutcome::None &&
        (!m_isReplayActive ||
            (m_replayOutcomeTimeSeconds >= 0.0f &&
                m_replayPlaybackTimeSeconds >= m_replayOutcomeTimeSeconds));
    if (!boardResultVisible && !landingResultVisible)
    {
        return;
    }

    const char* label = boardResultVisible
        ? RealBaseballBoardRules::GetResultLabel(m_realBaseballBoardResult)
        : BattedBallJudge::GetOutcomeLabel(m_battedBallOutcome);
    const bool homeRunVisible =
        (boardResultVisible && m_realBaseballBoardResult == RealBaseballBoardResult::HomeRun) ||
        (!boardResultVisible && m_battedBallOutcome == BattedBallOutcome::HomeRun);
    float resultR = 0.20f;
    float resultG = 1.00f;
    float resultB = 0.42f;
    if (boardResultVisible &&
        m_realBaseballBoardResult == RealBaseballBoardResult::Out)
    {
        resultR = 1.00f;
        resultG = 0.18f;
        resultB = 0.12f;
    }
    else if (boardResultVisible && m_realBaseballBoardResult == RealBaseballBoardResult::Double)
    {
        resultR = 1.00f;
        resultG = 0.70f;
        resultB = 0.08f;
    }
    else if (boardResultVisible && m_realBaseballBoardResult == RealBaseballBoardResult::Triple)
    {
        resultR = 0.20f;
        resultG = 0.52f;
        resultB = 1.00f;
    }
    else if (!boardResultVisible && m_battedBallOutcome == BattedBallOutcome::Foul)
    {
        resultR = 1.00f;
        resultG = 0.22f;
        resultB = 0.16f;
    }
    else if (homeRunVisible)
    {
        resultR = 1.00f;
        resultG = 0.72f;
        resultB = 0.08f;
    }

    // 分析画面では上部の球種タブと左下のストライクゾーンの間に打球結果を置く。
    constexpr float TOP_HUD_BOTTOM = 118.0f;
    constexpr float STRIKE_ZONE_WIPE_HEIGHT = 260.0f;
    constexpr float STRIKE_ZONE_WIPE_BOTTOM_MARGIN = 72.0f;
    constexpr float PANEL_WIDTH = 260.0f;
    constexpr float PANEL_HEIGHT = 132.0f;
    const float desiredStrikeWipeY =
        height - STRIKE_ZONE_WIPE_HEIGHT - STRIKE_ZONE_WIPE_BOTTOM_MARGIN;
    const float strikeWipeY = (std::max)(desiredStrikeWipeY, TOP_HUD_BOTTOM);
    const float panelX = !m_showAnalysis ? width - PANEL_WIDTH - 24.0f : (width > PANEL_WIDTH + 48.0f)
        ? 24.0f
        : 12.0f;
    const float panelY = !m_showAnalysis ? 132.0f : TOP_HUD_BOTTOM +
        (std::max)((strikeWipeY - TOP_HUD_BOTTOM - PANEL_HEIGHT) * 0.5f, 8.0f);

    // ホームラン／ツーベース／スリーベースは文字数が多いため、パネル幅へ収まる倍率へ切り替える
    float resultTextScale = 5.5f;
    if (homeRunVisible)
    {
        resultTextScale = 4.2f;
    }
    else if (boardResultVisible &&
        (m_realBaseballBoardResult == RealBaseballBoardResult::Double ||
            m_realBaseballBoardResult == RealBaseballBoardResult::Triple))
    {
        resultTextScale = 3.65f;
    }
    // 判定結果も共通のスコアボード枠へ入れ、結果色は四方の発光枠ではなく左帯だけに使います。
    DrawScoreboardPanel(panelX, panelY, PANEL_WIDTH, PANEL_HEIGHT, resultR, resultG, resultB, 0.96f);

    // 日本語はUTF-8のバイト数と表示文字数が一致しないため、実際のフォント幅を測って中央へ置く
    const float labelWidth = Renderer::MeasureTextUtf8(label, resultTextScale * 7.0f);
    const float labelX = panelX + PANEL_WIDTH * 0.5f - labelWidth * 0.5f;
    const float labelY = panelY + 18.0f;
    DrawText5x7(labelX + 3.0f, labelY + 3.0f, label, resultTextScale, 0.0f, 0.0f, 0.0f, 0.72f);
    DrawText5x7(labelX, labelY, label, resultTextScale, resultR, resultG, resultB, 1.0f);

    // 野球盤結果では更新後の得点とB/S/Oを添え、守備壁アウトのような着地前判定でも0mと誤表示しない
    char detail[160] = {};
    const bool homeRunDistanceMeasured =
        homeRunVisible &&
        m_battedBallLandingDistanceMeters > 0.0f &&
        (!m_isReplayActive || landingResultVisible);
    if (homeRunDistanceMeasured)
    {
        // ホームランは最初の接地位置までを飛距離として、得点・カウントと同じ結果パネルへ表示する
        std::snprintf(
            detail,
            sizeof(detail),
            "飛距離 %.1f m　得点 %d　B%d S%d O%d",
            m_battedBallLandingDistanceMeters,
            m_score,
            m_ballCount,
            m_strikeCount,
            m_outCount);
    }
    else if (homeRunVisible)
    {
        // フェンス通過直後はまだ着地していないため、推測値ではなく計測中と明示する
        std::snprintf(
            detail,
            sizeof(detail),
            "飛距離 計測中　得点 %d　B%d S%d O%d",
            m_score,
            m_ballCount,
            m_strikeCount,
            m_outCount);
    }
    else if (boardResultVisible)
    {
        std::snprintf(
            detail,
            sizeof(detail),
            "得点 %d　B %d　S %d　O %d",
            m_score,
            m_ballCount,
            m_strikeCount,
            m_outCount);
    }
    else
    {
        std::snprintf(
            detail,
            sizeof(detail),
            "角度 %+3.0f度　飛距離 %3.0f m",
            m_battedBallSprayAngleDegrees,
            m_battedBallLandingDistanceMeters);
    }
    const float detailScale = 1.25f;
    const float detailWidth = Renderer::MeasureTextUtf8(detail, detailScale * 7.0f);
    DrawText5x7(
        panelX + PANEL_WIDTH * 0.5f - detailWidth * 0.5f,
        panelY + 96.0f,
        detail,
        detailScale,
        UI_CREAM_R,
        UI_CREAM_G,
        UI_CREAM_B,
        1.0f);
}

void PitchDebugScene::DrawReplayHud(float width, float height) const
{
    constexpr float MARGIN = 24.0f;
    constexpr float LABEL_SIZE = 28.0f;
    const char* replayLabel = "● リプレイ中";
    const char* nextPitchLabel = m_pitchMode->UsesRandomPitchSelection() && !m_isPlayerSelectionLocked
        ? "ENTER / 左クリックで選手選択へ" : "ENTER / 左クリックで次の投球";
    if (m_replayBlinkTimerSeconds < REPLAY_BLINK_INTERVAL_SECONDS)
    {
        Renderer::DrawTextUtf8(width - MARGIN - Renderer::MeasureTextUtf8(replayLabel, LABEL_SIZE),
            MARGIN, replayLabel, LABEL_SIZE,
            REPLAY_LABEL_COLOR[0], REPLAY_LABEL_COLOR[1], REPLAY_LABEL_COLOR[2]);
    }
    // スタート表示と同じ背景色・透明度。枠全体を右下の余白内へ収める。
    constexpr float PADDING_X = 28.0f;
    constexpr float PADDING_Y = 12.0f;
    const float nextPitchWidth = Renderer::MeasureTextUtf8(nextPitchLabel, LABEL_SIZE);
    const float nextPitchX = width - MARGIN - PADDING_X - nextPitchWidth;
    const float nextPitchY = height - MARGIN - PADDING_Y - LABEL_SIZE * 1.4f;
    Renderer::DrawFilledRect(nextPitchX - PADDING_X, nextPitchY - PADDING_Y,
        nextPitchWidth + PADDING_X * 2.0f, LABEL_SIZE * 1.4f + PADDING_Y * 2.0f,
        0.025f, 0.07f, 0.10f, 0.88f);
    Renderer::DrawTextUtf8(nextPitchX, nextPitchY, nextPitchLabel, LABEL_SIZE,
        REPLAY_NEXT_PITCH_COLOR[0], REPLAY_NEXT_PITCH_COLOR[1], REPLAY_NEXT_PITCH_COLOR[2]);
}

void PitchDebugScene::DrawMovementIndicator(const PitchSetting& setting) const
{
    const Vec2 target = GetTargetPoint();

    const Vec2 finalBall = GetBallPoint(1.0f);

    // Renderer::DrawLine(target.x, target.y, finalBall.x, finalBall.y, 2.0f, setting.r, setting.g, setting.b, 0.95f);
    // Renderer::DrawFilledCircle(finalBall.x, finalBall.y, 6.0f, setting.r, setting.g, setting.b, 0.85f);

    /*if (std::fabs(setting.physics.horizontalBreakPixels) < 0.1f && std::fabs(setting.physics.verticalBreakPixels) < 0.1f)
    {
        Renderer::DrawFilledCircle(target.x, target.y, 8.0f, setting.r, setting.g, setting.b, 0.35f);
    }*/
}

void PitchDebugScene::DrawText5x7(float x, float y, const char* text, float scale, float r, float g, float b, float a)
{
    if (text == nullptr || scale <= 0.0f)
    {
        return;
    }
    Renderer::DrawTextUtf8(x, y, text, scale * 7.0f, r, g, b, a, true);
}

const std::array<unsigned char, 7>& PitchDebugScene::GetGlyphRows(char character)
{
    static constexpr std::array<unsigned char, 7> SPACE = { 0, 0, 0, 0, 0, 0, 0 };
    static constexpr std::array<unsigned char, 7> UNKNOWN = { 14, 17, 1, 2, 4, 0, 4 };
    static constexpr std::array<unsigned char, 7> PLUS = { 0, 4, 4, 31, 4, 4, 0 };
    static constexpr std::array<unsigned char, 7> MINUS = { 0, 0, 0, 31, 0, 0, 0 };
    static constexpr std::array<unsigned char, 7> DOT = { 0, 0, 0, 0, 0, 6, 6 };
    static constexpr std::array<unsigned char, 7> N0 = { 14, 17, 19, 21, 25, 17, 14 };
    static constexpr std::array<unsigned char, 7> N1 = { 4, 12, 4, 4, 4, 4, 14 };
    static constexpr std::array<unsigned char, 7> N2 = { 14, 17, 1, 2, 4, 8, 31 };
    static constexpr std::array<unsigned char, 7> N3 = { 30, 1, 1, 14, 1, 1, 30 };
    static constexpr std::array<unsigned char, 7> N4 = { 2, 6, 10, 18, 31, 2, 2 };
    static constexpr std::array<unsigned char, 7> N5 = { 31, 16, 30, 1, 1, 17, 14 };
    static constexpr std::array<unsigned char, 7> N6 = { 6, 8, 16, 30, 17, 17, 14 };
    static constexpr std::array<unsigned char, 7> N7 = { 31, 1, 2, 4, 8, 8, 8 };
    static constexpr std::array<unsigned char, 7> N8 = { 14, 17, 17, 14, 17, 17, 14 };
    static constexpr std::array<unsigned char, 7> N9 = { 14, 17, 17, 15, 1, 2, 12 };
    static constexpr std::array<unsigned char, 7> A = { 14, 17, 17, 31, 17, 17, 17 };
    static constexpr std::array<unsigned char, 7> B = { 30, 17, 17, 30, 17, 17, 30 };
    static constexpr std::array<unsigned char, 7> C = { 14, 17, 16, 16, 16, 17, 14 };
    static constexpr std::array<unsigned char, 7> D = { 30, 17, 17, 17, 17, 17, 30 };
    static constexpr std::array<unsigned char, 7> E = { 31, 16, 16, 30, 16, 16, 31 };
    static constexpr std::array<unsigned char, 7> F = { 31, 16, 16, 30, 16, 16, 16 };
    static constexpr std::array<unsigned char, 7> G = { 14, 17, 16, 23, 17, 17, 14 };
    static constexpr std::array<unsigned char, 7> H = { 17, 17, 17, 31, 17, 17, 17 };
    static constexpr std::array<unsigned char, 7> I = { 14, 4, 4, 4, 4, 4, 14 };
    static constexpr std::array<unsigned char, 7> J = { 1, 1, 1, 1, 17, 17, 14 };
    static constexpr std::array<unsigned char, 7> K = { 17, 18, 20, 24, 20, 18, 17 };
    static constexpr std::array<unsigned char, 7> L = { 16, 16, 16, 16, 16, 16, 31 };
    static constexpr std::array<unsigned char, 7> M = { 17, 27, 21, 21, 17, 17, 17 };
    static constexpr std::array<unsigned char, 7> N = { 17, 25, 21, 19, 17, 17, 17 };
    static constexpr std::array<unsigned char, 7> O = { 14, 17, 17, 17, 17, 17, 14 };
    static constexpr std::array<unsigned char, 7> P = { 30, 17, 17, 30, 16, 16, 16 };
    static constexpr std::array<unsigned char, 7> Q = { 14, 17, 17, 17, 21, 18, 13 };
    static constexpr std::array<unsigned char, 7> R = { 30, 17, 17, 30, 20, 18, 17 };
    static constexpr std::array<unsigned char, 7> S = { 15, 16, 16, 14, 1, 1, 30 };
    static constexpr std::array<unsigned char, 7> T = { 31, 4, 4, 4, 4, 4, 4 };
    static constexpr std::array<unsigned char, 7> U = { 17, 17, 17, 17, 17, 17, 14 };
    static constexpr std::array<unsigned char, 7> V = { 17, 17, 17, 17, 17, 10, 4 };
    static constexpr std::array<unsigned char, 7> W = { 17, 17, 17, 21, 21, 21, 10 };
    static constexpr std::array<unsigned char, 7> X = { 17, 17, 10, 4, 10, 17, 17 };
    static constexpr std::array<unsigned char, 7> Y = { 17, 17, 10, 4, 4, 4, 4 };
    static constexpr std::array<unsigned char, 7> Z = { 31, 1, 2, 4, 8, 16, 31 };

    switch (character)
    {
    case ' ': return SPACE;
    case '+': return PLUS;
    case '-': return MINUS;
    case '.': return DOT;
    case '0': return N0;
    case '1': return N1;
    case '2': return N2;
    case '3': return N3;
    case '4': return N4;
    case '5': return N5;
    case '6': return N6;
    case '7': return N7;
    case '8': return N8;
    case '9': return N9;
    case 'A': return A;
    case 'B': return B;
    case 'C': return C;
    case 'D': return D;
    case 'E': return E;
    case 'F': return F;
    case 'G': return G;
    case 'H': return H;
    case 'I': return I;
    case 'J': return J;
    case 'K': return K;
    case 'L': return L;
    case 'M': return M;
    case 'N': return N;
    case 'O': return O;
    case 'P': return P;
    case 'Q': return Q;
    case 'R': return R;
    case 'S': return S;
    case 'T': return T;
    case 'U': return U;
    case 'V': return V;
    case 'W': return W;
    case 'X': return X;
    case 'Y': return Y;
    case 'Z': return Z;
    default: return UNKNOWN;
    }
}
}
