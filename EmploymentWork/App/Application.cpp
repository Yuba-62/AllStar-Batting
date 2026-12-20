#include "App/Application.h"

#include <chrono>
#include <thread>

#include "App/Game.h"
#include "Core/Input.h"
#include "Rendering/Renderer.h"

// こうすると他のcppファイルから見えないため、名前の衝突を避けられる
namespace
{
    constexpr wchar_t CLASS_NAME[] = L"EmploymentWorkWindowClass";

    constexpr wchar_t WINDOW_NAME[] = L"野球バッティング";

    constexpr int TARGET_FPS = 60;
}

HINSTANCE Application::m_hInst = nullptr;

HWND Application::m_hWnd = nullptr;

uint32_t Application::m_width = 0;

uint32_t Application::m_height = 0;

Application::Application(uint32_t width, uint32_t height)
{
    m_width = width;
    m_height = height;

    // Windowsのタイマー精度を1msに近づける
    timeBeginPeriod(1);
}

Application::~Application()
{
    timeEndPeriod(1);
}

int Application::Run()
{
    // ウィンドウがないとDirectX11の描画先を作れないため、Game::Initより先
    if (!InitApp())
    {
        return -1;
    }

    const int exitCode = MainLoop();

    UninitApp();

    return exitCode;
}

HWND Application::GetWindow()
{
    return m_hWnd;
}

uint32_t Application::GetWidth()
{
    return m_width;
}

uint32_t Application::GetHeight()
{
    return m_height;
}

bool Application::InitApp()
{
    SetProcessDPIAware();
    m_hInst = GetModuleHandle(nullptr);
    if (m_hInst == nullptr)
    {
        return false;
    }

    WNDCLASSEX wc = {};
    wc.cbSize = sizeof(WNDCLASSEX);

    wc.style = CS_HREDRAW | CS_VREDRAW;

    wc.lpfnWndProc = WndProc;
    wc.hInstance = m_hInst;

    wc.hIcon = LoadIcon(nullptr, IDI_APPLICATION);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);

    // DirectXで毎フレーム塗りつぶすため、実際の見た目はRenderer側が決める
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);

    wc.lpszClassName = CLASS_NAME;
    wc.hIconSm = LoadIcon(nullptr, IDI_APPLICATION);

    if (!RegisterClassEx(&wc))
    {
        return false;
    }

    // DirectXの描画サイズと一致させたいので、まず1280x720として設定する
    RECT rc = {};
    rc.right = static_cast<LONG>(m_width);
    rc.bottom = static_cast<LONG>(m_height);

    constexpr DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;

    AdjustWindowRect(&rc, style, FALSE);

    m_hWnd = CreateWindowEx(
        0,
        CLASS_NAME,
        WINDOW_NAME,
        style,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        rc.right - rc.left,
        rc.bottom - rc.top,
        nullptr,
        nullptr,
        m_hInst,
        nullptr);

    // nullptrならウィンドウ作成失敗
    if (m_hWnd == nullptr)
    {
        return false;
    }

    ShowWindow(m_hWnd, SW_SHOWNORMAL);
    ToggleFullscreen();

    UpdateWindow(m_hWnd);

    SetFocus(m_hWnd);

    return true;
}

