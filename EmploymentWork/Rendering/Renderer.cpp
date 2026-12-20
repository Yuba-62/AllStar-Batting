#include "Rendering/Renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <d3dcompiler.h>
#include <string>
#include <unordered_map>
#include <vector>
#include <wincodec.h>

using Microsoft::WRL::ComPtr;
using namespace DirectX;

#pragma comment(lib, "windowscodecs.lib")

namespace
{
    // 太陽方向は「地面から太陽へ」。約78度の高い日差しを全素材と影で共有。
    const XMFLOAT4 NOON_SUN = { 0.18f, 1.0f, -0.12f, 0.0f };
    constexpr UINT SUN_SHADOW_SIZES[2] = { 4096, 4096 };
    // マウンドと左右の打席を同時に含める固定範囲。球を追従させない。
    constexpr float SUN_NEAR_SPAN = 36.0f;
    // 打席の後ろから奥の看板と建屋まで、支柱が落とす影の余白も含める。
    constexpr float SUN_FIELD_SPAN = 60.0f;
    constexpr float SUN_FIELD_CENTER_FORWARD = 20.0f;
    struct SunBuffer
    {
        XMMATRIX lightViewProjection[2];
        XMFLOAT4 direction;
        XMFLOAT4 options; // x:影有効 y:近景1テクセルのUV幅 z:ライティング有効 w:全体1テクセルの実寸(m)
    };
    ComPtr<ID3D11DepthStencilView> g_sunDepth[2];
    ComPtr<ID3D11ShaderResourceView> g_sunTexture[2];
    ComPtr<ID3D11SamplerState> g_sunSampler;
    ComPtr<ID3D11Buffer> g_sunBuffer;
    XMMATRIX g_sunViewProjection[2];
    int g_sunPass = -1;
    bool g_sunReady = false;
    ComPtr<ID3D11VertexShader> g_clothShader;
    ComPtr<ID3D11Texture2D> g_clothGrid;
    ComPtr<ID3D11ShaderResourceView> g_clothView;
    const float* g_uploadedCloth = nullptr;

    // 1回の2D描画で送れる最大頂点数。多すぎる頂点を誤って送らないための上限
    constexpr uint32_t MAX_2D_VERTICES = 65536;

    // 1回の3D描画で送れる最大頂点数。多すぎる頂点を誤って送らないための上限
    constexpr uint32_t MAX_3D_VERTICES = 65536;

    // 1回のテクスチャ付き3D描画で送れる最大頂点数。OBJを三角形化した頂点をまとめて送る
    constexpr uint32_t MAX_TEXTURED_3D_VERTICES = 131072;

    // 2D描画用Shaderへ渡す定数バッファ
    struct SpriteConstantBuffer
    {
        // 現在の画面サイズ。Sprite.hlslでピクセル座標をクリップ座標へ変換するために使う
        float screenSize[2];

        // ConstantBufferのサイズを16バイト単位にそろえるための余白
        float padding[2];
    };

    // 3D描画用Shaderへ渡す定数バッファ
    struct ModelConstantBuffer
    {
        XMMATRIX worldViewProjection;
        XMMATRIX world;
    };

    // 0.0fから1.0fのRGBAを、GPUテクスチャへ入れやすい32bit色に変換する
    // テクスチャ付き3Dモデル用Shaderへ渡す定数。行列、ライト、カメラ位置をまとめる
    struct TexturedModelConstantBuffer
    {
        // モデル空間からワールド空間へ変換する行列。法線やカメラ方向の計算にも使う
        XMMATRIX world;

        XMMATRIX worldViewProjection;

        XMFLOAT4 lightDirection;

        // カメラのワールド座標。スペキュラの反射方向計算に使う
        XMFLOAT4 cameraPosition;
    };

    uint32_t PackColor(float r, float g, float b, float a)
    {
        const auto toByte = [](float value) -> uint32_t
        {
            return static_cast<uint32_t>(std::clamp(value, 0.0f, 1.0f) * 255.0f + 0.5f);
        };

        return toByte(r) | (toByte(g) << 8) | (toByte(b) << 16) | (toByte(a) << 24);
    }

    // UTF-8/Shift-JIS系のstd::stringパスをWindows APIで使うwstringへ変換する
    std::wstring ToWidePath(const std::string& text)
    {
        if (text.empty())
        {
            return {};
        }

        int length = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, nullptr, 0);
        UINT codePage = CP_UTF8;
        if (length <= 0)
        {
            codePage = CP_ACP;
            length = MultiByteToWideChar(codePage, 0, text.c_str(), -1, nullptr, 0);
        }
        if (length <= 0)
        {
            return {};
        }

        std::wstring result(static_cast<size_t>(length), L'\0');
        MultiByteToWideChar(codePage, 0, text.c_str(), -1, result.data(), length);
        if (!result.empty() && result.back() == L'\0')
        {
            result.pop_back();
        }
        return result;
    }

    // UI文字列は毎フレーム繰り返し描くため、GPUテクスチャをキャッシュして負荷を抑える
    struct CachedTextTexture
    {
        Renderer::Texture texture;
        float contentWidth = 0.0f;
        float contentHeight = 0.0f;
        std::vector<Renderer::MeshVertex> panelMesh;
    };

    std::unordered_map<std::wstring, CachedTextTexture> g_textTextureCache;

    // アンチエイリアスの端がテクスチャ境界で欠けないよう、文字の周囲に透明な余白を付ける
    constexpr int TEXT_TEXTURE_PADDING = 3;
    constexpr size_t MAX_TEXT_CACHE_ENTRIES = 1024;

    // 文字列・サイズ・太さを一つのキーへまとめる。同じ表示は同じGPU画像を再利用できる
    std::wstring MakeTextCacheKey(const std::wstring& text, int pixelHeight, bool bold)
    {
        return std::to_wstring(pixelHeight) + (bold ? L"|B|" : L"|R|") + text;
    }

    CachedTextTexture CreateJapaneseTextTexture(
        ID3D11Device* device,
        const std::wstring& text,
        int pixelHeight,
        bool bold, bool buildPanelMesh = false)
    {
        CachedTextTexture result = {};
        if (device == nullptr || text.empty() || pixelHeight <= 0)
        {
            return result;
        }

        HDC memoryDc = CreateCompatibleDC(nullptr);
        if (memoryDc == nullptr)
        {
            return result;
        }

        HFONT font = CreateFontW(
            -pixelHeight,
            0,
            0,
            0,
            // 野球中継の選手名・球速表示のような力強さを出すため、太字は極太、通常字も中太にする
            bold ? FW_HEAVY : FW_MEDIUM,
            FALSE,
            FALSE,
            FALSE,
            DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS,
            CLIP_DEFAULT_PRECIS,
            // 細い斜線や数字もスコアボード上で潰れにくいClearType品質を使う
            CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS,
            // Windows標準搭載を確認できる游ゴシックを使い、素材ファイルなしで配布先でも日本語を表示する
            L"Yu Gothic");
        if (font == nullptr)
        {
            DeleteDC(memoryDc);
            return result;
        }

        HGDIOBJ oldFont = SelectObject(memoryDc, font);
        SetBkMode(memoryDc, TRANSPARENT);
        SetTextColor(memoryDc, RGB(255, 255, 255));

        RECT measuredRect = { 0, 0, 0, 0 };
        DrawTextW(
            memoryDc,
            text.c_str(),
            static_cast<int>(text.size()),
            &measuredRect,
            DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);

        const int contentWidth = (std::max)(measuredRect.right - measuredRect.left, 1L);
        const int contentHeight = (std::max)(measuredRect.bottom - measuredRect.top, static_cast<LONG>(pixelHeight));
        const int textureWidth = contentWidth + TEXT_TEXTURE_PADDING * 2;
        const int textureHeight = contentHeight + TEXT_TEXTURE_PADDING * 2;

        BITMAPINFO bitmapInfo = {};
        bitmapInfo.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bitmapInfo.bmiHeader.biWidth = textureWidth;
        bitmapInfo.bmiHeader.biHeight = -textureHeight;
        bitmapInfo.bmiHeader.biPlanes = 1;
        bitmapInfo.bmiHeader.biBitCount = 32;
        bitmapInfo.bmiHeader.biCompression = BI_RGB;

        void* dibPixels = nullptr;
        HBITMAP bitmap = CreateDIBSection(memoryDc, &bitmapInfo, DIB_RGB_COLORS, &dibPixels, nullptr, 0);
        if (bitmap == nullptr || dibPixels == nullptr)
        {
            SelectObject(memoryDc, oldFont);
            DeleteObject(font);
            DeleteDC(memoryDc);
            return result;
        }

        HGDIOBJ oldBitmap = SelectObject(memoryDc, bitmap);
        std::memset(dibPixels, 0, static_cast<size_t>(textureWidth) * textureHeight * 4u);

        RECT drawRect = {
            TEXT_TEXTURE_PADDING,
            TEXT_TEXTURE_PADDING,
            TEXT_TEXTURE_PADDING + contentWidth,
            TEXT_TEXTURE_PADDING + contentHeight
        };
        DrawTextW(
            memoryDc,
            text.c_str(),
            static_cast<int>(text.size()),
            &drawRect,
            DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);

        auto* pixelBytes = static_cast<unsigned char*>(dibPixels);
        const size_t pixelCount = static_cast<size_t>(textureWidth) * textureHeight;
        for (size_t pixelIndex = 0; pixelIndex < pixelCount; ++pixelIndex)
        {
            unsigned char* pixel = pixelBytes + pixelIndex * 4u;
            const unsigned char coverage = (std::max)(pixel[0], (std::max)(pixel[1], pixel[2]));
            pixel[0] = 255;
            pixel[1] = 255;
            pixel[2] = 255;
            pixel[3] = coverage;
        }

        if (buildPanelMesh)
        {
            // 同じ行で連続する文字画素を1枚の四角形へまとめる。
            for (int y = 0; y < textureHeight; ++y) for (int x = 0; x < textureWidth;)
            {
                if (pixelBytes[(y * textureWidth + x) * 4 + 3] < 128) { ++x; continue; }
                const int first = x;
                while (x < textureWidth && pixelBytes[(y * textureWidth + x) * 4 + 3] >= 128) ++x;
                const auto vertex = [&](int px, int py) {
                    Renderer::MeshVertex v;
                    v.position = {contentWidth * .5f + TEXT_TEXTURE_PADDING - px,
                        contentHeight * .5f + TEXT_TEXTURE_PADDING - py, 0};
                    v.normal = {0, 0, 1};
                    return v;
                };
                const auto tl=vertex(first,y), tr=vertex(x,y), bl=vertex(first,y+1), br=vertex(x,y+1);
                result.panelMesh.insert(result.panelMesh.end(), {tl,tr,br,tl,br,bl});
            }
        }

        D3D11_TEXTURE2D_DESC textureDesc = {};
        textureDesc.Width = static_cast<UINT>(textureWidth);
        textureDesc.Height = static_cast<UINT>(textureHeight);
        textureDesc.MipLevels = 1;
        textureDesc.ArraySize = 1;
        textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        textureDesc.SampleDesc.Count = 1;
        textureDesc.Usage = D3D11_USAGE_DEFAULT;
        textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

        D3D11_SUBRESOURCE_DATA initialData = {};
        initialData.pSysMem = dibPixels;
        initialData.SysMemPitch = static_cast<UINT>(textureWidth * 4);

        ComPtr<ID3D11Texture2D> gpuTexture;
        if (SUCCEEDED(device->CreateTexture2D(&textureDesc, &initialData, gpuTexture.GetAddressOf())) &&
            SUCCEEDED(device->CreateShaderResourceView(
                gpuTexture.Get(),
                nullptr,
                result.texture.shaderResourceView.GetAddressOf())))
        {
            result.texture.width = static_cast<uint32_t>(textureWidth);
            result.texture.height = static_cast<uint32_t>(textureHeight);
            result.contentWidth = static_cast<float>(contentWidth);
            result.contentHeight = static_cast<float>(contentHeight);
        }

        SelectObject(memoryDc, oldBitmap);
        SelectObject(memoryDc, oldFont);
        DeleteObject(bitmap);
        DeleteObject(font);
        DeleteDC(memoryDc);
        return result;
    }

    const CachedTextTexture* FindOrCreateTextTexture(
        ID3D11Device* device,
        const char* utf8Text,
        float fontSizePixels,
        bool bold, bool buildPanelMesh = false)
    {
        if (utf8Text == nullptr || utf8Text[0] == '\0' || fontSizePixels <= 0.0f)
        {
            return nullptr;
        }

        const std::wstring wideText = ToWidePath(utf8Text);
        if (wideText.empty())
        {
            return nullptr;
        }

        const int pixelHeight = (std::max)(static_cast<int>(std::lround(fontSizePixels)), 1);
        const std::wstring cacheKey = MakeTextCacheKey(wideText, pixelHeight, bold) + (buildPanelMesh ? L"|panel" : L"");
        const auto found = g_textTextureCache.find(cacheKey);
        if (found != g_textTextureCache.end())
        {
            return &found->second;
        }

        // 速度などの可変数値で無制限に増えないよう、十分大きな上限を超えた時だけまとめて作り直す
        if (g_textTextureCache.size() >= MAX_TEXT_CACHE_ENTRIES)
        {
            g_textTextureCache.clear();
        }

        CachedTextTexture created = CreateJapaneseTextTexture(device, wideText, pixelHeight, bold, buildPanelMesh);
        const auto inserted = g_textTextureCache.emplace(cacheKey, std::move(created));
        return &inserted.first->second;
    }
}

