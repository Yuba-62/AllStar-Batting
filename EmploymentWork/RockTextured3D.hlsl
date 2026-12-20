#include "SunLighting.hlsli"
// テクスチャ付き3Dモデル用の定数バッファ
// C++側のTexturedModelConstantBufferと同じ順番で、行列・ライト・カメラ位置を受け取る
cbuffer TexturedModelBuffer : register(b0)
{
    matrix world;
    matrix worldViewProjection;
    float4 lightDirection;
    float4 cameraPosition;
};

// Rockモデルの色テクスチャ。石の基本色を決める
Texture2D baseColorTexture : register(t0);

// Rockモデルの法線マップ。表面の細かい凹凸を光の当たり方へ反映する
Texture2D normalTexture : register(t1);

// Rockモデルのスペキュラテクスチャ。白いほど光沢の反射が強くなる
Texture2D specularTexture : register(t2);

// RockモデルのAOテクスチャ。隙間やくぼみを少し暗くして立体感を出す
Texture2D ambientOcclusionTexture : register(t3);

// テクスチャを滑らかに読むためのサンプラー
SamplerState modelSampler : register(s0);

struct VSInput
{
    float3 position : POSITION;
    float3 normal : NORMAL;
    float3 tangent : TANGENT;
    float2 uv : TEXCOORD;
};

struct VSOutput
{
    float4 position : SV_POSITION;
    float3 worldPosition : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 tangent : TEXCOORD2;
    float2 uv : TEXCOORD3;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    float4 worldPosition = mul(float4(input.position, 1.0f), world);
    output.position = mul(float4(input.position, 1.0f), worldViewProjection);
    output.worldPosition = worldPosition.xyz;
    output.normal = normalize(mul(float4(input.normal, 0.0f), world).xyz);
    output.tangent = normalize(mul(float4(input.tangent, 0.0f), world).xyz);
    output.uv = input.uv;
    return output;
}

// ピクセルシェーダー。4種類のテクスチャとライト計算を合成して、岩らしい質感を出す
float4 PSMain(VSOutput input) : SV_TARGET
{
    float3 baseColor = baseColorTexture.Sample(modelSampler, input.uv).rgb;
    // モニター映像は太陽光・影で暗くせず、指定倍率で発光表示する。
    if (lightDirection.w > 0.0f)
        return float4(saturate(baseColor * lightDirection.w), 1.0f);
    float3 normalSample = normalTexture.Sample(modelSampler, input.uv).rgb * 2.0f - 1.0f;
    float specularStrength = specularTexture.Sample(modelSampler, input.uv).r;
    float ao = ambientOcclusionTexture.Sample(modelSampler, input.uv).r;

    float3 normal = normalize(input.normal);
    float3 tangent = normalize(input.tangent - normal * dot(input.tangent, normal));
    float3 bitangent = normalize(cross(normal, tangent));

    float3x3 tangentToWorld = float3x3(tangent, bitangent, normal);
    float3 mappedNormal = normalize(mul(normalSample, tangentToWorld));

    float3 lightDir = normalize(-lightDirection.xyz);
    float diffuse = saturate(dot(mappedNormal, lightDir));

    float3 viewDir = normalize(cameraPosition.xyz - input.worldPosition);
    float3 halfDir = normalize(lightDir + viewDir);
    float specular = pow(saturate(dot(mappedNormal, halfDir)), 32.0f) * specularStrength;

    const float ambientBase = 0.28f;

    const float ambientAoBoost = 0.08f;

    const float diffuseStrength = 0.72f;

    // 反射光の強さ。昼の強い光で球の輪郭と凹凸が見えやすいように少し上げている
    const float specularStrengthScale = 0.70f;

    float3 ambient = baseColor * (ambientBase + ao * ambientAoBoost);
    float shadow = SampleSunShadow(input.worldPosition, normal);
    float3 litColor = ambient + shadow * (baseColor * diffuse * diffuseStrength + specular.xxx * specularStrengthScale);

    return float4(saturate(litColor), 1.0f);
}
