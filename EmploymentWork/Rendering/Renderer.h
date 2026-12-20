#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <cstdint>
#include <d3d11.h>
#include <DirectXMath.h>
#include <string>
#include <vector>
#include <wrl/client.h>

#include "Rendering/Camera.h"
#include "Core/Vector3.h"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")

// DirectX11の描画基盤
class Renderer
{
public:
    // 画像読み込みを追加したい場合も、最終的にはこのShaderResourceViewへ入れればDrawSpriteで使える
    struct Texture
    {
        // GPU上の画像をPixelShaderから読むためのビュー
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> shaderResourceView;

        uint32_t width = 0;

        uint32_t height = 0;
    };

    // OBJなどのモデル読み込みクラスは、この形式へ変換してRendererへ渡す
    struct MeshVertex
    {
        Vector3 position = {};

        // モデル表面の向きを表す法線。ライト計算で明るい面/暗い面を作るために使う
        Vector3 normal = { 0.0f, 1.0f, 0.0f };

        // 法線マップを貼る時の基準方向。UVから計算し、凹凸の向きを正しくワールドへ変換する
        Vector3 tangent = { 1.0f, 0.0f, 0.0f };

        // テクスチャの横方向座標。0.0fから1.0fの範囲で画像のどこを読むか決める
        float u = 0.0f;

        // テクスチャの縦方向座標。OBJのV座標をDirectXの画像向きに合わせて使う
        float v = 0.0f;

        float r = 1.0f;

        float g = 1.0f;

        float b = 1.0f;

        float a = 1.0f;
    };
    // 0=通常照明、正の値=画面素材の発光表示倍率。描画後は0へ戻す。
    inline static float texturedScreenBrightness = 0.0f;

    // DirectX11のDevice、SwapChain、Shaderなど描画に必要なものを初期化する
    static bool Init(HWND hWnd, uint32_t width, uint32_t height);

    // Initで作ったDirectX11リソースを解放する
    static void Uninit();

    // 1フレームの描画開始処理。画面を指定色でクリアする
    static void BeginFrame(float r, float g, float b, float a, float frameRemainderSeconds = 0.0f);
    // 固定時間更新を終えた後に残る秒数。描画だけの補間に使う。
    static float GetFrameRemainderSeconds() noexcept { return m_frameRemainderSeconds; }

    // 1フレームの描画終了処理。バックバッファを画面へ表示する
    static void EndFrame();

    static void Resize(uint32_t width, uint32_t height);

    // UIやSceneはApplicationへ逆依存せず、この描画境界からサイズを取得する
    static uint32_t GetScreenWidth() noexcept;
    static uint32_t GetScreenHeight() noexcept;

    // DirectX11のDeviceを外部から使いたい時に取得する
    static ID3D11Device* GetDevice();

    // DirectX11のDeviceContextを外部から使いたい時に取得する
    static ID3D11DeviceContext* GetContext();

    static void SetCamera(const Camera& camera);

    // 正午の太陽。マウンド・打席の固定範囲(0)と球場全体(1)の深度を描いてから通常描画へ戻す。
    static Vector3 GetSunGroundProjection(const Vector3& position);
    static void PrepareSunShadows(float homePlateZ);
    static void BeginSunShadowPass(int cascade);
    static void EndSunShadowPass();

    static void SetViewport(float x, float y, float width, float height);

    static void ResetViewport();

    // 既に描いた色は残したまま、後から描く3DワイプがScene本体の深度に隠れないようにする
    static void ClearDepth();

    // テクスチャ付きの四角形を描く。UI画像や白テクスチャを使った単色描画の土台
    static void DrawSprite(float x, float y, float width, float height, const Texture* texture,
        float r = 1.0f, float g = 1.0f, float b = 1.0f, float a = 1.0f);

    // 単色の塗りつぶし四角形を描く。内部では白テクスチャのDrawSpriteを使う
    static void DrawFilledRect(float x, float y, float width, float height, float r, float g, float b, float a);
    static void DrawSkyGradient(float width, float height);

    static void DrawLine(float x1, float y1, float x2, float y2, float thickness, float r, float g, float b, float a);

