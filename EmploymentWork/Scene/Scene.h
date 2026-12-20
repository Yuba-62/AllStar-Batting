#pragma once

#include <array>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include "Rendering/Camera.h"
#include "Scene/GameObject.h"

class Scene
{
public:
    virtual ~Scene() = default;
    virtual bool CanGoBack() const { return true; }
    virtual void GoBack() = 0;

    // GameObject追加、カメラ設定、背景色設定などを書く場所
    virtual void Init();

    virtual void Uninit();

    // 基底クラスのUpdateでは、Sceneが持っているGameObjectたちを順番に更新する
    virtual void Update(float deltaTime);

    // 基底クラスのDrawでは、Sceneが持っているGameObjectたちを順番に描画する
    virtual void Draw();

    Camera& GetCamera();

    const Camera& GetCamera() const;

    const std::array<float, 4>& GetClearColor() const;

protected:
    void SetClearColor(float r, float g, float b, float a);

    // GameObjectをSceneへ追加する
    // TにはGameObjectを継承したクラスを指定する
    template <class T, class... Args>
    T* AddGameObject(Args&&... args)
    {
        // GameObjectを継承していない型を間違って追加しようとした時、
        static_assert(std::is_base_of<GameObject, T>::value, "T must inherit GameObject.");

        auto object = std::make_unique<T>(std::forward<Args>(args)...);

        // vectorへmoveするとunique_ptrの所有権が移るため、
        T* objectPtr = object.get();

        objectPtr->Start();

        // 作成したGameObjectの所有権をSceneの配列へ移する
        m_gameObjects.push_back(std::move(object));

        return objectPtr;
    }

private:
    // このSceneが所有するGameObject一覧
    // unique_ptrなので、Sceneが消えると中のGameObjectも自動で消える
    std::vector<std::unique_ptr<GameObject>> m_gameObjects;

    Camera m_camera = {};

    std::array<float, 4> m_clearColor = { 0.05f, 0.08f, 0.12f, 1.0f };
};


