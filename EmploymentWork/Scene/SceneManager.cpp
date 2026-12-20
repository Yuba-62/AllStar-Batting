#include "Scene/SceneManager.h"

std::unique_ptr<Scene> SceneManager::m_currentScene;

std::unique_ptr<Scene> SceneManager::m_nextScene;

void SceneManager::Init()
{
    m_currentScene.reset();

    m_nextScene.reset();
}

void SceneManager::Uninit()
{
    if (m_currentScene)
    {
        m_currentScene->Uninit();
    }

    m_currentScene.reset();

    m_nextScene.reset();
}

void SceneManager::Update(float deltaTime, bool backRequested)
{
    ApplySceneChange();

    if (m_currentScene)
    {
        if (backRequested && m_currentScene->CanGoBack())
            m_currentScene->GoBack();
        else
            m_currentScene->Update(deltaTime);
    }

    ApplySceneChange();
}

void SceneManager::Draw()
{
    if (m_currentScene)
    {
        m_currentScene->Draw();
    }
}

Scene* SceneManager::GetCurrentScene()
{
    // 所有権はSceneManagerが持ったままなので、呼び出し側でdeleteしてはいけない
    return m_currentScene.get();
}

void SceneManager::ChangeScene(std::unique_ptr<Scene> scene)
{
    m_nextScene = std::move(scene);
}

void SceneManager::ApplySceneChange()
{
    if (!m_nextScene)
    {
        return;
    }

    if (m_currentScene)
    {
        m_currentScene->Uninit();
    }

    // nextからcurrentへ所有権を移する
    m_currentScene = std::move(m_nextScene);

    // ここでGameObject追加やカメラ設定などが行われ
    m_currentScene->Init();
}