    // UTF-8の日本語を含むUI文字列を、野球中継テロップ風の太い游ゴシックで描く
    // 同じ文字列はGPUテクスチャとして再利用するため、毎フレーム文字画像を作り直さない
    static void DrawTextUtf8(float x, float y, const char* text, float fontSizePixels,
        float r = 1.0f, float g = 1.0f, float b = 1.0f, float a = 1.0f, bool bold = true);

    // 固定サイズの文字テクスチャを中央基準で拡縮し、毎フレームの文字生成を避ける。
    static void DrawCenteredScaledTextUtf8(float centerX, float centerY, const char* text,
        float fontSizePixels, float scale, float r, float g, float b);

    static float MeasureTextUtf8(const char* text, float fontSizePixels, bool bold = true);

    // +Z側から読む看板文字。3Dメッシュとして遠近・奥行き判定に従う。
    static void DrawPanelText3D(const Vector3& center, float maxWidth, float maxHeight,
        const char* text, float r, float g, float b, bool facePitcher = false);

    static void DrawFilledCircle(float centerX, float centerY, float radius, float r, float g, float b, float a, int segments = 32);
    static void DrawCircleOutline(float centerX, float centerY, float radius, float thickness,
        float r, float g, float b, float a);

    // テクスチャ生成: 画像ファイル読み込み前でも見た目確認ができるように、GPU上で作れる簡易テクスチャを用意する
    static Texture CreateSolidTexture(uint32_t colorRGBA, uint32_t width = 1, uint32_t height = 1);
    static Texture CreateCheckerTexture(uint32_t colorA, uint32_t colorB, uint32_t size = 64, uint32_t cellSize = 8);

    // 画像ファイルをDirectX11のTextureとして読み込む。jpg/pngなどをWIC経由で読み、モデル用テクスチャに使う
    static Texture LoadTextureFromFile(const std::string& filePath);

    // 野球ゲームではベース、投手板、仮の選手当たり判定などの確認に使える
    static void DrawCube(const Vector3& position, const Vector3& scale, float r, float g, float b, float a);

    // OBJ/FBXなどのモデルを差し替えて描くための共通入口
    static void DrawTriangleMesh(const std::vector<MeshVertex>& vertices, const Vector3& position, const Vector3& rotationRadians, const Vector3& scale);
    static void DrawFieldMesh(Microsoft::WRL::ComPtr<ID3D11Buffer>& cache, const std::vector<MeshVertex>& mesh,
        size_t dirtyBegin, size_t signBegin, float homeZ, bool bent);
    static bool UploadClothGrid(const std::vector<float>& depth, int columns, int rows, float width, float height);
    static void DrawTriangleMesh(const std::vector<MeshVertex>& vertices, const Vector3& position, const Vector3& rotationRadians, const Vector3& scale,
        size_t smoothNormalStart);

    // 施設の網を、実寸の直交する2辺が張る面に描く。
    static void DrawNetPanel(const Vector3& origin, const Vector3& across, const Vector3& up,
        const std::vector<float>& displacement, int columns, int rows);

    // FBXの材質色だけで白い球・赤い縫い目を出すモデルを、任意軸回転させたい時に使う
    static void DrawTriangleMeshWithWorldMatrix(const std::vector<MeshVertex>& vertices, const DirectX::XMMATRIX& worldMatrix);

    static void DrawTexturedTriangleMesh(const std::vector<MeshVertex>& vertices, const Vector3& position, const Vector3& rotationRadians, const Vector3& scale,
        const Texture* baseColorTexture, const Texture* normalTexture, const Texture* specularTexture, const Texture* ambientOcclusionTexture);

    static void DrawTexturedTriangleMeshWithWorldMatrix(const std::vector<MeshVertex>& vertices, const DirectX::XMMATRIX& worldMatrix,
        const Texture* baseColorTexture, const Texture* normalTexture, const Texture* specularTexture, const Texture* ambientOcclusionTexture);

