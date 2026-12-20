#pragma once

#include <DirectXMath.h>

#include "Core/Vector3.h"

class Camera
{
public:
    void SetPosition(const Vector3& position);

    void SetTarget(const Vector3& target);

    void SetFieldOfView(float fieldOfView);

    void SetNearFar(float nearZ, float farZ);

    const Vector3& GetPosition() const;

    const Vector3& GetTarget() const;

    float GetFieldOfView() const;

    // 現在のnearクリップ距離を取得する
    float GetNearZ() const;

    // 現在のfarクリップ距離を取得する
    float GetFarZ() const;

    // DirectXへ渡すビュー行列を作る
    DirectX::XMMATRIX GetViewMatrix() const;

    DirectX::XMMATRIX GetProjectionMatrix(float aspectRatio) const;

private:
    Vector3 m_position = { 0.0f, 3.0f, -8.0f };

    Vector3 m_target = { 0.0f, 1.0f, 0.0f };

    float m_fieldOfView = 45.0f;

    float m_nearZ = 0.1f;

    float m_farZ = 200.0f;
};


