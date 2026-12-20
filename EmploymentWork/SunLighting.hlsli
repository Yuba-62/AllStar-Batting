// 正午の太陽と、打席付近・バッティングセンター全体の影。C++ SunBufferと同じ並び。
cbuffer SunBuffer : register(b1)
{
    matrix sunViewProjection[2];
    float4 sunDirection;
    float4 sunOptions;
};
Texture2D<float> sunNearShadow : register(t4);
Texture2D<float> sunFieldShadow : register(t5);
SamplerComparisonState sunShadowSampler : register(s1);

float SampleSunShadow(float3 worldPosition, float3 normal)
{
    if (sunOptions.x < 0.5) return 1.0;
    float4 nearClip = mul(float4(worldPosition, 1), sunViewProjection[0]);
    float3 nearPoint = nearClip.xyz / nearClip.w;
    float2 nearUV = nearPoint.xy * float2(0.5, -0.5) + 0.5;
    float facing = clamp(dot(normal, normalize(sunDirection.xyz)), -1.0, 1.0);
    if (all(nearUV > 0.02) && all(nearUV < 0.98) && nearPoint.z > 0 && nearPoint.z < 1)
    {
        // 深度範囲600m。近景は球の直径より十分小さいバイアスを使う。
        float bias = 0.000008 + 0.000015 * (1.0 - abs(facing));
        float visibility = 0;
        [unroll] for (int y = -1; y <= 1; ++y)
        [unroll] for (int x = -1; x <= 1; ++x)
        {
            float2 sampleUV = nearUV + float2(x, y) * sunOptions.y;
            visibility += sunNearShadow.SampleCmpLevelZero(sunShadowSampler, sampleUV, nearPoint.z - bias);
        }
        return visibility / 9.0;
    }

    // 日差しが浅く当たる看板面では、深度バイアスだけでは影が離れやすい。
    // 光を向く法線方向へ、比較フィルタの幅に合わせて受け側を少しずらす。
    float lateralSlope = sqrt(saturate(1.0 - facing * facing));
    float normalBias = 1.5 * sunOptions.w * lateralSlope;
    float3 lightFacingNormal = facing < 0.0 ? -normal : normal;
    float4 clip = mul(float4(worldPosition + lightFacingNormal * normalBias, 1), sunViewProjection[1]);
    float3 shadowPoint = clip.xyz / clip.w;
    float2 uv = shadowPoint.xy * float2(0.5, -0.5) + 0.5;
    if (any(uv < 0) || any(uv > 1) || shadowPoint.z <= 0 || shadowPoint.z >= 1) return 1.0;
    // 比較サンプラーの線形補間で、影の輪郭を小さな範囲で滑らかにする。
    return sunFieldShadow.SampleCmpLevelZero(sunShadowSampler, uv, shadowPoint.z - 0.000002);
}