// DirectX11のGPUリソースを作成するためのDevice
ComPtr<ID3D11Device> Renderer::m_device;
// DirectX11の描画命令をGPUへ送るためのDeviceContext
ComPtr<ID3D11DeviceContext> Renderer::m_context;
// 表示用のバックバッファを管理するSwapChain
ComPtr<IDXGISwapChain> Renderer::m_swapChain;
ComPtr<ID3D11RenderTargetView> Renderer::m_renderTargetView;
// 奥行き情報を保存するDepthStencil用Texture
ComPtr<ID3D11Texture2D> Renderer::m_depthStencilBuffer;
// DepthStencilBufferを描画パイプラインへ渡すためのView
ComPtr<ID3D11DepthStencilView> Renderer::m_depthStencilView;
// 作成できたDirectXの機能レベル
D3D_FEATURE_LEVEL Renderer::m_featureLevel = D3D_FEATURE_LEVEL_11_0;
// 2D描画用の頂点Shader
ComPtr<ID3D11VertexShader> Renderer::m_vertexShader2D;
// 2D描画用のピクセルShader
ComPtr<ID3D11PixelShader> Renderer::m_pixelShader2D;
// 2D頂点の並び方をGPUへ教えるInputLayout
ComPtr<ID3D11InputLayout> Renderer::m_inputLayout2D;
// 2D描画用頂点を一時的に入れるVertexBuffer
ComPtr<ID3D11Buffer> Renderer::m_vertexBuffer2D;
// 2D Shaderへ画面サイズを渡すConstantBuffer
ComPtr<ID3D11Buffer> Renderer::m_constantBuffer2D;
// 3D描画用の頂点Shader
ComPtr<ID3D11VertexShader> Renderer::m_vertexShader3D;
// 3D描画用のピクセルShader
ComPtr<ID3D11PixelShader> Renderer::m_pixelShader3D;
ComPtr<ID3D11PixelShader> Renderer::m_netPixelShader;
// 3D頂点の並び方をGPUへ教えるInputLayout
ComPtr<ID3D11InputLayout> Renderer::m_inputLayout3D;
// 3D描画用頂点を一時的に入れるVertexBuffer
ComPtr<ID3D11Buffer> Renderer::m_vertexBuffer3D;
// 3D Shaderへ行列を渡すConstantBuffer
ComPtr<ID3D11Buffer> Renderer::m_constantBuffer3D;
// テクスチャ付き3Dモデル用の頂点シェーダー
ComPtr<ID3D11VertexShader> Renderer::m_texturedVertexShader3D;
// テクスチャ付き3Dモデル用のピクセルシェーダー
ComPtr<ID3D11PixelShader> Renderer::m_texturedPixelShader3D;
// テクスチャ付き3Dモデル用のInputLayout
ComPtr<ID3D11InputLayout> Renderer::m_texturedInputLayout3D;
// テクスチャ付き3Dモデル用のVertexBuffer
ComPtr<ID3D11Buffer> Renderer::m_texturedVertexBuffer3D;
// テクスチャ付き3Dモデル用のConstantBuffer
ComPtr<ID3D11Buffer> Renderer::m_texturedConstantBuffer3D;
// 半透明を有効にするBlendState
ComPtr<ID3D11BlendState> Renderer::m_alphaBlendState;
// 3D描画用に深度判定を有効化するDepthStencilState
ComPtr<ID3D11DepthStencilState> Renderer::m_depthEnableState;
ComPtr<ID3D11DepthStencilState> Renderer::m_depthReadOnlyState;
// 2D描画用に深度判定を無効化するDepthStencilState
ComPtr<ID3D11DepthStencilState> Renderer::m_depthDisableState;
// テクスチャを読む時の補間方法を決めるSamplerState
ComPtr<ID3D11SamplerState> Renderer::m_samplerState;
// 裏面カリングをしないRasterizerState
ComPtr<ID3D11RasterizerState> Renderer::m_cullNoneRasterizerState;
// 単色図形を描く時に使う白テクスチャ
Renderer::Texture Renderer::m_whiteTexture;
Camera Renderer::m_camera;
uint32_t Renderer::m_screenWidth = 0;
uint32_t Renderer::m_screenHeight = 0;
float Renderer::m_activeViewportWidth = 0.0f;
float Renderer::m_frameRemainderSeconds = 0.0f;
float Renderer::m_activeViewportHeight = 0.0f;

uint32_t Renderer::m_vertexBuffer2DWriteOffset = 0;
uint32_t Renderer::m_vertexBuffer3DWriteOffset = 0;
uint32_t Renderer::m_texturedVertexBuffer3DWriteOffset = 0;

bool Renderer::Init(HWND hWnd, uint32_t width, uint32_t height)
{
    DXGI_SWAP_CHAIN_DESC desc = {};
    desc.BufferCount = 1;
    desc.BufferDesc.Width = width;
    desc.BufferDesc.Height = height;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferDesc.RefreshRate.Numerator = 60;
    desc.BufferDesc.RefreshRate.Denominator = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = hWnd;
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    constexpr std::array<D3D_FEATURE_LEVEL, 2> featureLevels = {
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_0,
    };

    UINT flags = 0;
#if defined(DEBUG) || defined(_DEBUG)
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        flags,
        featureLevels.data(),
        static_cast<UINT>(featureLevels.size()),
        D3D11_SDK_VERSION,
        &desc,
        m_swapChain.GetAddressOf(),
        m_device.GetAddressOf(),
        &m_featureLevel,
        m_context.GetAddressOf());

#if defined(DEBUG) || defined(_DEBUG)
    if (FAILED(hr))
    {
        flags &= ~D3D11_CREATE_DEVICE_DEBUG;
        hr = D3D11CreateDeviceAndSwapChain(
            nullptr,
            D3D_DRIVER_TYPE_HARDWARE,
            nullptr,
            flags,
            featureLevels.data(),
            static_cast<UINT>(featureLevels.size()),
            D3D11_SDK_VERSION,
            &desc,
            m_swapChain.ReleaseAndGetAddressOf(),
            m_device.ReleaseAndGetAddressOf(),
            &m_featureLevel,
            m_context.ReleaseAndGetAddressOf());
    }
#endif

    if (FAILED(hr))
    {
        MessageBox(nullptr, L"DirectX11の描画初期化に失敗しました。", L"描画エラー", MB_OK);
        return false;
    }

    if (!CreateBackBuffer(width, height) ||
        !CreateDepthBuffer(width, height) ||
        !CreateRenderStates() ||
        !CreateSunShadowResources() ||
        !Create2DResources() ||
        !Create3DResources() ||
        !CreateTextured3DResources() ||
        !CreateDefaultTextures())
    {
        return false;
    }

    return true;
}

void Renderer::Uninit()
{
    g_clothView.Reset(); g_clothGrid.Reset(); g_clothShader.Reset();
    // 終了前にContextへバインド済みのTexture/Buffer/Shaderを外す
    // これをしないと、ComPtrをResetしてもGPU側の参照が少し残ってメモリリークのように見える場合がある
    if (m_context != nullptr)
    {
        m_context->ClearState();
        m_context->Flush();
    }

    // 日本語UI用にキャッシュした文字テクスチャも、Deviceより先に解放する
    g_textTextureCache.clear();
    for (int i = 0; i < 2; ++i)
    {
        g_sunDepth[i].Reset();
        g_sunTexture[i].Reset();
    }
    g_sunSampler.Reset();
    g_sunBuffer.Reset();
    g_sunPass = -1;
    g_sunReady = false;
    m_whiteTexture = {};
    m_samplerState.Reset();
    m_cullNoneRasterizerState.Reset();
    m_depthDisableState.Reset();
    m_depthEnableState.Reset();
    m_depthReadOnlyState.Reset();
    m_alphaBlendState.Reset();
    m_constantBuffer3D.Reset();
    m_vertexBuffer3D.Reset();
    m_inputLayout3D.Reset();
    m_pixelShader3D.Reset();
    m_netPixelShader.Reset();
    m_vertexShader3D.Reset();
    m_texturedConstantBuffer3D.Reset();
    m_texturedVertexBuffer3D.Reset();
    m_texturedInputLayout3D.Reset();
    m_texturedPixelShader3D.Reset();
    m_texturedVertexShader3D.Reset();
    m_constantBuffer2D.Reset();
    m_vertexBuffer2D.Reset();
    m_inputLayout2D.Reset();
    m_pixelShader2D.Reset();
    m_vertexShader2D.Reset();
    m_depthStencilView.Reset();
    m_depthStencilBuffer.Reset();
    m_renderTargetView.Reset();
    m_swapChain.Reset();
    m_context.Reset();
    m_device.Reset();
}

