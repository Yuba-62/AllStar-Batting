#pragma once

#include <Windows.h>
#include <cstdint>

class Application
{
public:
    Application(uint32_t width, uint32_t height);

    ~Application();

    int Run();

    // DirectX11初期化時に、描画先のウィンドウハンドルが必要になる
    static HWND GetWindow();

    static uint32_t GetWidth();
    static uint32_t GetHeight();

private:
    bool InitApp();
    static void ToggleFullscreen();
    inline static bool m_fullscreen = false;
    inline static WINDOWPLACEMENT m_windowPlacement = { sizeof(WINDOWPLACEMENT) };
    inline static LONG_PTR m_windowStyle = 0;

    void UninitApp();

    int MainLoop();

    static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

private:
    static HINSTANCE m_hInst;

    // DirectX11はこのウィンドウに対して描画する
    static HWND m_hWnd;

    static uint32_t m_width;
    static uint32_t m_height;
};


