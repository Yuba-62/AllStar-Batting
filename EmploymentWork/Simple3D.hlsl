#include "SunLighting.hlsli"
cbuffer ModelBuffer : register(b0)
{
    matrix worldViewProjection;
    matrix world;
};

struct VSInput
{
    float3 normal : NORMAL;
    float3 position : POSITION;
    float4 color : COLOR;
};

struct VSOutput
{
    float4 position : SV_POSITION;
    float4 color : COLOR;
    float3 localPosition : TEXCOORD0;
    float3 worldPosition : TEXCOORD1;
    float3 smoothNormal : TEXCOORD2;
};

VSOutput VSMain(VSInput input)
{
    VSOutput output;
    output.position = mul(float4(input.position, 1.0f), worldViewProjection);
    output.color = input.color;
    output.localPosition = input.position;
    output.worldPosition = mul(float4(input.position, 1), world).xyz;
    output.smoothNormal = input.normal.z == -2 ? 0 : mul(input.normal,(float3x3)world);
    return output;
}

Texture2D<float4> clothGrid : register(t0);
VSOutput VSCloth(VSInput input)
{
    if (input.normal.z == -2)
    {
        float2 grid=input.normal.xy;
        int2 cell=int2(floor(grid));
        float2 f=frac(grid);
        float3 a=clothGrid.Load(int3(cell,0)).xyz;
        float3 b=clothGrid.Load(int3(cell+(f.x>=f.y ? int2(1,0) : int2(0,1)),0)).xyz;
        float3 c=clothGrid.Load(int3(cell+1,0)).xyz;
        float3 surface=a*(1-max(f.x,f.y))+b*abs(f.x-f.y)+c*min(f.x,f.y);
        input.position.z+=surface.z;
        input.normal=float3(surface.xy,1);
    }
    return VSMain(input);
}

// 地表だけにワールド寸法の粒状感を与える。白線・ボール・半透明の補助線は色を保つ。
float4 PSMain(VSOutput input) : SV_TARGET
{
    float3 color = input.color.rgb;
    bool ground = input.localPosition.y < 0.005 && input.color.a > 0.99;
    if (ground && max(color.r, max(color.g, color.b)) < 0.8)
    {
        float2 p = input.localPosition.xz;
        float grain = frac(sin(dot(floor(p * 65.0), float2(127.1, 311.7))) * 43758.5453);
        // 遠方の細粒はピクセルより小さくなるため消し、ちらつきを抑える。
        float footprint = max(length(ddx(p)), length(ddy(p)));
        float detail = 1.0 - smoothstep(0.01, 0.08, footprint);
        float broad = sin(p.x * 1.7 + sin(p.y * 0.8)) * sin(p.y * 2.3) * 0.035;
        color *= 1.0 + broad + (grain - 0.5) * 0.18 * detail;
    }
    if (sunOptions.z > 0.5 && input.color.a > 0.99)
    {
        // 両面描画の球場メッシュ。面の傾斜をワールド座標から求める。
        float3 n = normalize(cross(ddx(input.worldPosition), ddy(input.worldPosition)));
        if (dot(input.smoothNormal,input.smoothNormal)>.001) n=normalize(input.smoothNormal);
        float diffuse = abs(dot(n, normalize(sunDirection.xyz)));
        float shadow = SampleSunShadow(input.worldPosition, n);
        color *= 0.36 + 0.64 * diffuse * shadow;
    }
    return float4(color, input.color.a);
}

// ネット面上の実寸。タイトル・プレイ・リプレイのすべてのカメラで共有する。
static const float NET_CELL_METERS = 0.36;
static const float NET_CORD_METERS = 0.026;

// 周期格子に沿って、この位置までに糸が占めた長さ（格子1マス = 1）。
float2 CordIntegral(float2 position, float cordFraction)
{
    return floor(position) * cordFraction + min(frac(position), cordFraction);
}

float4 PSNet(VSOutput input) : SV_TARGET
{
    const float cord = NET_CORD_METERS / NET_CELL_METERS;
    float2 cell = input.localPosition.xy / NET_CELL_METERS;
    float2 footprint = clamp(fwidth(cell), 0.0001, 1.0);
    float2 center = frac(cell) + 0.5 * cord;
    float2 halfPixel = 0.5 * footprint;
    float2 coverage = saturate((CordIntegral(center + halfPixel, cord)
                              - CordIntegral(center - halfPixel, cord)) / footprint);
    // 1マスが数画素を下回った方向だけ平均被覆率に近づけ、斜めや遠方の縞を抑える。
    coverage = lerp(coverage, cord, smoothstep(0.35, 0.75, footprint));
    float opacity = coverage.x + coverage.y - coverage.x * coverage.y;
    float cordLight = clamp(1 + .55 * dot(input.smoothNormal, sunDirection.xyz), .65, 1.5);
    return float4(float3(0.065, 0.18, 0.14) * cordLight, opacity);
}