void Renderer::BeginFrame(float r, float g, float b, float a, float frameRemainderSeconds)
{
    g_uploadedCloth=nullptr;
    m_frameRemainderSeconds = frameRemainderSeconds;
    g_sunReady = false;
    g_sunPass = -1;
    m_vertexBuffer2DWriteOffset = 0;
    m_vertexBuffer3DWriteOffset = 0;
    m_texturedVertexBuffer3DWriteOffset = 0;

    const float clearColor[4] = { r, g, b, a };
    m_context->OMSetRenderTargets(1, m_renderTargetView.GetAddressOf(), m_depthStencilView.Get());
    ResetViewport();
    m_context->ClearRenderTargetView(m_renderTargetView.Get(), clearColor);
    if (m_depthStencilView != nullptr)
    {
        m_context->ClearDepthStencilView(m_depthStencilView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    }

    // 画面サイズは1フレーム中に変わらないため、2D用定数バッファはここで1回だけ更新する
    SpriteConstantBuffer constantData = {};
    constantData.screenSize[0] = static_cast<float>(m_screenWidth);
    constantData.screenSize[1] = static_cast<float>(m_screenHeight);

    D3D11_MAPPED_SUBRESOURCE mappedConstantBuffer = {};
    if (SUCCEEDED(m_context->Map(m_constantBuffer2D.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedConstantBuffer)))
    {
        std::memcpy(mappedConstantBuffer.pData, &constantData, sizeof(constantData));
        m_context->Unmap(m_constantBuffer2D.Get(), 0);
    }
}

void Renderer::EndFrame()
{
    m_swapChain->Present(1, 0);
}

void Renderer::Resize(uint32_t width, uint32_t height)
{
    if (m_swapChain == nullptr || width == 0 || height == 0)
    {
        return;
    }

    m_context->OMSetRenderTargets(0, nullptr, nullptr);
    m_depthStencilView.Reset();
    m_depthStencilBuffer.Reset();
    m_renderTargetView.Reset();

    if (SUCCEEDED(m_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0)))
    {
        CreateBackBuffer(width, height);
        CreateDepthBuffer(width, height);
    }
}

uint32_t Renderer::GetScreenWidth() noexcept
{
    return m_screenWidth;
}

uint32_t Renderer::GetScreenHeight() noexcept
{
    return m_screenHeight;
}

ID3D11Device* Renderer::GetDevice()
{
    return m_device.Get();
}

ID3D11DeviceContext* Renderer::GetContext()
{
    return m_context.Get();
}

void Renderer::SetCamera(const Camera& camera)
{
    m_camera = camera;
}

void Renderer::SetViewport(float x, float y, float width, float height)
{
    if (m_context == nullptr)
    {
        return;
    }

    // 0以下のサイズをDirectXへ渡すと描画できないため、最低1ピクセルへ丸める
    const float safeWidth = std::max(width, 1.0f);
    const float safeHeight = std::max(height, 1.0f);

    D3D11_VIEWPORT viewport = {};
    viewport.TopLeftX = x;
    viewport.TopLeftY = y;
    viewport.Width = safeWidth;
    viewport.Height = safeHeight;
    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;
    m_context->RSSetViewports(1, &viewport);

    // 3Dの投影行列は現在のビューポートの縦横比を使う
    m_activeViewportWidth = safeWidth;
    m_activeViewportHeight = safeHeight;
}

void Renderer::ResetViewport()
{
    SetViewport(0.0f, 0.0f, static_cast<float>(m_screenWidth), static_cast<float>(m_screenHeight));
}

void Renderer::ClearDepth()
{
    if (m_context == nullptr || m_depthStencilView == nullptr)
    {
        return;
    }

    // 色は消さず、深度だけを1.0へ戻す
    m_context->ClearDepthStencilView(m_depthStencilView.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
}

void Renderer::DrawSprite(float x, float y, float width, float height, const Texture* texture, float r, float g, float b, float a)
{
    const Vertex2D vertices[] = {
        { x, y, 0.0f, 0.0f, r, g, b, a },
        { x + width, y, 1.0f, 0.0f, r, g, b, a },
        { x, y + height, 0.0f, 1.0f, r, g, b, a },
        { x + width, y, 1.0f, 0.0f, r, g, b, a },
        { x + width, y + height, 1.0f, 1.0f, r, g, b, a },
        { x, y + height, 0.0f, 1.0f, r, g, b, a },
    };

    DrawTriangles2D(vertices, static_cast<uint32_t>(std::size(vertices)), texture);
}

void Renderer::DrawFilledRect(float x, float y, float width, float height, float r, float g, float b, float a)
{
    DrawSprite(x, y, width, height, &m_whiteTexture, r, g, b, a);
}

void Renderer::DrawSkyGradient(float width, float height)
{
    const Vertex2D tl{0,0,0,0,.23f,.46f,.64f,1}, tr{width,0,1,0,.23f,.46f,.64f,1};
    const Vertex2D bl{0,height,0,1,.71f,.80f,.84f,1}, br{width,height,1,1,.71f,.80f,.84f,1};
    const Vertex2D sky[]{tl,tr,bl,tr,br,bl};
    DrawTriangles2D(sky,6,&m_whiteTexture);
}

void Renderer::DrawTextUtf8(
    float x,
    float y,
    const char* text,
    float fontSizePixels,
    float r,
    float g,
    float b,
    float a,
    bool bold)
{
    const CachedTextTexture* cachedText = FindOrCreateTextTexture(m_device.Get(), text, fontSizePixels, bold);
    if (cachedText == nullptr || cachedText->texture.shaderResourceView == nullptr)
    {
        return;
    }

    DrawSprite(
        x - static_cast<float>(TEXT_TEXTURE_PADDING),
        y - static_cast<float>(TEXT_TEXTURE_PADDING),
        static_cast<float>(cachedText->texture.width),
        static_cast<float>(cachedText->texture.height),
        &cachedText->texture,
        r,
        g,
        b,
        a);
}

void Renderer::DrawCenteredScaledTextUtf8(float centerX, float centerY, const char* text,
    float fontSizePixels, float scale, float r, float g, float b)
{
    if (scale <= 0.0f) return;
    const CachedTextTexture* cachedText = FindOrCreateTextTexture(m_device.Get(), text, fontSizePixels, true);
    if (cachedText == nullptr || cachedText->texture.shaderResourceView == nullptr) return;
    DrawSprite(
        centerX - (cachedText->contentWidth * 0.5f + TEXT_TEXTURE_PADDING) * scale,
        centerY - (cachedText->contentHeight * 0.5f + TEXT_TEXTURE_PADDING) * scale,
        static_cast<float>(cachedText->texture.width) * scale,
        static_cast<float>(cachedText->texture.height) * scale,
        &cachedText->texture, r, g, b, 1.0f);
}

void Renderer::DrawPanelText3D(const Vector3& center, float maxWidth, float maxHeight,
    const char* text, float r, float g, float b, bool facePitcher)
{
    const auto* cached = FindOrCreateTextTexture(m_device.Get(), text, 64.0f, true, true);
    if (!cached || cached->panelMesh.empty() || maxWidth <= 0 || maxHeight <= 0) return;
    const float scale = (std::min)(maxWidth / cached->contentWidth, maxHeight / cached->contentHeight);
    auto mesh = cached->panelMesh;
    for (auto& vertex : mesh) { vertex.r = r; vertex.g = g; vertex.b = b; }
    DrawTriangleMesh(mesh, center, {0, facePitcher ? DirectX::XM_PI : 0.0f, 0}, {scale, scale, scale});
}

float Renderer::MeasureTextUtf8(const char* text, float fontSizePixels, bool bold)
{
    const CachedTextTexture* cachedText = FindOrCreateTextTexture(m_device.Get(), text, fontSizePixels, bold);
    return (cachedText != nullptr) ? cachedText->contentWidth : 0.0f;
}

void Renderer::DrawLine(float x1, float y1, float x2, float y2, float thickness, float r, float g, float b, float a)
{
    const float dx = x2 - x1;

    const float dy = y2 - y1;

    // 線分の長さ。0に近い場合は線として描けないため処理をやめる
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length <= 0.001f || thickness <= 0.0f)
    {
        return;
    }

    const float normalX = -dy / length;

    const float normalY = dx / length;

    const float halfThickness = thickness * 0.5f;

    const float offsetX = normalX * halfThickness;

    const float offsetY = normalY * halfThickness;

    // DirectXの標準カリングでは裏向きの三角形が消えるため、
    const Vertex2D vertices[] = {
        { x1 + offsetX, y1 + offsetY, 0.0f, 0.0f, r, g, b, a },
        { x1 - offsetX, y1 - offsetY, 0.0f, 1.0f, r, g, b, a },
        { x2 + offsetX, y2 + offsetY, 1.0f, 0.0f, r, g, b, a },
        { x2 + offsetX, y2 + offsetY, 1.0f, 0.0f, r, g, b, a },
        { x1 - offsetX, y1 - offsetY, 0.0f, 1.0f, r, g, b, a },
        { x2 - offsetX, y2 - offsetY, 1.0f, 1.0f, r, g, b, a },
    };

    DrawTriangles2D(vertices, static_cast<uint32_t>(std::size(vertices)), &m_whiteTexture);
}

void Renderer::DrawFilledCircle(float centerX, float centerY, float radius, float r, float g, float b, float a, int segments)
{
    if (radius <= 0.0f)
    {
        return;
    }

    segments = std::max(segments, 8);
    constexpr float PI = 3.1415926535f;

    std::vector<Vertex2D> vertices;
    vertices.reserve(static_cast<size_t>(segments) * 3);
    for (int i = 0; i < segments; ++i)
    {
        const float angle1 = (static_cast<float>(i) / static_cast<float>(segments)) * PI * 2.0f;

        const float angle2 = (static_cast<float>(i + 1) / static_cast<float>(segments)) * PI * 2.0f;

        vertices.push_back({ centerX, centerY, 0.5f, 0.5f, r, g, b, a });
        vertices.push_back({ centerX + std::cos(angle1) * radius, centerY + std::sin(angle1) * radius, 0.0f, 0.0f, r, g, b, a });
        vertices.push_back({ centerX + std::cos(angle2) * radius, centerY + std::sin(angle2) * radius, 1.0f, 1.0f, r, g, b, a });
    }

    DrawTriangles2D(vertices.data(), static_cast<uint32_t>(vertices.size()), &m_whiteTexture);
}

void Renderer::DrawCircleOutline(float centerX, float centerY, float radius, float thickness,
    float r, float g, float b, float a)
{
    if (radius <= 0.0f || thickness <= 0.0f) return;

    constexpr int segments = 96;
    constexpr float radiansPerSegment = 6.28318530718f / segments;
    const float outerRadius = radius + thickness * 0.5f;
    const float innerRadius = (std::max)(0.0f, radius - thickness * 0.5f);
    // 内外の縁を1画素かけて透明にし、縮小時も画素単位で線が飛ばないようにする。
    constexpr float featherPixels = 1.0f;
    const float radii[] = {(std::max)(0.0f, innerRadius - featherPixels),
        innerRadius, outerRadius, outerRadius + featherPixels};
    Vertex2D vertices[segments * 18];
    const auto spoke = [&](int segment) {
        const float x = std::cos(segment * radiansPerSegment);
        const float y = std::sin(segment * radiansPerSegment);
        std::array<Vertex2D, 4> points{};
        for (int edge = 0; edge < 4; ++edge)
        {
            const float alpha = (edge == 0 || edge == 3) ? 0.0f : a;
            points[edge] = {centerX + x * radii[edge], centerY + y * radii[edge], 0, 0, r, g, b, alpha};
        }
        return points;
    };
    const auto first = spoke(0);
    auto current = first;
    for (int i = 0; i < segments; ++i)
    {
        const auto next = i + 1 == segments ? first : spoke(i + 1);
        for (int band = 0; band < 3; ++band)
        {
            auto* quad = vertices + i * 18 + band * 6;
            quad[0] = current[band];
            quad[1] = current[band + 1];
            quad[2] = next[band + 1];
            quad[3] = current[band];
            quad[4] = next[band + 1];
            quad[5] = next[band];
        }
        current = next;
    }
    DrawTriangles2D(vertices, segments * 18, &m_whiteTexture);
}

