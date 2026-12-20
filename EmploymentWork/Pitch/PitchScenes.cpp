#include "Pitch/PitchScenes.h"
#include "App/Application.h"
#include "Pitch/SelectionUi.h"

#include <algorithm>
#include <cmath>

#include "Pitch/BaseballField.h"
#include "Pitch/PitchTunnelScene.h"

#include "Core/Input.h"
#include "Pitch/PitchAssetCache.h"
#include "Pitch/PitchDebugScene.h"
#include "Pitch/PitchModeStrategy.h"
#include "Scene/Scene.h"
#include "Scene/SceneManager.h"

namespace PitchScenes
{
    void ChangeToManualPitchScene();
    void ChangeToNineGridScene(bool realSpeed = false);

    namespace
    {
        PitchAssetCache g_pitchAssets;

        constexpr const char* QuizTitle(QuizMode mode)
        {
            return mode == QuizMode::PitchType ? "球種当てクイズ" : "ストライク・ボール見極め";
        }

        class TitleScene final : public Scene
        {
        public:
            TitleScene(TitleMenu menu, int selected) : m_selected(selected), m_menu(menu) {}
            bool CanGoBack() const override { return m_menu != TitleMenu::Main; }
            void GoBack() override
            {
                if (m_menu == TitleMenu::LadderSpeed)
                {
                    m_menu = TitleMenu::BattingSpeed;
                    m_selected = 2;
                    return;
                }
                m_selected = m_menu == TitleMenu::Practice ? 2 : 0;
                if (m_menu == TitleMenu::Quiz) m_selected = 3;
                m_menu = m_menu == TitleMenu::Games ? TitleMenu::Main : TitleMenu::Games;
            }
            void Init() override
            {
                SetClearColor(0.58f, 0.78f, 0.92f, 1.0f);
                m_backgroundTimeSeconds = 0.0f;
                // 4打席が異なる映像フレームを同時に要求する前に共有クリップを準備する。
                g_pitchAssets.PreloadPitchVideo(false);
                m_logo=Renderer::LoadTextureFromFile("Assets/title_logo.png");
                GetCamera().SetFieldOfView(58.0f);
                GetCamera().SetNearFar(0.1f, 500.0f);
                UpdateBackgroundCamera();
            }

            void Update(float deltaTime) override
            {
                Scene::Update(deltaTime);
                BaseballFieldRenderer::UpdateNeighborBays(m_centerActivity, deltaTime);
                m_backgroundTimeSeconds = std::fmod(
                    m_backgroundTimeSeconds + (std::max)(deltaTime, 0.0f), BACKGROUND_LOOP_SECONDS);
                UpdateBackgroundCamera();

                const int optionCount = OptionCount();
                const float scale=(std::min)(Renderer::GetScreenWidth()/1280.0f,Renderer::GetScreenHeight()/720.0f);
                const POINT mouse=Input::GetMousePosition();
                int hovered=-1;
                for(int i=0;i<optionCount;++i) {
                    const float half=(230+10*m_hover[i])*scale;
                    if(std::fabs(mouse.x-Renderer::GetScreenWidth()*.5f)<=half &&
                        mouse.y>=(340+i*98-2*m_hover[i])*scale && mouse.y<=(416+i*98+2*m_hover[i])*scale) hovered=i;
                }
                if(Input::IsKeyPressed(VK_UP)) m_selected=(m_selected+optionCount-1)%optionCount;
                if(Input::IsKeyPressed(VK_DOWN)) m_selected=(m_selected+1)%optionCount;
                for(int i=0;i<TITLE_OPTION_COUNT;++i) m_hover[i]+=(((hovered>=0?hovered:m_selected)==i?1.0f:0.0f)-m_hover[i])*(1-std::exp(-14*deltaTime));
                if(hovered>=0) m_selected=hovered;
                if(Input::IsKeyPressed(VK_RETURN) || (hovered>=0 && Input::IsKeyPressed(VK_LBUTTON))) {
                    if (m_menu == TitleMenu::LadderSpeed)
                        SceneManager::ChangeScene<PitchDebugScene>(g_pitchAssets, CreateAutoPitchModeStrategy(),
                            BattingControlMode::NineGrid, m_selected == 1, false, false, QuizMode::None, true);
                    else if (m_menu == TitleMenu::BattingSpeed && m_selected == 2)
                    {
                        m_menu = TitleMenu::LadderSpeed;
                        m_selected = 0;
                    }
                    else if (m_menu == TitleMenu::BattingSpeed) ChangeToNineGridScene(m_selected == 1);
                    else if (m_menu == TitleMenu::Quiz)
                    {
                        const auto quiz = m_selected == 0 ? QuizMode::PitchType : QuizMode::StrikeOrBall;
                        SceneManager::ChangeScene<PitchDebugScene>(g_pitchAssets, CreateAutoPitchModeStrategy(),
                            BattingControlMode::NineGrid, quiz == QuizMode::StrikeOrBall, false, false, quiz);
                    }
                    else if (m_menu == TitleMenu::Practice)
                    {
                        const bool strikeout = m_selected == 2;
                        SceneManager::ChangeScene<PitchDebugScene>(g_pitchAssets,
                            strikeout ? CreateManualPitchModeStrategy() : CreateAutoPitchModeStrategy(),
                            strikeout ? BattingControlMode::TimingOnly : BattingControlMode::NineGrid,
                            m_selected == 1, strikeout, true);
                    }
                    else if(m_menu == TitleMenu::Games)
                    {
                        if (m_selected == 0) m_menu = TitleMenu::BattingSpeed;
                        else if (m_selected == 2) { m_menu = TitleMenu::Practice; m_selected = 0; }
                        else if (m_selected == 3) { m_menu = TitleMenu::Quiz; m_selected = 0; }
                        else SceneManager::ChangeScene<PitchDebugScene>(g_pitchAssets,
                            CreateManualPitchModeStrategy(), BattingControlMode::TimingOnly, false, true);
                    }
                    else if(m_selected==0) { m_menu = TitleMenu::Games; m_selected = 0; }
                    else if(m_selected==1) ChangeToManualPitchScene();
                    else if(m_selected==2) SceneManager::ChangeScene<PitchTunnelScene>(g_pitchAssets);
                    else PostMessage(Application::GetWindow(), WM_CLOSE, 0, 0);
                    return;
                }
                if (m_menu != TitleMenu::Main) return;
                if (Input::IsKeyPressed('T'))
                {
                    SceneManager::ChangeScene<PitchTunnelScene>(g_pitchAssets);
                    return;
                }
                if (Input::IsKeyPressed(VK_SPACE))
                {
                    ChangeToManualPitchScene();
                    return;
                }

                // S は以前から使える9分割打撃のショートカット。
                if (Input::IsKeyPressed('A') || Input::IsKeyPressed('S'))
                {
                    m_menu = TitleMenu::BattingSpeed;
                    m_selected = 0;
                    return;
                }
            }

