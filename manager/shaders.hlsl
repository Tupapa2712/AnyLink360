// SPDX-License-Identifier: GPL-3.0-or-later
float4x4 g_mvp : register(c0);
sampler2D g_tex : register(s0);

struct VS_COLOR_IN {
    float4 pos : POSITION;
    float4 col : COLOR0;
};

struct VS_COLOR_OUT {
    float4 pos : POSITION;
    float4 col : COLOR0;
};

VS_COLOR_OUT VsColor(VS_COLOR_IN input) {
    VS_COLOR_OUT output;
    output.pos = mul(g_mvp, input.pos);
    output.col = input.col;
    return output;
}

float4 PsColor(float4 col : COLOR0) : COLOR0 {
    return col;
}

struct VS_TEX_IN {
    float4 pos : POSITION;
    float4 col : COLOR0;
    float2 uv  : TEXCOORD0;
};

struct VS_TEX_OUT {
    float4 pos : POSITION;
    float4 col : COLOR0;
    float2 uv  : TEXCOORD0;
};

VS_TEX_OUT VsTex(VS_TEX_IN input) {
    VS_TEX_OUT output;
    output.pos = mul(g_mvp, input.pos);
    output.col = input.col;
    output.uv  = input.uv;
    return output;
}

float4 PsTex(float4 col : COLOR0, float2 uv : TEXCOORD0) : COLOR0 {
    return tex2D(g_tex, uv) * col;
}