Renderer::Texture Renderer::CreateSolidTexture(uint32_t colorRGBA, uint32_t width, uint32_t height)
{
    width = std::max(1u, width);
    height = std::max(1u, height);
    std::vector<uint32_t> pixels(static_cast<size_t>(width) * height, colorRGBA);

    D3D11_TEXTURE2D_DESC textureDesc = {};
    textureDesc.Width = width;
    textureDesc.Height = height;
    textureDesc.MipLevels = 1;
    textureDesc.ArraySize = 1;
    textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    textureDesc.SampleDesc.Count = 1;
    textureDesc.Usage = D3D11_USAGE_DEFAULT;
    textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA data = {};
    data.pSysMem = pixels.data();
    data.SysMemPitch = width * sizeof(uint32_t);

    Texture texture = {};
    ComPtr<ID3D11Texture2D> gpuTexture;
    if (SUCCEEDED(m_device->CreateTexture2D(&textureDesc, &data, gpuTexture.GetAddressOf())) &&
        SUCCEEDED(m_device->CreateShaderResourceView(gpuTexture.Get(), nullptr, texture.shaderResourceView.GetAddressOf())))
    {
        texture.width = width;
        texture.height = height;
    }

    return texture;
}

Renderer::Texture Renderer::CreateCheckerTexture(uint32_t colorA, uint32_t colorB, uint32_t size, uint32_t cellSize)
{
    size = std::max(2u, size);
    cellSize = std::max(1u, cellSize);

    std::vector<uint32_t> pixels(static_cast<size_t>(size) * size);
    for (uint32_t y = 0; y < size; ++y)
    {
        for (uint32_t x = 0; x < size; ++x)
        {
            const bool useA = ((x / cellSize) + (y / cellSize)) % 2 == 0;
            pixels[static_cast<size_t>(y) * size + x] = useA ? colorA : colorB;
        }
    }

    D3D11_TEXTURE2D_DESC textureDesc = {};
    textureDesc.Width = size;
    textureDesc.Height = size;
    textureDesc.MipLevels = 1;
    textureDesc.ArraySize = 1;
    textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    textureDesc.SampleDesc.Count = 1;
    textureDesc.Usage = D3D11_USAGE_DEFAULT;
    textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA data = {};
    data.pSysMem = pixels.data();
    data.SysMemPitch = size * sizeof(uint32_t);

    Texture texture = {};
    ComPtr<ID3D11Texture2D> gpuTexture;
    if (SUCCEEDED(m_device->CreateTexture2D(&textureDesc, &data, gpuTexture.GetAddressOf())) &&
        SUCCEEDED(m_device->CreateShaderResourceView(gpuTexture.Get(), nullptr, texture.shaderResourceView.GetAddressOf())))
    {
        texture.width = size;
        texture.height = size;
    }

    return texture;
}

Renderer::Texture Renderer::LoadTextureFromFile(const std::string& filePath)
{
    Texture texture = {};
    if (m_device == nullptr || filePath.empty())
    {
        return texture;
    }

    // WICはjpg/pngなどをWindows標準機能で読み込むための仕組み。COM初期化済みでなければここで初期化する
    const HRESULT comResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool shouldUninitializeCom = (comResult == S_OK || comResult == S_FALSE);
    if (FAILED(comResult) && comResult != RPC_E_CHANGED_MODE)
    {
        return texture;
    }

    ComPtr<IWICImagingFactory> factory;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(factory.GetAddressOf()));
    if (FAILED(hr))
    {
        if (shouldUninitializeCom)
        {
            CoUninitialize();
        }
        return texture;
    }

    const std::array<std::string, 3> candidatePaths = {
        filePath,
        std::string("EmploymentWork\\") + filePath,
        std::string("..\\..\\EmploymentWork\\") + filePath,
    };

    ComPtr<IWICBitmapDecoder> decoder;
    for (const std::string& candidatePath : candidatePaths)
    {
        const std::wstring widePath = ToWidePath(candidatePath);
        if (!widePath.empty() &&
            SUCCEEDED(factory->CreateDecoderFromFilename(widePath.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, decoder.ReleaseAndGetAddressOf())))
        {
            break;
        }
    }

    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    if (decoder != nullptr &&
        SUCCEEDED(decoder->GetFrame(0, frame.GetAddressOf())) &&
        SUCCEEDED(factory->CreateFormatConverter(converter.GetAddressOf())) &&
        SUCCEEDED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom)))
    {
        UINT width = 0;
        UINT height = 0;
        converter->GetSize(&width, &height);
        if (width > 0 && height > 0)
        {
            // 画像ピクセルをCPUメモリへRGBAで展開し、そのままGPUテクスチャとして作成する
            std::vector<uint32_t> pixels(static_cast<size_t>(width) * static_cast<size_t>(height));
            const UINT stride = width * sizeof(uint32_t);
            const UINT bufferSize = stride * height;
            if (SUCCEEDED(converter->CopyPixels(nullptr, stride, bufferSize, reinterpret_cast<BYTE*>(pixels.data()))))
            {
                D3D11_TEXTURE2D_DESC textureDesc = {};
                textureDesc.Width = width;
                textureDesc.Height = height;
                textureDesc.MipLevels = 1;
                textureDesc.ArraySize = 1;
                textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                textureDesc.SampleDesc.Count = 1;
                textureDesc.Usage = D3D11_USAGE_DEFAULT;
                textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

                D3D11_SUBRESOURCE_DATA data = {};
                data.pSysMem = pixels.data();
                data.SysMemPitch = stride;

                ComPtr<ID3D11Texture2D> gpuTexture;
                if (SUCCEEDED(m_device->CreateTexture2D(&textureDesc, &data, gpuTexture.GetAddressOf())) &&
                    SUCCEEDED(m_device->CreateShaderResourceView(gpuTexture.Get(), nullptr, texture.shaderResourceView.GetAddressOf())))
                {
                    texture.width = width;
                    texture.height = height;
                }
            }
        }
    }

    // CoUninitializeより先にWIC関連のCOMオブジェクトを解放する
    // 先にCOMを終了すると、ComPtrのデストラクタが後からReleaseしてclient.h内で例外になることがある
    converter.Reset();
    frame.Reset();
    decoder.Reset();
    factory.Reset();

    if (shouldUninitializeCom)
    {
        CoUninitialize();
    }
    return texture;
}

void Renderer::DrawCube(const Vector3& position, const Vector3& scale, float r, float g, float b, float a)
{
    const float hx = scale.x * 0.5f;

    const float hy = scale.y * 0.5f;

    const float hz = scale.z * 0.5f;

    const std::array<Vector3, 8> p = {
        Vector3{ position.x - hx, position.y - hy, position.z - hz },
        Vector3{ position.x + hx, position.y - hy, position.z - hz },
        Vector3{ position.x + hx, position.y + hy, position.z - hz },
        Vector3{ position.x - hx, position.y + hy, position.z - hz },
        Vector3{ position.x - hx, position.y - hy, position.z + hz },
        Vector3{ position.x + hx, position.y - hy, position.z + hz },
        Vector3{ position.x + hx, position.y + hy, position.z + hz },
        Vector3{ position.x - hx, position.y + hy, position.z + hz },
    };

    const auto v = [&](int index) -> Vertex3D
    {
        return { p[index].x, p[index].y, p[index].z, r, g, b, a };
    };

    const Vertex3D vertices[] = {
        v(0), v(2), v(1), v(0), v(3), v(2),
        v(4), v(5), v(6), v(4), v(6), v(7),
        v(0), v(4), v(7), v(0), v(7), v(3),
        v(1), v(2), v(6), v(1), v(6), v(5),
        v(3), v(7), v(6), v(3), v(6), v(2),
        v(0), v(1), v(5), v(0), v(5), v(4),
    };

    DrawVertices3D(vertices, static_cast<uint32_t>(std::size(vertices)), D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, XMMatrixIdentity());
}

void Renderer::DrawNetPanel(const Vector3& origin, const Vector3& across, const Vector3& up,
    const std::vector<float>& displacement, int columns, int rows)
{
    const float width = std::sqrt(LengthSquared(across));
    const float height = std::sqrt(LengthSquared(up));
    if (width <= 0.0f || height <= 0.0f) return;

    const Vector3 u = across / width;
    const Vector3 v = up / height;
    const Vector3 n = Cross(u, v);
    const XMMATRIX world = XMMatrixSet(
        u.x, u.y, u.z, 0, v.x, v.y, v.z, 0, n.x, n.y, n.z, 0, origin.x, origin.y, origin.z, 1);
    if (!displacement.empty())
    {
        static std::vector<Vertex3D> vertices;
        vertices.clear();
        // 網目の座標は面全体で共通。動いている範囲だけを細分し、外側は平面4枚で埋める。
        int x0=columns-1,x1=0,y0=rows-1,y1=0;
        for (int y=0;y<rows;++y) for (int x=0;x<columns;++x)
        {
            if (std::fabs(displacement[y*columns+x])<.0001f) continue;
            x0=(std::min)(x0,x); x1=(std::max)(x1,x);
            y0=(std::min)(y0,y); y1=(std::max)(y1,y);
        }
        if (x1<x0) { x0=x1=0; y0=y1=0; }
        x0=(std::max)(0,x0-2); x1=(std::min)(columns-1,x1+2);
        y0=(std::max)(0,y0-2); y1=(std::min)(rows-1,y1+2);
        const auto flat=[&](int left,int bottom,int right,int top) {
            if (left>=right || bottom>=top) return;
            const float l=width*left/(columns-1),r=width*right/(columns-1);
            const float b=height*bottom/(rows-1),t=height*top/(rows-1);
            vertices.insert(vertices.end(),{{l,b,0},{r,b,0},{r,t,0},{l,b,0},{r,t,0},{l,t,0}});
        };
        flat(0,0,columns-1,y0); flat(0,y1,columns-1,rows-1);
        flat(0,y0,x0,y1); flat(x1,y0,columns-1,y1);
        const auto vertex=[&](int x,int y) -> Vertex3D {
            const int k=y*columns+x;
            const int left=(std::max)(0,x-1), right=(std::min)(columns-1,x+1);
            const int below=(std::max)(0,y-1), above=(std::min)(rows-1,y+1);
            const float dx=(displacement[y*columns+right]-displacement[y*columns+left])*(columns-1)/(width*(right-left));
            const float dy=(displacement[above*columns+x]-displacement[below*columns+x])*(rows-1)/(height*(above-below));
            return {width*x/(columns-1),height*y/(rows-1),displacement[k],0,0,0,0,{-dx,-dy,0}};
        };
        for (int y=y0;y<y1;++y) for (int x=x0;x<x1;++x)
        {
            const auto a=vertex(x,y), b=vertex(x+1,y), c=vertex(x+1,y+1), d=vertex(x,y+1);
            vertices.insert(vertices.end(),{a,b,c,a,c,d});
        }
        constexpr size_t batch=(MAX_3D_VERTICES/3)*3;
        for (size_t i=0;i<vertices.size();i+=batch)
            DrawVertices3D(vertices.data()+i,static_cast<uint32_t>((std::min)(batch,vertices.size()-i)),
                D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST,world,true);
        return;
    }
    const Vertex3D a{0, 0, 0}, b{width, 0, 0}, c{width, height, 0}, d{0, height, 0};
    const Vertex3D panel[]{a, b, c, a, c, d};
    DrawVertices3D(panel, 6, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, world, true);
}