            void Draw() override
            {
                Scene::Draw();

                const float width = static_cast<float>(Renderer::GetScreenWidth());
                const float height = static_cast<float>(Renderer::GetScreenHeight());
                // プレイ中と同じ球場メッシュをタイトル用の周回カメラで撮影する。
                Renderer::SetCamera(GetCamera());
                Renderer::PrepareSunShadows(TITLE_HOME_PLATE_Z);
                for (int cascade = 0; cascade < 2; ++cascade)
                {
                    Renderer::BeginSunShadowPass(cascade);
                    BaseballFieldRenderer::Draw(TITLE_HOME_PLATE_Z, true, -1, &m_centerActivity);
                }
                Renderer::EndSunShadowPass();
                Renderer::DrawSkyGradient(width,height);
                BaseballFieldRenderer::Draw(TITLE_HOME_PLATE_Z, false, -1, &m_centerActivity);
                BaseballFieldRenderer::DrawNeighborBays(TITLE_HOME_PLATE_Z, m_centerActivity, g_pitchAssets);
                BaseballFieldRenderer::DrawNets(TITLE_HOME_PLATE_Z, m_centerActivity);
                const float scale=(std::min)(width/1280.0f,height/720.0f);
                const float logoH=290*scale,logoW=logoH*(1753.0f/929.0f);
                Renderer::DrawSprite((width-logoW)*.5f,24*scale,logoW,logoH,&m_logo);
                const char* titles[]={"ゲーム開始","手動投球","ピッチトンネル比較","ゲーム終了"};
                const char* hints[]={"球種をクリック / WASDで打撃枠を選択","球種を選んで投球 / Xでバッティング","ストレートと変化球の軌道を比較",""};
                hints[0] = "9分割打撃 / ストラックアウト / 練習 / クイズ";
                if (m_menu == TitleMenu::Games) {
                    titles[0] = "9分割打撃";
                    titles[1] = "ストラックアウト";
                    titles[2] = "練習";
                    titles[3] = "クイズ";
                    hints[3] = "野球知らない人向け！";
                    hints[2] = "球種・打撃タイミング・投球コースを練習";
                    hints[0] = "通常 / リアルスピード";
                    hints[1] = "投球で9枚のパネルを狙う";
                }
                if (m_menu == TitleMenu::Quiz) {
                    titles[0] = QuizTitle(QuizMode::PitchType);
                    titles[1] = QuizTitle(QuizMode::StrikeOrBall);
                    hints[0] = hints[1] = "";
                }
                if (m_menu == TitleMenu::Practice) {
                    titles[0] = "９分割打撃練習";
                    titles[1] = "リアルスピード練習";
                    titles[2] = "ストラックアウト練習";
                    hints[0] = "投げる球種を選んで回転を確認";
                    hints[1] = "実際の球速で繰り返し打撃";
                    hints[2] = "予測軌道を見てパネルを狙う";
                }
                if (m_menu == TitleMenu::BattingSpeed || m_menu == TitleMenu::LadderSpeed) {
                    titles[0] = "通常";
                    titles[1] = "リアルスピード";
                    hints[0] = "これまでの9分割打撃 / 初心者モードも選択可能";
                    hints[1] = "実速度・ズーム演出なし / 投球開始からクリックで狙う";
                    titles[2] = "投手勝ち抜き";
                    hints[2] = "次々現れる投手を、何人攻略できる？";
                    if (m_menu == TitleMenu::LadderSpeed)
                        SelectionUi::Center("投手勝ち抜き", -59, 24);
                }
                for(int i=0;i<OptionCount();++i) {
                    const float glow=m_hover[i];
                    const float bw=(460+20*glow)*scale,bh=(76+4*glow)*scale;
                    const float x=(width-bw)*.5f,y=(340+i*98)*scale-2*glow*scale;
                    SelectionUi::TitleButtonFrame({x,y,bw,bh},scale,glow);
                    const bool hasHint = hints[i][0] != '\0';
                    const float titleY = hasHint ? y+12*scale : y+(bh-25*scale)*.5f;
                    Renderer::DrawTextUtf8(width*.5f-Renderer::MeasureTextUtf8(titles[i],25*scale)*.5f,titleY,titles[i],25*scale,1,1,1);
                    if (hasHint) Renderer::DrawTextUtf8(width*.5f-Renderer::MeasureTextUtf8(hints[i],13*scale)*.5f,y+47*scale,hints[i],13*scale,.8f,.93f,.9f);
                }
            }

