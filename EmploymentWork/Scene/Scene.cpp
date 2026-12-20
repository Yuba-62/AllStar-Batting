#include "Scene/Scene.h"

void Scene::Init()
{
}

void Scene::Uninit()
{
    // m_gameObjectsはunique_ptrなので、Sceneが破棄される時に自動で解放される
}

void Scene::Update(float deltaTime)
{
    // Sceneが持っているGameObjectを順番に更新する
    for (const auto& object : m_gameObjects)
    {
        if (object->IsActive())
        {
            object->Update(deltaTime);
        }
    }
}

void Scene::Draw()
{
    // Sceneが持っているGameObjectを順番に描画する
    for (const auto& object : m_gameObjects)
    {
        if (object->IsActive())
        {
            object->Draw();
        }
    }
}

Camera& Scene::GetCamera()
{
    return m_camera;
}

const Camera& Scene::GetCamera() const
{
    return m_camera;
}

const std::array<float, 4>& Scene::GetClearColor() const
{
    return m_clearColor;
}

void Scene::SetClearColor(float r, float g, float b, float a)
{
    m_clearColor = { r, g, b, a };
}


