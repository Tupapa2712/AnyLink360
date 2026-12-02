#include "ui_d3d9.h"
#include "ui_atlas.h"
#include <d3dx9.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

typedef struct _UI_VERTEX {
    float x, y, z, w;
    DWORD color;
    float u, v;
} UI_VERTEX;

#define UI_MAX_QUADS 4096u

static IDirect3D9*                  g_d3d      = NULL;
static IDirect3DDevice9*            g_dev      = NULL;
static IDirect3DVertexDeclaration9* g_vdecl    = NULL;
static IDirect3DVertexShader9*      g_vs       = NULL;
static IDirect3DPixelShader9*       g_psSolid  = NULL;
static IDirect3DPixelShader9*       g_psAtlas  = NULL;
static IDirect3DTexture9*           g_atlasTex = NULL;

static BOOL  g_widescreen = TRUE;
static float g_bbW        = 1280.0f;
static float g_bbH        = 720.0f;
static float g_scaleX     = 1.0f;
static float g_scaleY     = 1.0f;
static float g_offX       = 0.0f;
static float g_offY       = 0.0f;

static UI_VERTEX g_quadVerts[UI_MAX_QUADS * 4u];
static UINT      g_quadCount  = 0;
static BOOL      g_batchAtlas = FALSE;

static const char g_vsSrc[] =
    "struct VS_IN { float4 pos : POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };\n"
    "struct VS_OUT { float4 pos : POSITION; float4 col : COLOR0; float2 uv : TEXCOORD0; };\n"
    "float4 cInvScreen : register(c0);\n"
    "VS_OUT main(VS_IN i) {\n"
    "  VS_OUT o;\n"
    "  o.pos.x = (i.pos.x * cInvScreen.x) * 2.0f - 1.0f;\n"
    "  o.pos.y = 1.0f - (i.pos.y * cInvScreen.y) * 2.0f;\n"
    "  o.pos.z = 0.0f;\n"
    "  o.pos.w = 1.0f;\n"
    "  o.col = i.col;\n"
    "  o.uv  = i.uv;\n"
    "  return o;\n"
    "}\n";

static const char g_psSolidSrc[] =
    "struct PS_IN { float4 col : COLOR0; float2 uv : TEXCOORD0; };\n"
    "float4 main(PS_IN i) : COLOR0 { return i.col; }\n";

static const char g_psAtlasSrc[] =
    "sampler2D sAtlas : register(s0);\n"
    "struct PS_IN { float4 col : COLOR0; float2 uv : TEXCOORD0; };\n"
    "float4 main(PS_IN i) : COLOR0 { return tex2D(sAtlas, i.uv) * i.col; }\n";

static VOID flush_batch(VOID) {
    if (g_quadCount == 0 || g_dev == NULL) return;
    IDirect3DDevice9_SetPixelShader(g_dev, g_batchAtlas ? g_psAtlas : g_psSolid);
    if (g_batchAtlas) {
        IDirect3DDevice9_SetTexture(g_dev, 0, (IDirect3DBaseTexture9*)g_atlasTex);
    } else {
        IDirect3DDevice9_SetTexture(g_dev, 0, NULL);
    }
    IDirect3DDevice9_DrawPrimitiveUP(g_dev, D3DPT_QUADLIST, g_quadCount, g_quadVerts, sizeof(UI_VERTEX));
    g_quadCount = 0;
}

static VOID push_quad_grad(
    float x, float y, float w, float h,
    float u0, float v0, float u1, float v1,
    DWORD colTop, DWORD colBot, BOOL useAtlas
) {
    float sx0, sy0, sx1, sy1;
    UI_VERTEX* v;

    if (g_quadCount > 0 && g_batchAtlas != useAtlas) {
        flush_batch();
    }
    if (g_quadCount >= UI_MAX_QUADS) {
        flush_batch();
    }
    g_batchAtlas = useAtlas;

    sx0 = g_offX + x * g_scaleX;
    sy0 = g_offY + y * g_scaleY;
    sx1 = g_offX + (x + w) * g_scaleX;
    sy1 = g_offY + (y + h) * g_scaleY;

    v = &g_quadVerts[g_quadCount * 4u];
    v[0].x = sx0; v[0].y = sy0; v[0].z = 0.0f; v[0].w = 1.0f; v[0].color = colTop; v[0].u = u0; v[0].v = v0;
    v[1].x = sx1; v[1].y = sy0; v[1].z = 0.0f; v[1].w = 1.0f; v[1].color = colTop; v[1].u = u1; v[1].v = v0;
    v[2].x = sx1; v[2].y = sy1; v[2].z = 0.0f; v[2].w = 1.0f; v[2].color = colBot; v[2].u = u1; v[2].v = v1;
    v[3].x = sx0; v[3].y = sy1; v[3].z = 0.0f; v[3].w = 1.0f; v[3].color = colBot; v[3].u = u0; v[3].v = v1;
    g_quadCount++;
}

