#include "Core/Input.h"

std::array<bool, 256> Input::m_currentKeys = {};

std::array<bool, 256> Input::m_pressedKeys = {};

std::array<bool, 256> Input::m_releasedKeys = {};

POINT Input::m_mousePosition = {};

void Input::Init()
{
    m_currentKeys.fill(false);

    m_pressedKeys.fill(false);
    m_releasedKeys.fill(false);

    m_mousePosition = {};
}

void Input::Update()
{
    m_pressedKeys.fill(false);
    m_releasedKeys.fill(false);
}

bool Input::IsKeyDown(int keyCode)
{
    // 無効なキーコードならfalseを返し、配列の範囲外を読まないようにする
    return IsValidKey(keyCode) && m_currentKeys[static_cast<size_t>(keyCode)];
}

bool Input::IsKeyPressed(int keyCode)
{
    if (!IsValidKey(keyCode))
    {
        return false;
    }

    const size_t index = static_cast<size_t>(keyCode);

    return m_pressedKeys[index];
}

bool Input::IsKeyReleased(int keyCode)
{
    if (!IsValidKey(keyCode))
    {
        return false;
    }

    const size_t index = static_cast<size_t>(keyCode);

    return m_releasedKeys[index];
}

bool Input::IsAnyKeyPressed()
{
    // 押しっぱなしではなく最初の1フレームだけtrueになるため、カウント開始が連続発火しない
    for (bool pressed : m_pressedKeys)
    {
        if (pressed)
        {
            return true;
        }
    }
    return false;
}

POINT Input::GetMousePosition()
{
    return m_mousePosition;
}

void Input::OnKeyDown(WPARAM keyCode)
{
    if (IsValidKey(static_cast<int>(keyCode)))
    {
        const size_t index = static_cast<size_t>(keyCode);

        if (!m_currentKeys[index])
        {
            m_pressedKeys[index] = true;
        }
        m_currentKeys[index] = true;
    }
}

void Input::OnKeyUp(WPARAM keyCode)
{
    if (IsValidKey(static_cast<int>(keyCode)))
    {
        const size_t index = static_cast<size_t>(keyCode);

        if (m_currentKeys[index])
        {
            m_releasedKeys[index] = true;
        }
        m_currentKeys[index] = false;
    }
}

void Input::OnMouseMove(LPARAM lParam)
{
    m_mousePosition.x = GET_X_LPARAM(lParam);
    m_mousePosition.y = GET_Y_LPARAM(lParam);
}

bool Input::IsValidKey(int keyCode)
{
    return keyCode >= 0 && keyCode < static_cast<int>(m_currentKeys.size());
}