void Renderer::DrawTriangleMesh(const std::vector<MeshVertex>& vertices, const Vector3& position, const Vector3& rotationRadians, const Vector3& scale)
{
    DrawTriangleMesh(vertices,position,rotationRadians,scale,SIZE_MAX);
}

void Renderer::DrawTriangleMesh(const std::vector<MeshVertex>& vertices, const Vector3& position, const Vector3& rotationRadians, const Vector3& scale,
    size_t smoothNormalStart)
{
    if (vertices.empty())
    {
        return;
    }

    static std::vector<Vertex3D> drawVertices;
    drawVertices.clear();
    drawVertices.resize(vertices.size());
    for (size_t i = 0; i < vertices.size(); ++i)
    {
        const MeshVertex& vertex = vertices[i];
        drawVertices[i] = {
            vertex.position.x,
            vertex.position.y,
            vertex.position.z,
            vertex.r,
            vertex.g,
            vertex.b,
            vertex.a,
            i>=smoothNormalStart ? vertex.normal : Vector3{},
        };
    }

    const XMMATRIX scaleMatrix = XMMatrixScaling(scale.x, scale.y, scale.z);

    const XMMATRIX rotationMatrix = XMMatrixRotationRollPitchYaw(rotationRadians.x, rotationRadians.y, rotationRadians.z);

    const XMMATRIX translationMatrix = XMMatrixTranslation(position.x, position.y, position.z);

    const XMMATRIX worldMatrix = scaleMatrix * rotationMatrix * translationMatrix;

    // GPUへ送れる頂点数には上限があるため、大きいOBJは三角形単位で小分けにして描画する
    // 上限を超えたまま渡すとDrawVertices3D側でreturnされ、モデルがまったく見えなくなる
    constexpr size_t TRIANGLE_VERTEX_COUNT = 3;
    const size_t maxChunkVertices = (MAX_3D_VERTICES / TRIANGLE_VERTEX_COUNT) * TRIANGLE_VERTEX_COUNT;
    for (size_t start = 0; start < drawVertices.size(); start += maxChunkVertices)
    {
        const size_t remaining = drawVertices.size() - start;
        const size_t chunkVertices = (std::min)(remaining, maxChunkVertices);
        DrawVertices3D(drawVertices.data() + start, static_cast<uint32_t>(chunkVertices), D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, worldMatrix);
    }
}

void Renderer::DrawTriangleMeshWithWorldMatrix(const std::vector<MeshVertex>& vertices, const XMMATRIX& worldMatrix)
{
    if (vertices.empty())
    {
        return;
    }

    // FBXの材質色や頂点色をそのまま使うため、MeshVertexのr/g/b/aを必ず渡す
    static std::vector<Vertex3D> drawVertices;
    drawVertices.clear();
    drawVertices.resize(vertices.size());
    for (size_t i = 0; i < vertices.size(); ++i)
    {
        const MeshVertex& vertex = vertices[i];
        drawVertices[i] = {
            vertex.position.x,
            vertex.position.y,
            vertex.position.z,
            vertex.r,
            vertex.g,
            vertex.b,
            vertex.a,
        };
    }

    // GPUへ送れる頂点数には上限があるため、大きいモデルは三角形単位で小分けにして描画する
    constexpr size_t TRIANGLE_VERTEX_COUNT = 3;
    const size_t maxChunkVertices = (MAX_3D_VERTICES / TRIANGLE_VERTEX_COUNT) * TRIANGLE_VERTEX_COUNT;
    for (size_t start = 0; start < drawVertices.size(); start += maxChunkVertices)
    {
        const size_t remaining = drawVertices.size() - start;
        const size_t chunkVertices = (std::min)(remaining, maxChunkVertices);
        DrawVertices3D(drawVertices.data() + start, static_cast<uint32_t>(chunkVertices), D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST, worldMatrix);
    }
}

void Renderer::DrawTexturedTriangleMesh(const std::vector<MeshVertex>& vertices, const Vector3& position, const Vector3& rotationRadians, const Vector3& scale,
    const Texture* baseColorTexture, const Texture* normalTexture, const Texture* specularTexture, const Texture* ambientOcclusionTexture)
{
    if (vertices.empty())
    {
        return;
    }

    // Renderer内部のテクスチャ付き頂点形式へ変換した頂点配列
    static std::vector<TexturedVertex3D> drawVertices;
    drawVertices.clear();
    drawVertices.resize(vertices.size());
    for (size_t i = 0; i < vertices.size(); ++i)
    {
        const MeshVertex& vertex = vertices[i];
        drawVertices[i] = {
            vertex.position.x,
            vertex.position.y,
            vertex.position.z,
            vertex.normal.x,
            vertex.normal.y,
            vertex.normal.z,
            vertex.tangent.x,
            vertex.tangent.y,
            vertex.tangent.z,
            vertex.u,
            vertex.v,
        };
    }

    const XMMATRIX scaleMatrix = XMMatrixScaling(scale.x, scale.y, scale.z);

    const XMMATRIX rotationMatrix = XMMatrixRotationRollPitchYaw(rotationRadians.x, rotationRadians.y, rotationRadians.z);

    const XMMATRIX translationMatrix = XMMatrixTranslation(position.x, position.y, position.z);

    const XMMATRIX worldMatrix = scaleMatrix * rotationMatrix * translationMatrix;

    // GPUへ送れる頂点数には上限があるため、大きいモデルは三角形単位で小分けにして描画する
    constexpr size_t TRIANGLE_VERTEX_COUNT = 3;
    const size_t maxChunkVertices = (MAX_TEXTURED_3D_VERTICES / TRIANGLE_VERTEX_COUNT) * TRIANGLE_VERTEX_COUNT;
    for (size_t start = 0; start < drawVertices.size(); start += maxChunkVertices)
    {
        const size_t remaining = drawVertices.size() - start;
        const size_t chunkVertices = (std::min)(remaining, maxChunkVertices);
        DrawTexturedVertices3D(drawVertices.data() + start, static_cast<uint32_t>(chunkVertices), worldMatrix,
            baseColorTexture, normalTexture, specularTexture, ambientOcclusionTexture);
    }
}

void Renderer::DrawTexturedTriangleMeshWithWorldMatrix(const std::vector<MeshVertex>& vertices, const XMMATRIX& worldMatrix,
    const Texture* baseColorTexture, const Texture* normalTexture, const Texture* specularTexture, const Texture* ambientOcclusionTexture)
{
    if (vertices.empty())
    {
        return;
    }

    // Renderer内部のテクスチャ付き頂点形式へ変換した頂点配列
    static std::vector<TexturedVertex3D> drawVertices;
    drawVertices.clear();
    drawVertices.resize(vertices.size());
    for (size_t i = 0; i < vertices.size(); ++i)
    {
        const MeshVertex& vertex = vertices[i];
        drawVertices[i] = {
            vertex.position.x,
            vertex.position.y,
            vertex.position.z,
            vertex.normal.x,
            vertex.normal.y,
            vertex.normal.z,
            vertex.tangent.x,
            vertex.tangent.y,
            vertex.tangent.z,
            vertex.u,
            vertex.v,
        };
    }

    // GPUへ送れる頂点数には上限があるため、大きいモデルは三角形単位で小分けにして描画する
    constexpr size_t TRIANGLE_VERTEX_COUNT = 3;
    const size_t maxChunkVertices = (MAX_TEXTURED_3D_VERTICES / TRIANGLE_VERTEX_COUNT) * TRIANGLE_VERTEX_COUNT;
    for (size_t start = 0; start < drawVertices.size(); start += maxChunkVertices)
    {
        const size_t remaining = drawVertices.size() - start;
        const size_t chunkVertices = (std::min)(remaining, maxChunkVertices);
        DrawTexturedVertices3D(drawVertices.data() + start, static_cast<uint32_t>(chunkVertices), worldMatrix,
            baseColorTexture, normalTexture, specularTexture, ambientOcclusionTexture);
    }
}

void Renderer::DrawDebugLine3D(const Vector3& from, const Vector3& to, float r, float g, float b, float a)
{
    const Vertex3D vertices[] = {
        { from.x, from.y, from.z, r, g, b, a },
        { to.x, to.y, to.z, r, g, b, a },
    };

    DrawVertices3D(vertices, static_cast<uint32_t>(std::size(vertices)), D3D11_PRIMITIVE_TOPOLOGY_LINELIST, XMMatrixIdentity());
}

void Renderer::DrawDebugGrid3D(float halfSize, float step, float y, float r, float g, float b, float a)
{
    if (halfSize <= 0.0f || step <= 0.0f)
    {
        return;
    }

    for (float p = -halfSize; p <= halfSize + 0.001f; p += step)
    {
        DrawDebugLine3D({ -halfSize, y, p }, { halfSize, y, p }, r, g, b, a);
        DrawDebugLine3D({ p, y, -halfSize }, { p, y, halfSize }, r, g, b, a);
    }

    DrawDebugLine3D({ -halfSize, y + 0.01f, 0.0f }, { halfSize, y + 0.01f, 0.0f }, 0.9f, 0.25f, 0.25f, a);
    DrawDebugLine3D({ 0.0f, y + 0.01f, -halfSize }, { 0.0f, y + 0.01f, halfSize }, 0.25f, 0.45f, 1.0f, a);
}

bool Renderer::CreateBackBuffer(uint32_t width, uint32_t height)
{
    // SwapChainが持つ表示用バックバッファ本体
    ComPtr<ID3D11Texture2D> backBuffer;

    // DirectX関数の成功/失敗を受け取る結果コード
    HRESULT hr = m_swapChain->GetBuffer(0, IID_PPV_ARGS(backBuffer.GetAddressOf()));
    if (FAILED(hr))
    {
        return false;
    }

    hr = m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, m_renderTargetView.GetAddressOf());
    if (FAILED(hr))
    {
        return false;
    }

    m_screenWidth = width;
    m_screenHeight = height;
    ResetViewport();
    return true;
}