static BOOL build_atlas_texture(VOID) {
    D3DLOCKED_RECT lr;
    HRESULT hr;
    UINT y, x;

    hr = IDirect3DDevice9_CreateTexture(
        g_dev, UI_ATLAS_W, UI_ATLAS_H, 1u, 0u, D3DFMT_LIN_A8R8G8B8, D3DPOOL_DEFAULT, &g_atlasTex, NULL
    );
    if (FAILED(hr) || g_atlasTex == NULL) {
        return FALSE;
    }

    hr = IDirect3DTexture9_LockRect(g_atlasTex, 0u, &lr, NULL, 0u);
    if (FAILED(hr)) {
        return FALSE;
    }

    for (y = 0; y < UI_ATLAS_H; y++) {
        DWORD* dst = (DWORD*)((BYTE*)lr.pBits + y * (UINT)lr.Pitch);
        const uint8_t* src = &g_uiAtlasAlpha[y * UI_ATLAS_W];
        for (x = 0; x < UI_ATLAS_W; x++) {
            DWORD a = (DWORD)src[x];
            dst[x] = (a << 24) | 0x00FFFFFFu;
        }
    }

    IDirect3DTexture9_UnlockRect(g_atlasTex, 0u);
    return TRUE;
}

BOOL Ui_Init(VOID) {
    XVIDEO_MODE           vm;
    D3DPRESENT_PARAMETERS d3dpp;
    ID3DXBuffer*          code = NULL;
    HRESULT               hr;
    static const D3DVERTEXELEMENT9 elems[] = {
        { 0,  0, D3DDECLTYPE_FLOAT4,   D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
        { 0, 16, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR,    0 },
        { 0, 20, D3DDECLTYPE_FLOAT2,   D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
        D3DDECL_END()
    };

    memset(&vm, 0, sizeof(vm));
    XGetVideoMode(&vm);
    g_widescreen = vm.fIsWideScreen ? TRUE : FALSE;

    memset(&d3dpp, 0, sizeof(d3dpp));
    if (g_widescreen) {
        /* 720p / 1080i / 1080p / 16:9 VGA (ANA/HANA scales 1280x720 cleanly to 1080p with zero eDRAM tiling!) */
        d3dpp.BackBufferWidth  = 1280u;
        d3dpp.BackBufferHeight = 720u;
    } else if (vm.dwDisplayWidth >= 1024u && vm.dwDisplayHeight >= 768u) {
        /* 4:3 HD / VGA (1024x768, 1280x1024) */
        d3dpp.BackBufferWidth  = 1024u;
        d3dpp.BackBufferHeight = 768u;
    } else {
        /* 4:3 SD (480i / 480p / 576i) */
        d3dpp.BackBufferWidth  = 640u;
        d3dpp.BackBufferHeight = 480u;
    }
    d3dpp.BackBufferFormat       = D3DFMT_A8R8G8B8;
    d3dpp.FrontBufferFormat      = D3DFMT_LE_X8R8G8B8;
    d3dpp.BackBufferCount        = 1u;
    d3dpp.MultiSampleType        = D3DMULTISAMPLE_NONE;
    d3dpp.SwapEffect             = D3DSWAPEFFECT_DISCARD;
    d3dpp.EnableAutoDepthStencil = FALSE;
    d3dpp.PresentationInterval   = D3DPRESENT_INTERVAL_ONE;

    g_bbW = (float)d3dpp.BackBufferWidth;
    g_bbH = (float)d3dpp.BackBufferHeight;

    if (g_widescreen) {
        float safeW = g_bbW * 0.93f;
        float safeH = g_bbH * 0.93f;
        g_scaleX = safeW / UI_VIRTUAL_W;
        g_scaleY = safeH / UI_VIRTUAL_H;
        g_offX   = (g_bbW - safeW) * 0.5f;
        g_offY   = (g_bbH - safeH) * 0.5f;
    } else {
        float safeW = g_bbW * 0.91f;
        float safeH = g_bbH * 0.90f;
        g_scaleX = safeW / UI_VIRTUAL_W;
        g_scaleY = safeH / UI_VIRTUAL_H;
        g_offX   = (g_bbW - safeW) * 0.5f;
        g_offY   = (g_bbH - safeH) * 0.5f;
    }

    g_d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (g_d3d == NULL) return FALSE;

    hr = IDirect3D9_CreateDevice(g_d3d, 0u, D3DDEVTYPE_HAL, NULL, D3DCREATE_HARDWARE_VERTEXPROCESSING, &d3dpp, &g_dev);
    if (FAILED(hr) || g_dev == NULL) return FALSE;

    hr = IDirect3DDevice9_CreateVertexDeclaration(g_dev, elems, &g_vdecl);
    if (FAILED(hr)) return FALSE;

    hr = D3DXCompileShader(g_vsSrc, (UINT)strlen(g_vsSrc), NULL, NULL, "main", "vs_2_0", 0u, &code, NULL, NULL);
    if (FAILED(hr) || code == NULL) return FALSE;
    hr = IDirect3DDevice9_CreateVertexShader(g_dev, (const DWORD*)code->lpVtbl->GetBufferPointer(code), &g_vs);
    code->lpVtbl->Release(code);
    code = NULL;
    if (FAILED(hr)) return FALSE;

    hr = D3DXCompileShader(g_psSolidSrc, (UINT)strlen(g_psSolidSrc), NULL, NULL, "main", "ps_2_0", 0u, &code, NULL, NULL);
    if (FAILED(hr) || code == NULL) return FALSE;
    hr = IDirect3DDevice9_CreatePixelShader(g_dev, (const DWORD*)code->lpVtbl->GetBufferPointer(code), &g_psSolid);
    code->lpVtbl->Release(code);
    code = NULL;
    if (FAILED(hr)) return FALSE;

    hr = D3DXCompileShader(g_psAtlasSrc, (UINT)strlen(g_psAtlasSrc), NULL, NULL, "main", "ps_2_0", 0u, &code, NULL, NULL);
    if (FAILED(hr) || code == NULL) return FALSE;
    hr = IDirect3DDevice9_CreatePixelShader(g_dev, (const DWORD*)code->lpVtbl->GetBufferPointer(code), &g_psAtlas);
    code->lpVtbl->Release(code);
    code = NULL;
    if (FAILED(hr)) return FALSE;

    if (!build_atlas_texture()) return FALSE;

    return TRUE;
}

VOID Ui_Shutdown(VOID) {
    if (g_atlasTex) { IDirect3DTexture9_Release(g_atlasTex); g_atlasTex = NULL; }
    if (g_psAtlas)  { IDirect3DPixelShader9_Release(g_psAtlas); g_psAtlas = NULL; }
    if (g_psSolid)  { IDirect3DPixelShader9_Release(g_psSolid); g_psSolid = NULL; }
    if (g_vs)       { IDirect3DVertexShader9_Release(g_vs); g_vs = NULL; }
    if (g_vdecl)    { IDirect3DVertexDeclaration9_Release(g_vdecl); g_vdecl = NULL; }
    if (g_dev)      { IDirect3DDevice9_Release(g_dev); g_dev = NULL; }
    if (g_d3d)      { IDirect3D9_Release(g_d3d); g_d3d = NULL; }
}

BOOL Ui_IsWidescreen(VOID) {
    return g_widescreen;
}

VOID Ui_BeginFrame(DWORD clearColor) {
    float invScreen[4];
    invScreen[0] = 1.0f / g_bbW;
    invScreen[1] = 1.0f / g_bbH;
    invScreen[2] = 0.0f;
    invScreen[3] = 0.0f;

    IDirect3DDevice9_Clear(g_dev, 0u, NULL, D3DCLEAR_TARGET, clearColor, 1.0f, 0u);
    IDirect3DDevice9_BeginScene(g_dev);

    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_ZENABLE, FALSE);
    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_CULLMODE, D3DCULL_NONE);
    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_ALPHABLENDENABLE, TRUE);
    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    IDirect3DDevice9_SetRenderState(g_dev, D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    /* Bilinear filtering for smooth anti-aliased Segoe UI typography and soft vector icons! */
    IDirect3DDevice9_SetSamplerState(g_dev, 0u, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice9_SetSamplerState(g_dev, 0u, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    IDirect3DDevice9_SetSamplerState(g_dev, 0u, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    IDirect3DDevice9_SetSamplerState(g_dev, 0u, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);

    IDirect3DDevice9_SetVertexDeclaration(g_dev, g_vdecl);
    IDirect3DDevice9_SetVertexShader(g_dev, g_vs);
    IDirect3DDevice9_SetVertexShaderConstantF(g_dev, 0u, invScreen, 1u);

    g_quadCount = 0;
}

VOID Ui_EndFrame(VOID) {
    flush_batch();
    IDirect3DDevice9_EndScene(g_dev);
    IDirect3DDevice9_Present(g_dev, NULL, NULL, NULL, NULL);
}

VOID Ui_FillRect(float x, float y, float w, float h, DWORD color) {
    push_quad_grad(x, y, w, h, 0.0f, 0.0f, 1.0f, 1.0f, color, color, FALSE);
}

VOID Ui_FillGradRect(float x, float y, float w, float h, DWORD colTop, DWORD colBot) {
    push_quad_grad(x, y, w, h, 0.0f, 0.0f, 1.0f, 1.0f, colTop, colBot, FALSE);
}

VOID Ui_DrawRoundRect(float x, float y, float w, float h, float r, DWORD color) {
    float u0, v0, u1, v1;
    if (r <= 0.5f) {
        Ui_FillRect(x, y, w, h, color);
        return;
    }
    if (r > w * 0.5f) r = w * 0.5f;
    if (r > h * 0.5f) r = h * 0.5f;

    /* Corner quadrant icon #2 lives at x=96..144, y=256..304 (inner 40x40 at 100..140, 260..300) */
    u0 = 100.5f / (float)UI_ATLAS_W;
    v0 = 260.5f / (float)UI_ATLAS_H;
    u1 = 139.5f / (float)UI_ATLAS_W;
    v1 = 299.5f / (float)UI_ATLAS_H;

    /* 4 smooth anti-aliased corners */
    push_quad_grad(x,         y,         r, r, u0, v0, u1, v1, color, color, TRUE); /* TL */
    push_quad_grad(x + w - r, y,         r, r, u1, v0, u0, v1, color, color, TRUE); /* TR */
    push_quad_grad(x + w - r, y + h - r, r, r, u1, v1, u0, v0, color, color, TRUE); /* BR */
    push_quad_grad(x,         y + h - r, r, r, u0, v1, u1, v0, color, color, TRUE); /* BL */

    /* Solid center + edges */
    if (w > r * 2.0f) {
        Ui_FillRect(x + r, y,         w - r * 2.0f, r,            color);
        Ui_FillRect(x + r, y + h - r, w - r * 2.0f, r,            color);
    }
    if (h > r * 2.0f) {
        Ui_FillRect(x, y + r, w, h - r * 2.0f, color);
    }
}

VOID Ui_DrawCard(float x, float y, float w, float h, float radius, DWORD fillCol, DWORD borderCol, BOOL glow) {
    /* Subtle soft drop shadow */
    Ui_DrawRoundRect(x + 2.0f, y + 3.0f, w, h, radius, 0x55000000u);
    if (glow) {
        Ui_DrawRoundRect(x - 2.0f, y - 2.0f, w + 4.0f, h + 4.0f, radius + 2.0f, (borderCol & 0x00FFFFFFu) | 0x44000000u);
    }
    Ui_DrawRoundRect(x, y, w, h, radius, borderCol);
    Ui_DrawRoundRect(x + 1.5f, y + 1.5f, w - 3.0f, h - 3.0f, (radius > 1.5f) ? (radius - 1.5f) : 0.0f, fillCol);
}

VOID Ui_DrawIcon(UINT iconId, float x, float y, float size, DWORD color) {
    UINT col = iconId % 10u;
    UINT row = iconId / 10u;
    float u0 = ((float)(col * 48u) + 0.5f) / (float)UI_ATLAS_W;
    float v0 = ((float)(256u + row * 48u) + 0.5f) / (float)UI_ATLAS_H;
    float u1 = ((float)((col + 1u) * 48u) - 0.5f) / (float)UI_ATLAS_W;
    float v1 = ((float)(256u + (row + 1u) * 48u) - 0.5f) / (float)UI_ATLAS_H;
    push_quad_grad(x, y, size, size, u0, v0, u1, v1, color, color, TRUE);
}

VOID Ui_DrawXboxBtn(float x, float y, float size, const char* label, DWORD fillCol) {
    float tScale = size / 24.0f;
    Ui_DrawIcon(UI_ICON_CIRCLE, x, y, size, fillCol);
    Ui_DrawTextCenter(x + size * 0.5f, y + size * 0.14f, tScale, 0xFFFFFFFFu, label);
}

/* Decode ASCII + UTF-8 Spanish accents into glyph index 0..127 */
static UINT decode_glyph(const unsigned char** pp) {
    unsigned char c = **pp;
    (*pp)++;
    if (c >= 0x20u && c <= 0x7Eu) {
        return (UINT)(c - 0x20u);
    }
    if (c == 0xC3u && **pp != 0u) {
        unsigned char c2 = **pp;
        (*pp)++;
        switch (c2) {
            case 0xA1u: return 95u;  /* á */
            case 0xA9u: return 96u;  /* é */
            case 0xADu: return 97u;  /* í */
            case 0xB3u: return 98u;  /* ó */
            case 0xBAu: return 99u;  /* ú */
            case 0xB1u: return 100u; /* ñ */
            case 0x81u: return 101u; /* Á */
            case 0x89u: return 102u; /* É */
            case 0x8Du: return 103u; /* Í */
            case 0x93u: return 104u; /* Ó */
            case 0x9Au: return 105u; /* Ú */
            case 0x91u: return 106u; /* Ñ */
            default:    return 31u;  /* '?' */
        }
    }
    if (c == 0xC2u && **pp != 0u) {
        unsigned char c2 = **pp;
        (*pp)++;
        if (c2 == 0xBFu) return 107u; /* ¿ */
        if (c2 == 0xA1u) return 108u; /* ¡ */
        if (c2 == 0xB0u) return 109u; /* ° */
        return 0u;
    }
    if (c == 0xE2u && (*pp)[0] == 0x80u && (*pp)[1] == 0xA2u) {
        (*pp) += 2;
        return 110u; /* • */
    }
    if (c == 0xE2u && (*pp)[0] == 0x86u && (*pp)[1] == 0x94u) {
        (*pp) += 2;
        return 111u; /* ↔ */
    }
    return 0u;
}

float Ui_MeasureText(float scale, const char* text) {
    const unsigned char* p = (const unsigned char*)text;
    float w = 0.0f;
    if (text == NULL) return 0.0f;
    while (*p != 0u) {
        if (*p == '\n') break;
        w += (float)g_glyphAdvance[decode_glyph(&p)] * scale;
    }
    return w;
}

VOID Ui_DrawText(float x, float y, float scale, DWORD color, const char* text) {
    const unsigned char* p = (const unsigned char*)text;
    float cx = x;
    float cell = 32.0f * scale;
    float ox = 2.0f * scale;
    float oy = 4.0f * scale;

    if (text == NULL) return;
    while (*p != 0u) {
        UINT idx;
        if (*p == '\n') {
            p++;
            cx = x;
            y += 24.0f * scale;
            continue;
        }
        idx = decode_glyph(&p);
        if (idx != 0u && idx < 128u) {
            UINT col = idx & 15u;
            UINT row = idx >> 4;
            float u0 = ((float)(col * 32u) + 0.25f) / (float)UI_ATLAS_W;
            float v0 = ((float)(row * 32u) + 0.25f) / (float)UI_ATLAS_H;
            float u1 = ((float)((col + 1u) * 32u) - 0.25f) / (float)UI_ATLAS_W;
            float v1 = ((float)((row + 1u) * 32u) - 0.25f) / (float)UI_ATLAS_H;
            push_quad_grad(cx - ox, y - oy, cell, cell, u0, v0, u1, v1, color, color, TRUE);
        }
        cx += (float)g_glyphAdvance[idx] * scale;
    }
}

VOID Ui_DrawTextF(float x, float y, float scale, DWORD color, const char* fmt, ...) {
    char buf[256];
    va_list args;
    va_start(args, fmt);
    _vsnprintf_s(buf, sizeof(buf), _TRUNCATE, fmt, args);
    va_end(args);
    Ui_DrawText(x, y, scale, color, buf);
}

VOID Ui_DrawTextCenter(float cx, float y, float scale, DWORD color, const char* text) {
    float w = Ui_MeasureText(scale, text);
    Ui_DrawText(cx - w * 0.5f, y, scale, color, text);
}
