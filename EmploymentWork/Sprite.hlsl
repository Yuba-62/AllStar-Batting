cbuffer SpriteBuffer : register(b0)
{
    float2 screenSize;
    float2 padding;
};

Texture2D spriteTexture : register(t0);
SamplerState spriteSampler : register(s0);

struct VSInput
{
    float2 position : POSITION;
    float2 uv : TEXCOORD;
    float4 color : COLOR;
};

struct VSOutput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD;
    float4 color : COLOR;
};

// C++側はピクセル座標で渡し、ここでDirectXのクリップ座標へ変換する
VSOutput VSMain(VSInput input)
{
    VSOutput output;
    output.position = float4(input.position.x / screenSize.x * 2.0f - 1.0f,
                             1.0f - input.position.y / screenSize.y * 2.0f,
                             0.0f,
                             1.0f);
    output.uv = input.uv;
    output.color = input.color;
    return output;
}

// テクスチャ色と頂点色を掛け合わせる
// 白テクスチャを指定すると、従来の単色矩形/線/円としてそのまま使える
float4 PSMain(VSOutput input) : SV_TARGET
{
    return spriteTexture.Sample(spriteSampler, input.uv) * input.color;
}