bool Renderer::CreateDepthBuffer(uint32_t width, uint32_t height)
{
    D3D11_TEXTURE2D_DESC depthDesc = {};
    depthDesc.Width = width;
    depthDesc.Height = height;
    depthDesc.MipLevels = 1;
    depthDesc.ArraySize = 1;
    depthDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
    depthDesc.SampleDesc.Count = 1;
    depthDesc.BindFlags = D3D11_BIND_DEPTH_STENCIL;

    // DirectX関数の成功/失敗を受け取る結果コード
    HRESULT hr = m_device->CreateTexture2D(&depthDesc, nullptr, m_depthStencilBuffer.GetAddressOf());
    if (FAILED(hr))
    {
        return false;
    }

    hr = m_device->CreateDepthStencilView(m_depthStencilBuffer.Get(), nullptr, m_depthStencilView.GetAddressOf());
    return SUCCEEDED(hr);
}

bool Renderer::CreateRenderStates()
{
    // 半透明合成を有効にするためのBlendState設定
    D3D11_BLEND_DESC blendDesc = {};
    blendDesc.RenderTarget[0].BlendEnable = TRUE;
    blendDesc.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
    blendDesc.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
    blendDesc.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
    blendDesc.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(m_device->CreateBlendState(&blendDesc, m_alphaBlendState.GetAddressOf())))
    {
        return false;
    }

    // 深度判定を有効/無効にするためのDepthStencilState設定
    D3D11_DEPTH_STENCIL_DESC depthDesc = {};
    depthDesc.DepthEnable = TRUE;
    depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    depthDesc.DepthFunc = D3D11_COMPARISON_LESS_EQUAL;
    if (FAILED(m_device->CreateDepthStencilState(&depthDesc, m_depthEnableState.GetAddressOf())))
    {
        return false;
    }

    depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    if (FAILED(m_device->CreateDepthStencilState(&depthDesc, m_depthReadOnlyState.GetAddressOf())))
    {
        return false;
    }

    depthDesc.DepthEnable = FALSE;
    if (FAILED(m_device->CreateDepthStencilState(&depthDesc, m_depthDisableState.GetAddressOf())))
    {
        return false;
    }

    // テクスチャを読む時のフィルタやアドレスモードを決める設定
    D3D11_SAMPLER_DESC samplerDesc = {};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    samplerDesc.MinLOD = 0.0f;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(m_device->CreateSamplerState(&samplerDesc, m_samplerState.GetAddressOf())))
    {
        return false;
    }

    D3D11_RASTERIZER_DESC rasterizerDesc = {};
    rasterizerDesc.FillMode = D3D11_FILL_SOLID;
    rasterizerDesc.CullMode = D3D11_CULL_NONE;
    rasterizerDesc.DepthClipEnable = TRUE;
    return SUCCEEDED(m_device->CreateRasterizerState(&rasterizerDesc, m_cullNoneRasterizerState.GetAddressOf()));
}

bool Renderer::CreateSunShadowResources()
{
    for (int i = 0; i < 2; ++i)
    {
        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = desc.Height = SUN_SHADOW_SIZES[i];
        desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R32_TYPELESS;
        desc.SampleDesc.Count = 1;
        desc.BindFlags = D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> texture;
        if (FAILED(m_device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf()))) return false;
        D3D11_DEPTH_STENCIL_VIEW_DESC depth = {};
        depth.Format = DXGI_FORMAT_D32_FLOAT;
        depth.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        if (FAILED(m_device->CreateDepthStencilView(texture.Get(), &depth, g_sunDepth[i].GetAddressOf()))) return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC resource = {};
        resource.Format = DXGI_FORMAT_R32_FLOAT;
        resource.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        resource.Texture2D.MipLevels = 1;
        if (FAILED(m_device->CreateShaderResourceView(texture.Get(), &resource, g_sunTexture[i].GetAddressOf()))) return false;
    }
    D3D11_SAMPLER_DESC sampler = {};
    sampler.Filter = D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
    sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_BORDER;
    for (float& c : sampler.BorderColor) c = 1.0f;
    sampler.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
    sampler.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(m_device->CreateSamplerState(&sampler, g_sunSampler.GetAddressOf()))) return false;
    D3D11_BUFFER_DESC buffer = {};
    buffer.ByteWidth = sizeof(SunBuffer);
    buffer.Usage = D3D11_USAGE_DEFAULT;
    buffer.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    return SUCCEEDED(m_device->CreateBuffer(&buffer, nullptr, g_sunBuffer.GetAddressOf()));
}

Vector3 Renderer::GetSunGroundProjection(const Vector3& position)
{
    const float height = (std::max)(position.y, 0.0f);
    return { position.x - NOON_SUN.x / NOON_SUN.y * height, 0.0f,
        position.z - NOON_SUN.z / NOON_SUN.y * height };
}

void Renderer::PrepareSunShadows(float homePlateZ)
{
    const XMVECTOR sun = XMVector3Normalize(XMLoadFloat4(&NOON_SUN));
    // 本塁と投手板の中間を固定中心とし、投球前・飛行中・リプレイで影の精度を変えない。
    const Vector3 centers[2] = {
        { 0.0f, 0.0f, homePlateZ - 18.44f * 0.5f },
        { 0.0f, 0.0f, homePlateZ - SUN_FIELD_CENTER_FORWARD }
    };
    for (int i = 0; i < 2; ++i)
    {
        const XMVECTOR center = XMVectorSet(centers[i].x, centers[i].y, centers[i].z, 1.0f);
        const XMMATRIX view = XMMatrixLookAtLH(center + sun * 250.0f, center, XMVectorSet(0, 0, 1, 0));
        const float span = i == 0 ? SUN_NEAR_SPAN : SUN_FIELD_SPAN;
        g_sunViewProjection[i] = view * XMMatrixOrthographicLH(span, span, 0.1f, 600.0f);
    }
    g_sunReady = true;
}

void Renderer::BeginSunShadowPass(int cascade)
{
    if (cascade < 0 || cascade >= 2 || !g_sunReady) return;
    ID3D11ShaderResourceView* empty[2] = {};
    m_context->PSSetShaderResources(4, 2, empty);
    g_sunPass = cascade;
    m_context->OMSetRenderTargets(0, nullptr, g_sunDepth[cascade].Get());
    m_context->ClearDepthStencilView(g_sunDepth[cascade].Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    SetViewport(0, 0, static_cast<float>(SUN_SHADOW_SIZES[cascade]), static_cast<float>(SUN_SHADOW_SIZES[cascade]));
}

void Renderer::EndSunShadowPass()
{
    g_sunPass = -1;
    m_context->OMSetRenderTargets(1, m_renderTargetView.GetAddressOf(), m_depthStencilView.Get());
    ResetViewport();
}

void Renderer::BindSunLighting(bool triangles)
{
    SunBuffer data = {};
    for (int i = 0; i < 2; ++i) data.lightViewProjection[i] = XMMatrixTranspose(g_sunViewProjection[i]);
    data.direction = NOON_SUN;
    // 分析用ワイプは別座標の展示モデルなので、球場の影を適用しない。
    const bool mainView = m_activeViewportWidth == static_cast<float>(m_screenWidth) &&
        m_activeViewportHeight == static_cast<float>(m_screenHeight);
    data.options = { g_sunReady && mainView && g_sunPass < 0 ? 1.0f : 0.0f,
        1.0f / SUN_SHADOW_SIZES[0], triangles ? 1.0f : 0.0f, SUN_FIELD_SPAN / SUN_SHADOW_SIZES[1] };
    m_context->UpdateSubresource(g_sunBuffer.Get(), 0, nullptr, &data, 0, 0);
    m_context->PSSetConstantBuffers(1, 1, g_sunBuffer.GetAddressOf());
    if (g_sunPass < 0)
    {
        ID3D11ShaderResourceView* maps[] = { g_sunTexture[0].Get(), g_sunTexture[1].Get() };
        m_context->PSSetShaderResources(4, 2, maps);
        m_context->PSSetSamplers(1, 1, g_sunSampler.GetAddressOf());
    }
}

bool Renderer::Create2DResources()
{
    // 2D用頂点Shaderのコンパイル結果
    ComPtr<ID3DBlob> vertexShaderBlob;

    // 2D用ピクセルShaderのコンパイル結果
    ComPtr<ID3DBlob> pixelShaderBlob;
    if (!CompileShaderFile(L"Sprite.hlsl", "VSMain", "vs_4_0", vertexShaderBlob) ||
        !CompileShaderFile(L"Sprite.hlsl", "PSMain", "ps_4_0", pixelShaderBlob))
    {
        return false;
    }

    if (FAILED(m_device->CreateVertexShader(vertexShaderBlob->GetBufferPointer(), vertexShaderBlob->GetBufferSize(), nullptr, m_vertexShader2D.GetAddressOf())) ||
        FAILED(m_device->CreatePixelShader(pixelShaderBlob->GetBufferPointer(), pixelShaderBlob->GetBufferSize(), nullptr, m_pixelShader2D.GetAddressOf())))
    {
        return false;
    }

    // 2D頂点(Vertex2D)の各要素がShaderのどの入力に対応するかを表す設定
    const D3D11_INPUT_ELEMENT_DESC inputElements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, sizeof(float) * 2, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, sizeof(float) * 4, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };

    if (FAILED(m_device->CreateInputLayout(inputElements, static_cast<UINT>(std::size(inputElements)),
        vertexShaderBlob->GetBufferPointer(), vertexShaderBlob->GetBufferSize(), m_inputLayout2D.GetAddressOf())))
    {
        return false;
    }

    // 2D頂点をGPUへ送るためのVertexBuffer作成設定
    D3D11_BUFFER_DESC vertexBufferDesc = {};
    vertexBufferDesc.ByteWidth = sizeof(Vertex2D) * MAX_2D_VERTICES;
    vertexBufferDesc.Usage = D3D11_USAGE_DYNAMIC;
    vertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vertexBufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(m_device->CreateBuffer(&vertexBufferDesc, nullptr, m_vertexBuffer2D.GetAddressOf())))
    {
        return false;
    }

    // 2D Shaderへ画面サイズを渡すConstantBuffer作成設定
    D3D11_BUFFER_DESC constantBufferDesc = {};
    constantBufferDesc.ByteWidth = sizeof(SpriteConstantBuffer);
    constantBufferDesc.Usage = D3D11_USAGE_DYNAMIC;
    constantBufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    constantBufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    return SUCCEEDED(m_device->CreateBuffer(&constantBufferDesc, nullptr, m_constantBuffer2D.GetAddressOf()));
}

