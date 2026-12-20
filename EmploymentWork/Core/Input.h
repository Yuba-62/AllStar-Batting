#pragma once

#include <Windows.h>
#include <windowsx.h>
#include <array>

// - SceneやGameObjectから簡単に参照できるようにするため
class Input
{
public:
    static void Init();

    // 1フレーム分、入力状態を進める
    static void Update();

    static bool IsKeyDown(int keyCode);

    // キーを押した瞬間の1フレームだけtrueを返す
    static bool IsKeyPressed(int keyCode);

    // キーを離した瞬間の1フレームだけtrueを返す
    static bool IsKeyReleased(int keyCode);

    static bool IsAnyKeyPressed();

    static POINT GetMousePosition();

    static void OnKeyDown(WPARAM keyCode);

    static void OnKeyUp(WPARAM keyCode);

    static void OnMouseMove(LPARAM lParam);

private:
    // 配列の範囲外アクセスを防ぐため、キーコードが0から255の範囲か確認する
    static bool IsValidKey(int keyCode);

private:
    static std::array<bool, 256> m_currentKeys;

    static std::array<bool, 256> m_pressedKeys;

    static std::array<bool, 256> m_releasedKeys;

    static POINT m_mousePosition;
};