        private:
            // タイトル背景の調整。1周の時間、周回半径、高さを変更できる。
            static constexpr float BACKGROUND_LOOP_SECONDS = 36.0f;
            static constexpr float BACKGROUND_ORBIT_RADIUS = 7.0f;
            static constexpr float BACKGROUND_CAMERA_HEIGHT = 6.0f;
            static constexpr float TITLE_HOME_PLATE_Z = 0.0f;
            Renderer::Texture m_logo;
            static constexpr int TITLE_OPTION_COUNT = 4;
            float m_hover[TITLE_OPTION_COUNT] = {};
            int m_selected = 0;
            TitleMenu m_menu;
            int OptionCount() const
            {
                if (m_menu == TitleMenu::Practice || m_menu == TitleMenu::BattingSpeed) return 3;
                if (m_menu == TitleMenu::LadderSpeed || m_menu == TitleMenu::Quiz) return 2;
                return TITLE_OPTION_COUNT;
            }
            float m_backgroundTimeSeconds = 0.0f;
            BattingCenterActivity m_centerActivity;

            void UpdateBackgroundCamera()
            {
                constexpr float TWO_PI = 6.28318530718f;
                const float angle = TWO_PI * m_backgroundTimeSeconds / BACKGROUND_LOOP_SECONDS;
                const Vector3 focus = { 0.0f, 10.0f, TITLE_HOME_PLATE_Z - 36.0f };
                // sin/cosで位置と速度がループ境界でも一致し、映像が飛ばない。
                GetCamera().SetPosition({
                    focus.x + std::sin(angle) * BACKGROUND_ORBIT_RADIUS,
                    BACKGROUND_CAMERA_HEIGHT + std::sin(angle * 2.0f) * 2.0f,
                    TITLE_HOME_PLATE_Z - 6.0f + std::cos(angle) * 3.0f });
                GetCamera().SetTarget(focus);
            }
        };
    }

    void ReleaseBaseballModelCache()
    {
        g_pitchAssets.Release();
    }

    void ChangeToTitleScene(TitleMenu menu, int selected)
    {
        SceneManager::ChangeScene<TitleScene>(menu, selected);
    }

    void ChangeToManualPitchScene()
    {
        SceneManager::ChangeScene<PitchDebugScene>(
            g_pitchAssets,
            CreateManualPitchModeStrategy(),
            BattingControlMode::TimingOnly);
    }

    void ChangeToNineGridScene(bool realSpeed)
    {
        SceneManager::ChangeScene<PitchDebugScene>(
            g_pitchAssets,
            CreateAutoPitchModeStrategy(),
            BattingControlMode::NineGrid, realSpeed);
    }
}
