#include "Scene/GameObject.h"

void GameObject::Start()
{
}

void GameObject::Update(float)
{
}

void GameObject::Draw()
{
}

Transform& GameObject::GetTransform()
{
    return m_transform;
}

const Transform& GameObject::GetTransform() const
{
    return m_transform;
}

void GameObject::SetActive(bool active)
{
    m_active = active;
}

bool GameObject::IsActive() const
{
    return m_active;
}


