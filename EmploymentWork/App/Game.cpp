#include "App/Game.h"

#include <array>

#include "App/Application.h"
#include "Core/Input.h"
#include "Pitch/PitchScenes.h"
#include "Pitch/SelectionUi.h"
#include "Rendering/Renderer.h"
#include "Scene/Scene.h"
#include "Scene/SceneManager.h"

bool Game::Init()
{
    // DirectX11の描画機能を初期化する
    if (!Renderer::Init(Application::GetWindow(), Application::GetWidth(), Application::GetHeight()))
    {
        return false;
    }

    Input::Init();

    SceneManager::Init();

    // Game.cppがTitleSceneなどの具体クラスへ依存しないようにする
    PitchScenes::ChangeToTitleScene();

    return true;
}

void Game::Uninit()
{
    // 今後Scene内でGPUリソースを持つようになった場合、Renderer破棄前に片付けるため
    SceneManager::Uninit();

    // 投球Scene側で持つ共有モデルキャッシュをRenderer終了前に解放する
    PitchScenes::ReleaseBaseballModelCache();

    // DirectX11関連のリソースを解放する
    Renderer::Uninit();
}

void Game::Update(float deltaTime)
{
    const bool backRequested = Input::IsKeyPressed(VK_BACK) ||
        PitchScenes::SelectionUi::Click(PitchScenes::SelectionUi::BackButton());
    SceneManager::Update(deltaTime, backRequested);
}

void Game::Draw(float frameRemainderSeconds)
{
    // 起動直後など、まだSceneがない可能性もあるためnullptrを考慮する
    const Scene* scene = SceneManager::GetCurrentScene();

    const std::array<float, 4> defaultColor = { 0.05f, 0.08f, 0.12f, 1.0f };

    const std::array<float, 4>& clearColor = scene ? scene->GetClearColor() : defaultColor;

    // 1フレームの描画開始
    Renderer::BeginFrame(clearColor[0], clearColor[1], clearColor[2], clearColor[3], frameRemainderSeconds);

    if (scene != nullptr)
    {
        Renderer::SetCamera(scene->GetCamera());
    }

    SceneManager::Draw();
    if (scene && scene->CanGoBack())
        PitchScenes::SelectionUi::Button(PitchScenes::SelectionUi::BackButton(), "戻る");

    // 1フレームの描画終了
    Renderer::EndFrame();
}