    static void DrawDebugLine3D(const Vector3& from, const Vector3& to, float r, float g, float b, float a);
    static void DrawDebugGrid3D(float halfSize, float step, float y, float r, float g, float b, float a);

private:
    // 2D描画用の頂点情報。座標、UV、色を1頂点ぶん持つ
    struct Vertex2D
    {
        float x;

        float y;

        // テクスチャの横方向UV
        float u;

        // テクスチャの縦方向UV
        float v;

        float r;

        float g;

        float b;

        float a;
    };

    struct Vertex3D
    {
        float x;

        float y;

        float z;

        float r;

        float g;

        float b;

        float a;
        Vector3 normal{};
    };

    // SwapChainから画面に表示するためのバックバッファを取得し、RenderTargetViewを作る
    // テクスチャ付き3Dモデル用の頂点情報。位置、法線、接線、UVをHLSLへ渡す
    struct TexturedVertex3D
    {
        float x;
        float y;
        float z;

        // モデル空間の法線。ライトの当たり方を計算する
        float nx;
        float ny;
        float nz;

        // モデル空間の接線。NormalMapの向きを復元するために使う
        float tx;
        float ty;
        float tz;

        // テクスチャの横方向座標
        float u;

        // テクスチャの縦方向座標
        float v;
    };

    static bool CreateBackBuffer(uint32_t width, uint32_t height);

    static bool CreateDepthBuffer(uint32_t width, uint32_t height);

    // ブレンド、深度、サンプラーなどの描画状態を作る
    static bool CreateRenderStates();
    static bool CreateSunShadowResources();
    static void BindSunLighting(bool triangles);

    // 2D描画用のShader、InputLayout、VertexBuffer、ConstantBufferを作る
    static bool Create2DResources();

    // 3D描画用のShader、InputLayout、VertexBuffer、ConstantBufferを作る
    static bool Create3DResources();

    // テクスチャ付き3Dモデル用のShader、InputLayout、VertexBuffer、ConstantBufferを作る
    static bool CreateTextured3DResources();

    // 画像がない時でも単色描画できるよう、白い1x1テクスチャを作る
    static bool CreateDefaultTextures();

    // 2D頂点配列をGPUへ送り、三角形として描画する
    static void DrawTriangles2D(const Vertex2D* vertices, uint32_t vertexCount, const Texture* texture);

    // 3D頂点配列をGPUへ送り、指定されたトポロジで描画する
    // 3D頂点配列をGPUへ送り、指定されたトポロジとワールド行列で描画する
    static void DrawVertices3D(const Vertex3D* vertices, uint32_t vertexCount, D3D11_PRIMITIVE_TOPOLOGY topology, const DirectX::XMMATRIX& worldMatrix, bool netPanel = false);
    static void DrawBuffer3D(ID3D11Buffer* buffer, UINT startVertex, UINT vertexCount,
        D3D11_PRIMITIVE_TOPOLOGY topology, const DirectX::XMMATRIX& worldMatrix, bool netPanel, bool bent = false);

    // テクスチャ付き3D頂点をGPUへ送り、質感用HLSLで描画する
    static void DrawTexturedVertices3D(const TexturedVertex3D* vertices, uint32_t vertexCount, const DirectX::XMMATRIX& worldMatrix,
        const Texture* baseColorTexture, const Texture* normalTexture, const Texture* specularTexture, const Texture* ambientOcclusionTexture);

    // HLSLファイルを読み込み、指定されたエントリーポイントとShaderモデルでコンパイルする
    static bool CompileShaderFile(const wchar_t* fileName, const char* entryPoint, const char* target, Microsoft::WRL::ComPtr<ID3DBlob>& shaderBlob);

private:
    // GPUリソースを作る中心になるDirectX11 Device
    static Microsoft::WRL::ComPtr<ID3D11Device> m_device;

    // GPUへ描画命令を送るDirectX11 DeviceContext
    static Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context;

    // 表示用バックバッファを管理するSwapChain
    static Microsoft::WRL::ComPtr<IDXGISwapChain> m_swapChain;

    static Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_renderTargetView;

    // 深度情報を保存するTexture
    static Microsoft::WRL::ComPtr<ID3D11Texture2D> m_depthStencilBuffer;

