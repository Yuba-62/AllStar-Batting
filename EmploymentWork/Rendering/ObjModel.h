#pragma once

#include <string>
#include <vector>

#include <DirectXMath.h>

#include "Rendering/Renderer.h"
#include "Core/Vector3.h"

// Wavefront OBJを読み込んでRenderer用メッシュに変換する簡易モデルクラス
// 今回はRock_2.fbxと同梱されているRock_2.objを描画に使う
class ObjModel
{
public:
    // OBJファイルを読み込む。modelScaleは読み込んだ頂点をゲーム空間用に縮小する倍率
    bool LoadFromObj(const std::string& filePath, float modelScale);

    // テクスチャ付きの球メッシュを生成する。FBXを直接読めない環境でも、Baseballなどの球状モデルへ差し替えるために使う
    bool LoadTexturedSphere(const std::string& sourcePath, const std::string& baseColorPath, const std::string& normalPath, const std::string& roughnessPath, float radius, int sliceCount, int stackCount);

    // Binary FBXからメッシュとUVを読み込む。Baseballモデル本来のUVを使うため、縫い目テクスチャの位置が正しくなる
    bool LoadFromFbx(const std::string& filePath, const std::string& baseColorPath, const std::string& normalPath, const std::string& roughnessPath, float modelScale);

    void Draw(const Vector3& position, const Vector3& rotationRadians, const Vector3& scale) const;

    void DrawWithWorldMatrix(const DirectX::XMMATRIX& worldMatrix) const;

    bool IsLoaded() const;

    const std::string& GetSourcePath() const;

    // 野球ボールを実寸7.3cmへ合わせる時など、モデル差し替え後の自動スケール計算に使う
    float GetLocalDiameter() const;

    Vector3 GetLocalSize() const;

    // 例: バットFBXの長さがローカルX方向なら {1,0,0}、Y方向なら {0,1,0} を返す
    Vector3 GetLocalLongestAxisDirection() const;

private:
    // OBJのface要素に書かれる "頂点/UV/法線" 文字列から頂点番号だけを取り出す
    // OBJのface要素1つぶん。"頂点/UV/法線" の3種類の番号を保持する
    struct FaceVertexIndex
    {
        // v行への番号。OBJは1始まりなので、読み込み時に0始まりへ直して使う
        int positionIndex = 0;

        // vt行への番号。UVがないOBJでは0のままになる
        int texcoordIndex = 0;

        // vn行への番号。法線がないOBJでは0のままになる
        int normalIndex = 0;
    };

    // OBJのface要素に書かれる "頂点/UV/法線" 文字列を、3つの番号へ分解する
    static bool ParseFaceVertexIndex(const std::string& token, FaceVertexIndex& vertexIndex);

    // OBJファイル名からRock_2_Texなどのテクスチャフォルダを推測し、BaseColor/Normal/Specular/AOを読み込む
    void LoadModelTextures(const std::string& filePath);

private:
    std::vector<Renderer::MeshVertex> m_vertices;

    // モデルの基本色テクスチャ。石そのものの色を表す
    Renderer::Texture m_baseColorTexture = {};

    // モデルの法線テクスチャ。細かい凹凸をライト計算に反映する
    Renderer::Texture m_normalTexture = {};

    // モデルのスペキュラテクスチャ。光沢や反射の強さを表す
    Renderer::Texture m_specularTexture = {};

    // モデルのAOテクスチャ。くぼみや隙間の暗さを表す
    Renderer::Texture m_ambientOcclusionTexture = {};

    // 読み込んだOBJファイルのパス。差し替え確認やデバッグ表示に使える
    std::string m_sourcePath;

    float m_localDiameter = 0.0f;

    // FBX/OBJを中心寄せした後のローカル座標を基準にし、バットの長手方向判定に使う
    Vector3 m_localSize = {};

    Vector3 m_localLongestAxisDirection = { 1.0f, 0.0f, 0.0f };

    bool m_loaded = false;
};