bool Renderer::Create3DResources()
{
    // 3D用頂点Shaderのコンパイル結果
    ComPtr<ID3DBlob> vertexShaderBlob;

    // 3D用ピクセルShaderのコンパイル結果
    ComPtr<ID3DBlob> pixelShaderBlob;
    ComPtr<ID3DBlob> netShaderBlob;
    ComPtr<ID3DBlob> clothShaderBlob;
    if (!CompileShaderFile(L"Simple3D.hlsl","VSCloth","vs_4_0",clothShaderBlob) ||
        FAILED(m_device->CreateVertexShader(clothShaderBlob->GetBufferPointer(),clothShaderBlob->GetBufferSize(),
            nullptr,g_clothShader.GetAddressOf()))) return false;
    if (!CompileShaderFile(L"Simple3D.hlsl", "VSMain", "vs_4_0", vertexShaderBlob) ||
        !CompileShaderFile(L"Simple3D.hlsl", "PSMain", "ps_4_0", pixelShaderBlob) ||
        !CompileShaderFile(L"Simple3D.hlsl", "PSNet", "ps_4_0", netShaderBlob))
    {
        return false;
    }

    if (FAILED(m_device->CreateVertexShader(vertexShaderBlob->GetBufferPointer(), vertexShaderBlob->GetBufferSize(), nullptr, m_vertexShader3D.GetAddressOf())) ||
        FAILED(m_device->CreatePixelShader(pixelShaderBlob->GetBufferPointer(), pixelShaderBlob->GetBufferSize(), nullptr, m_pixelShader3D.GetAddressOf())) ||
        FAILED(m_device->CreatePixelShader(netShaderBlob->GetBufferPointer(), netShaderBlob->GetBufferSize(), nullptr, m_netPixelShader.GetAddressOf())))
    {
        return false;
    }

    // 3D頂点(Vertex3D)の各要素がShaderのどの入力に対応するかを表す設定
    const D3D11_INPUT_ELEMENT_DESC inputElements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, sizeof(float) * 3, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, offsetof(Vertex3D,normal), D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };

    if (FAILED(m_device->CreateInputLayout(inputElements, static_cast<UINT>(std::size(inputElements)),
        vertexShaderBlob->GetBufferPointer(), vertexShaderBlob->GetBufferSize(), m_inputLayout3D.GetAddressOf())))
    {
        return false;
    }

    // 3D頂点をGPUへ送るためのVertexBuffer作成設定
    D3D11_BUFFER_DESC vertexBufferDesc = {};
    vertexBufferDesc.ByteWidth = sizeof(Vertex3D) * MAX_3D_VERTICES;
    vertexBufferDesc.Usage = D3D11_USAGE_DYNAMIC;
    vertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vertexBufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(m_device->CreateBuffer(&vertexBufferDesc, nullptr, m_vertexBuffer3D.GetAddressOf())))
    {
        return false;
    }

    // 3D Shaderへ行列を渡すConstantBuffer作成設定
    D3D11_BUFFER_DESC constantBufferDesc = {};
    constantBufferDesc.ByteWidth = sizeof(ModelConstantBuffer);
    constantBufferDesc.Usage = D3D11_USAGE_DYNAMIC;
    constantBufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    constantBufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    return SUCCEEDED(m_device->CreateBuffer(&constantBufferDesc, nullptr, m_constantBuffer3D.GetAddressOf()));
}

bool Renderer::CreateTextured3DResources()
{
    // テクスチャ付き3Dモデル用の頂点ShaderとPixelShaderをHLSLからコンパイルする
    ComPtr<ID3DBlob> vertexShaderBlob;
    ComPtr<ID3DBlob> pixelShaderBlob;
    if (!CompileShaderFile(L"RockTextured3D.hlsl", "VSMain", "vs_4_0", vertexShaderBlob) ||
        !CompileShaderFile(L"RockTextured3D.hlsl", "PSMain", "ps_4_0", pixelShaderBlob))
    {
        return false;
    }

    if (FAILED(m_device->CreateVertexShader(vertexShaderBlob->GetBufferPointer(), vertexShaderBlob->GetBufferSize(), nullptr, m_texturedVertexShader3D.GetAddressOf())) ||
        FAILED(m_device->CreatePixelShader(pixelShaderBlob->GetBufferPointer(), pixelShaderBlob->GetBufferSize(), nullptr, m_texturedPixelShader3D.GetAddressOf())))
    {
        return false;
    }

    // TexturedVertex3Dの各要素がHLSLのどの入力に入るかを指定する
    const D3D11_INPUT_ELEMENT_DESC inputElements[] = {
        { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, sizeof(float) * 3, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TANGENT", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, sizeof(float) * 6, D3D11_INPUT_PER_VERTEX_DATA, 0 },
        { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, sizeof(float) * 9, D3D11_INPUT_PER_VERTEX_DATA, 0 },
    };

    if (FAILED(m_device->CreateInputLayout(inputElements, static_cast<UINT>(std::size(inputElements)),
        vertexShaderBlob->GetBufferPointer(), vertexShaderBlob->GetBufferSize(), m_texturedInputLayout3D.GetAddressOf())))
    {
        return false;
    }

    // テクスチャ付き3D頂点をGPUへ送るための動的VertexBuffer
    D3D11_BUFFER_DESC vertexBufferDesc = {};
    vertexBufferDesc.ByteWidth = sizeof(TexturedVertex3D) * MAX_TEXTURED_3D_VERTICES;
    vertexBufferDesc.Usage = D3D11_USAGE_DYNAMIC;
    vertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    vertexBufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(m_device->CreateBuffer(&vertexBufferDesc, nullptr, m_texturedVertexBuffer3D.GetAddressOf())))
    {
        return false;
    }

    // ワールド行列、ライト方向、カメラ位置をShaderへ送るためのConstantBuffer
    D3D11_BUFFER_DESC constantBufferDesc = {};
    constantBufferDesc.ByteWidth = sizeof(TexturedModelConstantBuffer);
    constantBufferDesc.Usage = D3D11_USAGE_DYNAMIC;
    constantBufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    constantBufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    return SUCCEEDED(m_device->CreateBuffer(&constantBufferDesc, nullptr, m_texturedConstantBuffer3D.GetAddressOf()));
}

bool Renderer::CreateDefaultTextures()
{
    m_whiteTexture = CreateSolidTexture(PackColor(1.0f, 1.0f, 1.0f, 1.0f));
    return m_whiteTexture.shaderResourceView != nullptr;
}

void Renderer::DrawTriangles2D(const Vertex2D* vertices, uint32_t vertexCount, const Texture* texture)
{
    if (vertices == nullptr || vertexCount == 0 || vertexCount > MAX_2D_VERTICES || m_vertexBuffer2D == nullptr)
    {
        return;
    }

    if (texture == nullptr || texture->shaderResourceView == nullptr)
    {
        texture = &m_whiteTexture;
    }

    // これにより、5x7文字の各ドットを描くたびに約2MBのバッファが複製される問題を防ぐ
    uint32_t startVertex = m_vertexBuffer2DWriteOffset;
    if (startVertex + vertexCount > MAX_2D_VERTICES)
    {
        startVertex = 0;
    }
    const D3D11_MAP mapType = (startVertex == 0)
        ? D3D11_MAP_WRITE_DISCARD
        : D3D11_MAP_WRITE_NO_OVERWRITE;

    D3D11_MAPPED_SUBRESOURCE mappedVertexBuffer = {};
    if (FAILED(m_context->Map(m_vertexBuffer2D.Get(), 0, mapType, 0, &mappedVertexBuffer)))
    {
        return;
    }
    Vertex2D* destination = static_cast<Vertex2D*>(mappedVertexBuffer.pData) + startVertex;
    std::memcpy(destination, vertices, sizeof(Vertex2D) * vertexCount);
    m_context->Unmap(m_vertexBuffer2D.Get(), 0);
    m_vertexBuffer2DWriteOffset = startVertex + vertexCount;

    // VertexBuffer内の1頂点ぶんのサイズ
    const UINT stride = sizeof(Vertex2D);

    // VertexBufferの読み始め位置。先頭から読むので0
    const UINT offset = 0;

    // BlendState用の定数色。今回は使わないため全部0
    const float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

    m_context->OMSetDepthStencilState(m_depthDisableState.Get(), 0);
    m_context->OMSetBlendState(m_alphaBlendState.Get(), blendFactor, 0xffffffff);
    m_context->RSSetState(m_cullNoneRasterizerState.Get());
    m_context->IASetInputLayout(m_inputLayout2D.Get());
    m_context->IASetVertexBuffers(0, 1, m_vertexBuffer2D.GetAddressOf(), &stride, &offset);
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->VSSetShader(m_vertexShader2D.Get(), nullptr, 0);
    m_context->VSSetConstantBuffers(0, 1, m_constantBuffer2D.GetAddressOf());
    m_context->PSSetShader(m_pixelShader2D.Get(), nullptr, 0);
    m_context->PSSetShaderResources(0, 1, texture->shaderResourceView.GetAddressOf());
    m_context->PSSetSamplers(0, 1, m_samplerState.GetAddressOf());
    m_context->Draw(vertexCount, startVertex);
}

void Renderer::DrawVertices3D(const Vertex3D* vertices, uint32_t vertexCount, D3D11_PRIMITIVE_TOPOLOGY topology, const XMMATRIX& worldMatrix, bool netPanel)
{
    if (vertices == nullptr || vertexCount == 0 || vertexCount > MAX_3D_VERTICES || m_vertexBuffer3D == nullptr)
    {
        return;
    }

    uint32_t startVertex = m_vertexBuffer3DWriteOffset;
    if (startVertex + vertexCount > MAX_3D_VERTICES)
    {
        startVertex = 0;
    }
    const D3D11_MAP mapType = (startVertex == 0)
        ? D3D11_MAP_WRITE_DISCARD
        : D3D11_MAP_WRITE_NO_OVERWRITE;

    D3D11_MAPPED_SUBRESOURCE mappedVertexBuffer = {};
    if (FAILED(m_context->Map(m_vertexBuffer3D.Get(), 0, mapType, 0, &mappedVertexBuffer)))
    {
        return;
    }
    Vertex3D* destination = static_cast<Vertex3D*>(mappedVertexBuffer.pData) + startVertex;
    std::memcpy(destination, vertices, sizeof(Vertex3D) * vertexCount);
    m_context->Unmap(m_vertexBuffer3D.Get(), 0);
    m_vertexBuffer3DWriteOffset = startVertex + vertexCount;

    DrawBuffer3D(m_vertexBuffer3D.Get(),startVertex,vertexCount,topology,worldMatrix,netPanel);
}

bool Renderer::UploadClothGrid(const std::vector<float>& depth,int columns,int rows,float width,float height)
{
    if (g_uploadedCloth==depth.data()) return true;
    if (!g_clothView)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width=columns; desc.Height=rows; desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_R32G32B32A32_FLOAT; desc.Usage=D3D11_USAGE_DYNAMIC;
        desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE; desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(m_device->CreateTexture2D(&desc,nullptr,g_clothGrid.ReleaseAndGetAddressOf())) ||
            FAILED(m_device->CreateShaderResourceView(g_clothGrid.Get(),nullptr,g_clothView.GetAddressOf()))) return false;
    }
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(m_context->Map(g_clothGrid.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped))) return false;
    const float* values=depth.data();
    for (int y=0;y<rows;++y)
    {
        auto* row=reinterpret_cast<XMFLOAT4*>(static_cast<BYTE*>(mapped.pData)+y*mapped.RowPitch);
        for (int x=0;x<columns;++x)
        {
            const int k=y*columns+x;
            const float dx=values[k+(x+1<columns)]-values[k-(x>0)];
            const float dy=values[k+columns*(y+1<rows)]-values[k-columns*(y>0)];
            row[x]={-dx*(columns-1)/width*.5f,-dy*(rows-1)/height*.5f,values[k],0};
        }
    }
    m_context->Unmap(g_clothGrid.Get(),0);
    g_uploadedCloth=depth.data();
    return true;
}