    // DepthBufferをDepthStencilとして使うためのView
    static Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_depthStencilView;

    // 実際に作成できたDirectXの機能レベル
    static D3D_FEATURE_LEVEL m_featureLevel;

    static Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader2D;

    static Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader2D;

    // 2D頂点のメモリ配置をShaderへ伝えるInputLayout
    static Microsoft::WRL::ComPtr<ID3D11InputLayout> m_inputLayout2D;

    // 2D頂点を一時的にGPUへ送るためのVertexBuffer
    static Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertexBuffer2D;

    // 2D Shaderへ画面サイズなどを渡すConstantBuffer
    static Microsoft::WRL::ComPtr<ID3D11Buffer> m_constantBuffer2D;

    static Microsoft::WRL::ComPtr<ID3D11VertexShader> m_vertexShader3D;

    static Microsoft::WRL::ComPtr<ID3D11PixelShader> m_pixelShader3D;
    static Microsoft::WRL::ComPtr<ID3D11PixelShader> m_netPixelShader;

    // 3D頂点のメモリ配置をShaderへ伝えるInputLayout
    static Microsoft::WRL::ComPtr<ID3D11InputLayout> m_inputLayout3D;

    // 3D頂点を一時的にGPUへ送るためのVertexBuffer
    static Microsoft::WRL::ComPtr<ID3D11Buffer> m_vertexBuffer3D;

    // 3D Shaderへワールドビュー射影行列を渡すConstantBuffer
    static Microsoft::WRL::ComPtr<ID3D11Buffer> m_constantBuffer3D;

    // テクスチャ付き3Dモデル用の頂点シェーダー
    static Microsoft::WRL::ComPtr<ID3D11VertexShader> m_texturedVertexShader3D;

    // テクスチャ付き3Dモデル用のピクセルシェーダー
    static Microsoft::WRL::ComPtr<ID3D11PixelShader> m_texturedPixelShader3D;

    // テクスチャ付き3D頂点のメモリ配置をShaderへ教えるInputLayout
    static Microsoft::WRL::ComPtr<ID3D11InputLayout> m_texturedInputLayout3D;

    // テクスチャ付き3D頂点を一時的にGPUへ送るVertexBuffer
    static Microsoft::WRL::ComPtr<ID3D11Buffer> m_texturedVertexBuffer3D;

    // テクスチャ付き3D Shaderへワールド行列、ライト、カメラ位置を渡すConstantBuffer
    static Microsoft::WRL::ComPtr<ID3D11Buffer> m_texturedConstantBuffer3D;

    // 半透明描画を有効にするためのBlendState
    static Microsoft::WRL::ComPtr<ID3D11BlendState> m_alphaBlendState;

    // 3D描画で奥行き判定を有効にするDepthStencilState
    static Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depthEnableState;
    static Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depthReadOnlyState;

    // 2D UI描画で奥行き判定を無効にするDepthStencilState
    static Microsoft::WRL::ComPtr<ID3D11DepthStencilState> m_depthDisableState;

    // テクスチャを読む時の補間方法や範囲外処理を決めるSamplerState
    static Microsoft::WRL::ComPtr<ID3D11SamplerState> m_samplerState;

    // 2D線や読み込みモデルが裏面扱いで消えないようにするRasterizerState
    static Microsoft::WRL::ComPtr<ID3D11RasterizerState> m_cullNoneRasterizerState;

    // 単色図形を描くために使う白いテクスチャ
    static Texture m_whiteTexture;

    static Camera m_camera;

    static uint32_t m_screenWidth;

    static uint32_t m_screenHeight;

    static float m_activeViewportWidth;
    static float m_frameRemainderSeconds;

    static float m_activeViewportHeight;

    // 小さな図形ごとにWRITE_DISCARDするとGPUドライバーがバッファを大量に複製するため、
    static uint32_t m_vertexBuffer2DWriteOffset;
    static uint32_t m_vertexBuffer3DWriteOffset;
    static uint32_t m_texturedVertexBuffer3DWriteOffset;
};
