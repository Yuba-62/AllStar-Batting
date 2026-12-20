#include "Rendering/Camera.h"
#include <cmath>

#include <algorithm>

using namespace DirectX;

void Camera::SetPosition(const Vector3& position)
{
    m_position = position;
}

void Camera::SetTarget(const Vector3& target)
{
    m_target = target;
}

void Camera::SetFieldOfView(float fieldOfView)
{
    // 0度や180度に近すぎる値は投影行列が壊れやすいので、実用範囲に丸める
    m_fieldOfView = std::clamp(fieldOfView, 1.0f, 170.0f);
}

void Camera::SetNearFar(float nearZ, float farZ)
{
    // nearZ < farZ の関係が崩れると深度描画が不安定になる
    m_nearZ = std::max(0.01f, nearZ);
    m_farZ = std::max(m_nearZ + 1.0f, farZ);
}

const Vector3& Camera::GetPosition() const
{
    return m_position;
}

const Vector3& Camera::GetTarget() const
{
    return m_target;
}

float Camera::GetFieldOfView() const
{
    return m_fieldOfView;
}

float Camera::GetNearZ() const
{
    return m_nearZ;
}

float Camera::GetFarZ() const
{
    return m_farZ;
}

XMMATRIX Camera::GetViewMatrix() const
{
    // カメラの位置をDirectXMath用のベクトルへ変換したもの
    const XMVECTOR eye = XMVectorSet(m_position.x, m_position.y, m_position.z, 1.0f);

    // カメラが見る目標点をDirectXMath用のベクトルへ変換したもの
    const XMVECTOR focus = XMVectorSet(m_target.x, m_target.y, m_target.z, 1.0f);

    // 真上から見るカメラでは視線とY軸が平行になるため、画面上方向に-Zを使う。
    const XMVECTOR direction = XMVector3Normalize(focus - eye);
    const XMVECTOR up = std::fabs(XMVectorGetY(direction)) > 0.999f
        ? XMVectorSet(0.0f, 0.0f, -1.0f, 0.0f)
        : XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

    return XMMatrixLookAtLH(eye, focus, up);
}

XMMATRIX Camera::GetProjectionMatrix(float aspectRatio) const
{
    aspectRatio = std::max(0.01f, aspectRatio);

    // 視野角をDirectXMathが使うラジアンへ変換した値
    const float fovRadians = XMConvertToRadians(m_fieldOfView);

    return XMMatrixPerspectiveFovLH(fovRadians, aspectRatio, m_nearZ, m_farZ);
}


