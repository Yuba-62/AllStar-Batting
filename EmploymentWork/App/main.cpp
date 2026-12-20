#include "App/main.h"

#include "App/Application.h"

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
#if defined(DEBUG) || defined(_DEBUG)
    _CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
#endif

    Application app(SCREEN_WIDTH, SCREEN_HEIGHT);

    // 2. ゲームとDirectX11の初期化
    return app.Run();
}