void Renderer::DrawFieldMesh(ComPtr<ID3D11Buffer>& cache, const std::vector<MeshVertex>& mesh,
    size_t dirtyBegin, size_t smoothNormalStart, float homeZ, bool bent)
{
    if (mesh.empty()) return;
    if (cache)
    {
        ComPtr<ID3D11Device> owner;
        cache->GetDevice(owner.GetAddressOf());
        if (owner.Get()!=m_device.Get()) cache.Reset();
    }
    if (!cache) dirtyBegin=0;
    if (dirtyBegin<mesh.size())
    {
        static std::vector<Vertex3D> upload;
        upload.resize(mesh.size()-dirtyBegin);
        for (size_t i=dirtyBegin;i<mesh.size();++i)
        {
            const auto& v=mesh[i];
            upload[i-dirtyBegin]={v.position.x,v.position.y,v.position.z,v.r,v.g,v.b,v.a,
                i>=smoothNormalStart ? v.normal : Vector3{}};
        }
        const UINT bytes=static_cast<UINT>(mesh.size()*sizeof(Vertex3D));
        if (!cache)
        {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth=bytes; desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA initial{}; initial.pSysMem=upload.data();
            if (FAILED(m_device->CreateBuffer(&desc,&initial,cache.GetAddressOf())))
            {
                DrawTriangleMesh(mesh,{0,0,homeZ},{},{1,1,1},smoothNormalStart);
                return;
            }
        }
        else
        {
            D3D11_BOX region{static_cast<UINT>(dirtyBegin*sizeof(Vertex3D)),0,0,bytes,1,1};
            m_context->UpdateSubresource(cache.Get(),0,&region,upload.data(),0,0);
        }
    }
    DrawBuffer3D(cache.Get(),0,static_cast<UINT>(mesh.size()),D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST,
        XMMatrixTranslation(0,0,homeZ),false,bent);
}

void Renderer::DrawBuffer3D(ID3D11Buffer* buffer, UINT startVertex, UINT vertexCount,
    D3D11_PRIMITIVE_TOPOLOGY topology, const XMMATRIX& worldMatrix, bool netPanel, bool bent)
{

    // 現在の3Dビューポートの縦横比
    const float aspectRatio = (m_activeViewportHeight <= 0.0f) ? 1.0f : m_activeViewportWidth / m_activeViewportHeight;

    // 3D Shaderへ渡す行列情報
    ModelConstantBuffer constantData = {};
    constantData.world = XMMatrixTranspose(worldMatrix);
    constantData.worldViewProjection = XMMatrixTranspose(worldMatrix *
        (g_sunPass >= 0 ? g_sunViewProjection[g_sunPass] : m_camera.GetViewMatrix() * m_camera.GetProjectionMatrix(aspectRatio)));

    // CPUからGPUのConstantBufferへ書き込むための一時アクセス情報
    D3D11_MAPPED_SUBRESOURCE mappedConstantBuffer = {};
    if (SUCCEEDED(m_context->Map(m_constantBuffer3D.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedConstantBuffer)))
    {
        std::memcpy(mappedConstantBuffer.pData, &constantData, sizeof(constantData));
        m_context->Unmap(m_constantBuffer3D.Get(), 0);
    }

    // VertexBuffer内の1頂点ぶんのサイズ
    const UINT stride = sizeof(Vertex3D);

    // VertexBufferの読み始め位置。先頭から読むので0
    const UINT offset = 0;

    // BlendState用の定数色。今回は使わないため全部0
    const float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

    m_context->OMSetDepthStencilState(netPanel ? m_depthReadOnlyState.Get() : m_depthEnableState.Get(), 0);
    m_context->OMSetBlendState(m_alphaBlendState.Get(), blendFactor, 0xffffffff);
    m_context->RSSetState(m_cullNoneRasterizerState.Get());
    m_context->IASetInputLayout(m_inputLayout3D.Get());
    m_context->IASetVertexBuffers(0, 1, &buffer, &stride, &offset);
    m_context->IASetPrimitiveTopology(topology);
    if (bent) m_context->VSSetShaderResources(0,1,g_clothView.GetAddressOf());
    m_context->VSSetShader(bent ? g_clothShader.Get() : m_vertexShader3D.Get(), nullptr, 0);
    m_context->VSSetConstantBuffers(0, 1, m_constantBuffer3D.GetAddressOf());
    BindSunLighting(topology == D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->PSSetConstantBuffers(0, 1, m_constantBuffer3D.GetAddressOf());
    ID3D11PixelShader* pixelShader = netPanel ? m_netPixelShader.Get() : m_pixelShader3D.Get();
    m_context->PSSetShader(g_sunPass >= 0 ? nullptr : pixelShader, nullptr, 0);
    m_context->Draw(vertexCount, startVertex);
}

void Renderer::DrawTexturedVertices3D(const TexturedVertex3D* vertices, uint32_t vertexCount, const XMMATRIX& worldMatrix,
    const Texture* baseColorTexture, const Texture* normalTexture, const Texture* specularTexture, const Texture* ambientOcclusionTexture)
{
    if (vertices == nullptr || vertexCount == 0 || vertexCount > MAX_TEXTURED_3D_VERTICES || m_texturedVertexBuffer3D == nullptr)
    {
        return;
    }

    // テクスチャが未読み込みの場合でも落ちないよう、BaseColor/AO/Specularは白テクスチャで代用する
    if (baseColorTexture == nullptr || baseColorTexture->shaderResourceView == nullptr)
    {
        baseColorTexture = &m_whiteTexture;
    }
    if (normalTexture == nullptr || normalTexture->shaderResourceView == nullptr)
    {
        normalTexture = &m_whiteTexture;
    }
    if (specularTexture == nullptr || specularTexture->shaderResourceView == nullptr)
    {
        specularTexture = &m_whiteTexture;
    }
    if (ambientOcclusionTexture == nullptr || ambientOcclusionTexture->shaderResourceView == nullptr)
    {
        ambientOcclusionTexture = &m_whiteTexture;
    }

    uint32_t startVertex = m_texturedVertexBuffer3DWriteOffset;
    if (startVertex + vertexCount > MAX_TEXTURED_3D_VERTICES)
    {
        startVertex = 0;
    }
    const D3D11_MAP mapType = (startVertex == 0)
        ? D3D11_MAP_WRITE_DISCARD
        : D3D11_MAP_WRITE_NO_OVERWRITE;

    D3D11_MAPPED_SUBRESOURCE mappedVertexBuffer = {};
    if (FAILED(m_context->Map(m_texturedVertexBuffer3D.Get(), 0, mapType, 0, &mappedVertexBuffer)))
    {
        return;
    }
    TexturedVertex3D* destination = static_cast<TexturedVertex3D*>(mappedVertexBuffer.pData) + startVertex;
    std::memcpy(destination, vertices, sizeof(TexturedVertex3D) * vertexCount);
    m_context->Unmap(m_texturedVertexBuffer3D.Get(), 0);
    m_texturedVertexBuffer3DWriteOffset = startVertex + vertexCount;

    // 現在の3Dビューポートの縦横比
    const float aspectRatio = (m_activeViewportHeight <= 0.0f) ? 1.0f : m_activeViewportWidth / m_activeViewportHeight;

    const XMVECTOR lightVector = XMVector3Normalize(XMVectorSet(-NOON_SUN.x, -NOON_SUN.y, -NOON_SUN.z, 0.0f));
    XMFLOAT3 lightDirection = {};
    XMStoreFloat3(&lightDirection, lightVector);

    // テクスチャ付きShaderへ渡す行列とライト/カメラ情報
    TexturedModelConstantBuffer constantData = {};
    constantData.world = XMMatrixTranspose(worldMatrix);
    constantData.worldViewProjection = XMMatrixTranspose(worldMatrix *
        (g_sunPass >= 0 ? g_sunViewProjection[g_sunPass] : m_camera.GetViewMatrix() * m_camera.GetProjectionMatrix(aspectRatio)));
    constantData.lightDirection = { lightDirection.x, lightDirection.y, lightDirection.z, texturedScreenBrightness };
    constantData.cameraPosition = { m_camera.GetPosition().x, m_camera.GetPosition().y, m_camera.GetPosition().z, 1.0f };

    // ConstantBufferも毎フレーム書き換え、現在のモデル位置やカメラ位置を反映する
    D3D11_MAPPED_SUBRESOURCE mappedConstantBuffer = {};
    if (SUCCEEDED(m_context->Map(m_texturedConstantBuffer3D.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedConstantBuffer)))
    {
        std::memcpy(mappedConstantBuffer.pData, &constantData, sizeof(constantData));
        m_context->Unmap(m_texturedConstantBuffer3D.Get(), 0);
    }

    const UINT stride = sizeof(TexturedVertex3D);
    const UINT offset = 0;
    const float blendFactor[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

    ID3D11ShaderResourceView* shaderResources[] = {
        baseColorTexture->shaderResourceView.Get(),
        normalTexture->shaderResourceView.Get(),
        specularTexture->shaderResourceView.Get(),
        ambientOcclusionTexture->shaderResourceView.Get(),
    };

    m_context->OMSetDepthStencilState(m_depthEnableState.Get(), 0);
    m_context->OMSetBlendState(m_alphaBlendState.Get(), blendFactor, 0xffffffff);
    m_context->RSSetState(m_cullNoneRasterizerState.Get());
    m_context->IASetInputLayout(m_texturedInputLayout3D.Get());
    m_context->IASetVertexBuffers(0, 1, m_texturedVertexBuffer3D.GetAddressOf(), &stride, &offset);
    m_context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    m_context->VSSetShader(m_texturedVertexShader3D.Get(), nullptr, 0);
    m_context->VSSetConstantBuffers(0, 1, m_texturedConstantBuffer3D.GetAddressOf());
    BindSunLighting(true);
    m_context->PSSetShader(g_sunPass >= 0 ? nullptr : m_texturedPixelShader3D.Get(), nullptr, 0);
    m_context->PSSetConstantBuffers(0, 1, m_texturedConstantBuffer3D.GetAddressOf());
    m_context->PSSetShaderResources(0, static_cast<UINT>(std::size(shaderResources)), shaderResources);
    m_context->PSSetSamplers(0, 1, m_samplerState.GetAddressOf());
    m_context->Draw(vertexCount, startVertex);
}

bool Renderer::CompileShaderFile(const wchar_t* fileName, const char* entryPoint, const char* target, ComPtr<ID3DBlob>& shaderBlob)
{
    // Shaderコンパイル時のオプション。Debugビルドではデバッグしやすい設定を追加する
    UINT compileFlags = 0;
#if defined(DEBUG) || defined(_DEBUG)
    compileFlags = D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

    const std::array<std::wstring, 3> paths = {
        std::wstring(fileName),
        std::wstring(L"EmploymentWork\\") + fileName,
        std::wstring(L"..\\..\\EmploymentWork\\") + fileName,
    };

    // Shaderコンパイル失敗時の詳細メッセージを受け取るBlob
    ComPtr<ID3DBlob> errorBlob;
    for (const std::wstring& path : paths)
    {
        HRESULT hr = D3DCompileFromFile(path.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
            entryPoint, target, compileFlags, 0, shaderBlob.ReleaseAndGetAddressOf(), errorBlob.ReleaseAndGetAddressOf());
        if (SUCCEEDED(hr))
        {
            return true;
        }
    }

    MessageBox(nullptr, fileName, L"シェーダーのコンパイルに失敗しました。", MB_OK);
    return false;
}
