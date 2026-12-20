#pragma once

#include <memory>
#include <type_traits>
#include <utility>

#include "Scene/Scene.h"

class SceneManager
{
public:
    static void Init();

    static void Uninit();

    static void Update(float deltaTime, bool backRequested = false);

    static void Draw();

    // Sceneがまだない場合はnullptrを返す
    static Scene* GetCurrentScene();

    static void ChangeScene(std::unique_ptr<Scene> scene);

    // 例: SceneManager::ChangeScene<TitleScene>();
    template <class T, class... Args>
    static void ChangeScene(Args&&... args)
    {
        static_assert(std::is_base_of<Scene, T>::value, "T must inherit Scene.");

        ChangeScene(std::make_unique<T>(std::forward<Args>(args)...));
    }

private:
    static void ApplySceneChange();

private:
    static std::unique_ptr<Scene> m_currentScene;

    static std::unique_ptr<Scene> m_nextScene;
};