void Application::ToggleFullscreen()
{
    if (!m_fullscreen)
    {
        MONITORINFO monitor = { sizeof(MONITORINFO) };
        if (!GetMonitorInfo(MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST), &monitor)) return;
        GetWindowPlacement(m_hWnd, &m_windowPlacement);
        m_windowStyle = GetWindowLongPtr(m_hWnd, GWL_STYLE);
        SetWindowLongPtr(m_hWnd, GWL_STYLE, (m_windowStyle & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);
        SetWindowPos(m_hWnd, HWND_TOP, monitor.rcMonitor.left, monitor.rcMonitor.top,
            monitor.rcMonitor.right-monitor.rcMonitor.left, monitor.rcMonitor.bottom-monitor.rcMonitor.top,
            SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
        m_fullscreen = true;
    }
    else
    {
        SetWindowLongPtr(m_hWnd, GWL_STYLE, m_windowStyle);
        SetWindowPlacement(m_hWnd, &m_windowPlacement);
        SetWindowPos(m_hWnd, nullptr, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        m_fullscreen = false;
    }
}

void Application::UninitApp()
{
    if (m_hInst != nullptr)
    {
        UnregisterClass(CLASS_NAME, m_hInst);
    }

    // 誤って古いハンドルを使わないようにnullptrへ戻す
    m_hInst = nullptr;
    m_hWnd = nullptr;
}

int Application::MainLoop()
{
    // この中でRenderer::Initが呼ばれ、DirectX11の準備が始まる
    if (!Game::Init())
    {
        return -1;
    }

    MSG msg = {};

    auto previousTime = std::chrono::steady_clock::now();

    double accumulatedTime = 0.0;

    // 60FPSなら1フレームは約0.016666秒
    constexpr double fixedDeltaTime = 1.0 / TARGET_FPS;

    while (msg.message != WM_QUIT)
    {
        // 1フレームのゲーム更新に入る前に、溜まっているWindowsメッセージをすべて処理する
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);

            DispatchMessage(&msg);
        }

        if (msg.message == WM_QUIT)
        {
            break;
        }

        const auto currentTime = std::chrono::steady_clock::now();

        const std::chrono::duration<double> elapsedTime = currentTime - previousTime;
        previousTime = currentTime;
        accumulatedTime += elapsedTime.count();

        while (accumulatedTime >= fixedDeltaTime)
        {
            Game::Update(static_cast<float>(fixedDeltaTime));

            // 入力状態を1フレーム進める
            Input::Update();
            accumulatedTime -= fixedDeltaTime;
        }

        Game::Draw(static_cast<float>(accumulatedTime));

        if (IsIconic(m_hWnd)) std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    Game::Uninit();

    return static_cast<int>(msg.wParam);
}

LRESULT CALLBACK Application::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CLOSE:
        DestroyWindow(hWnd);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    case WM_KEYDOWN:
        if (wParam == VK_F11)
        {
            if (!(lParam & (1LL << 30))) ToggleFullscreen();
            return 0;
        }
        Input::OnKeyDown(wParam);
        if (wParam == VK_ESCAPE)
        {
            if (m_fullscreen) { ToggleFullscreen(); return 0; }
            PostMessage(hWnd, WM_CLOSE, 0, 0);
            return 0;
        }
        break;

    case WM_KEYUP:
        Input::OnKeyUp(wParam);
        return 0;

    case WM_LBUTTONDOWN:
        Input::OnMouseMove(lParam);
        Input::OnKeyDown(VK_LBUTTON);
        SetCapture(hWnd); // ウィンドウ外で離してもボタン解放を受け取る。
        return 0;

    case WM_LBUTTONUP:
        Input::OnMouseMove(lParam);
        Input::OnKeyUp(VK_LBUTTON);
        if (GetCapture() == hWnd) ReleaseCapture();
        return 0;

    case WM_CAPTURECHANGED:
    case WM_KILLFOCUS:
        Input::OnKeyUp(VK_LBUTTON);
        break;

    case WM_MOUSEMOVE:
        // SceneやGameObjectからInput::GetMousePositionで取得できる
        Input::OnMouseMove(lParam);
        return 0;

    case WM_SIZE:
        // DirectX11のバックバッファも同じサイズへ作り直す必要がある
        if (wParam != SIZE_MINIMIZED)
        {
            const uint32_t width = LOWORD(lParam);

            const uint32_t height = HIWORD(lParam);
            if (width > 0 && height > 0)
            {
                m_width = width;
                m_height = height;

                Renderer::Resize(width, height);
            }
        }
        return 0;
    }

    return DefWindowProc(hWnd, msg, wParam, lParam);
}


