// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Direct3D 9 de mentira: pinta de verdad, en memoria, los triangulos que manda
// XboxClassicRenderer. Asi las pantallas del Manager se ven y se comprueban en el PC con el
// mismo codigo que en la consola.
#include <windows.h>
#include <vector>
#include <string.h>

typedef DWORD D3DCOLOR;
#define D3DCOLOR_ARGB(a, r, g, b) ((D3DCOLOR)((((a) & 0xff) << 24) | (((r) & 0xff) << 16) | (((g) & 0xff) << 8) | ((b) & 0xff)))
enum { D3D_SDK_VERSION = 0, D3DFMT_A8R8G8B8, D3DFMT_LIN_A8R8G8B8, D3DPOOL_DEFAULT, D3DMULTISAMPLE_NONE, D3DSWAPEFFECT_DISCARD,
       D3DPRESENT_INTERVAL_ONE, D3DDEVTYPE_HAL, D3DCLEAR_TARGET, D3DRS_CULLMODE, D3DCULL_NONE, D3DRS_HALFPIXELOFFSET, D3DRS_ALPHABLENDENABLE, D3DRS_SRCBLEND,
       D3DRS_DESTBLEND, D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ZFUNC, D3DBLEND_SRCALPHA, D3DBLEND_INVSRCALPHA, D3DBLEND_ONE, D3DZB_TRUE, D3DZB_FALSE,
       D3DCMP_LESSEQUAL, D3DSAMP_MINFILTER, D3DSAMP_MAGFILTER, D3DSAMP_ADDRESSU, D3DSAMP_ADDRESSV, D3DTEXF_POINT, D3DTEXF_LINEAR, D3DTADDRESS_CLAMP,
       D3DPT_TRIANGLELIST, D3DPT_TRIANGLESTRIP, D3DPT_TRIANGLEFAN, D3DPT_LINELIST, D3DPT_LINESTRIP, D3DPT_QUADLIST,
       D3DDECLTYPE_FLOAT4, D3DDECLTYPE_FLOAT2, D3DDECLTYPE_D3DCOLOR, D3DDECLTYPE_UNUSED, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, D3DDECLUSAGE_COLOR, D3DDECLUSAGE_TEXCOORD };
typedef int D3DPRIMITIVETYPE;
struct D3DVERTEXELEMENT9 { int a, b, c, d, e, f; };
#define D3DDECL_END() { 0xFF, 0, D3DDECLTYPE_UNUSED, 0, 0, 0 }
struct D3DLOCKED_RECT { int Pitch; void* pBits; };
struct D3DPRESENT_PARAMETERS { UINT BackBufferWidth, BackBufferHeight; int BackBufferFormat; UINT BackBufferCount; int MultiSampleType, SwapEffect; void* hDeviceWindow; int Windowed, EnableAutoDepthStencil, PresentationInterval; };

extern int g_fakeTextures;      // texturas vivas
extern size_t g_fakeTextureBytes;
extern bool g_fakeFailTextures;
extern int g_fakeResetFails;
extern bool g_fakeRaster;      // false: no pinta, solo cuenta texturas (mucho mas rapido)
struct FakeObject { virtual ~FakeObject() {} void Release() { delete this; } };
struct IDirect3DVertexDeclaration9 : FakeObject {};
struct IDirect3DVertexShader9 : FakeObject {};
struct IDirect3DPixelShader9 : FakeObject {};
struct IDirect3DTexture9 : FakeObject {
    int w, h; std::vector<DWORD> px;
    IDirect3DTexture9(int W, int H) : w(W), h(H), px(W * H) { ++g_fakeTextures; g_fakeTextureBytes += px.size() * 4u; }
    ~IDirect3DTexture9() { --g_fakeTextures; g_fakeTextureBytes -= px.size() * 4u; }
    HRESULT LockRect(int, D3DLOCKED_RECT* r, void*, int) { r->Pitch = w * 4; r->pBits = &px[0]; return 0; }
    void UnlockRect(int) {}
};
struct IDirect3DDevice9 : FakeObject {
    int w, h; std::vector<DWORD> fb;
    IDirect3DTexture9* tex; bool point, additive; float mvp[16];
    static IDirect3DDevice9*& Last() { static IDirect3DDevice9* d = 0; return d; }
    IDirect3DDevice9(int W, int H) : w(W), h(H), fb(W * H), tex(0), point(false), additive(false) { memset(mvp, 0, sizeof(mvp)); mvp[0] = 2.0f / W; mvp[5] = -2.0f / H; mvp[10] = mvp[13] = mvp[15] = 1; mvp[12] = -1; Last() = this; }
    ~IDirect3DDevice9() { if (Last() == this) Last() = 0; }
    // Como en la consola, texturas y sombreadores siguen valiendo. g_fakeResetFails: cuantos fallan.
    HRESULT Reset(D3DPRESENT_PARAMETERS* p) {
        if (g_fakeResetFails > 0) { --g_fakeResetFails; return E_OUTOFMEMORY; }
        w = p->BackBufferWidth; h = p->BackBufferHeight; fb.assign(w * h, 0); tex = 0; point = additive = false; return 0;
    }
    void BlockUntilIdle() {} void BeginScene() {} void EndScene() {} void Present(void*, void*, void*, void*) {}
    void Clear(int, void*, int, D3DCOLOR c, float, int) { for (size_t i = 0; i < fb.size(); ++i) fb[i] = c | 0xFF000000u; }
    template <class T> HRESULT CreatePixelShader(const T*, IDirect3DPixelShader9** o) { *o = new IDirect3DPixelShader9; return 0; }
    template <class T> HRESULT CreateVertexShader(const T*, IDirect3DVertexShader9** o) { *o = new IDirect3DVertexShader9; return 0; }
    HRESULT CreateVertexDeclaration(const D3DVERTEXELEMENT9*, IDirect3DVertexDeclaration9** o) { *o = new IDirect3DVertexDeclaration9; return 0; }
    HRESULT CreateTexture(UINT W, UINT H, int, int, int, int, IDirect3DTexture9** o, void*) { if (g_fakeFailTextures) { *o = 0; return E_FAIL; } *o = new IDirect3DTexture9(W, H); return 0; }
    void SetPixelShader(IDirect3DPixelShader9*) {} void SetVertexShader(IDirect3DVertexShader9*) {} void SetVertexDeclaration(IDirect3DVertexDeclaration9*) {}
    void SetVertexShaderConstantF(int, const float* m, int) { memcpy(mvp, m, sizeof(mvp)); }
    void SetTexture(int, IDirect3DTexture9* t) { tex = t; }
    void SetSamplerState(int, int s, int v) { if (s == D3DSAMP_MAGFILTER) point = v == D3DTEXF_POINT; }
    void SetRenderState(int s, int v) { if (s == D3DRS_DESTBLEND) additive = v == D3DBLEND_ONE; }
    struct V { float x, y, z, q; D3DCOLOR c; float u, v; };
    void DrawPrimitiveUP(int type, int count, const void* data, int stride) {
        if (!g_fakeRaster) return;
        const bool t = stride > 20;
        if (type == D3DPT_QUADLIST) { for (int i = 0; i < count; ++i) DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, (const char*)data + i * 4 * stride, stride); return; }
        for (int i = 0; i < count; ++i) {
            V v[3]; bool behind = false; const int n = (type == D3DPT_LINELIST || type == D3DPT_LINESTRIP) ? 2 : 3;
            for (int k = 0; k < n; ++k) {
                const int at = type == D3DPT_TRIANGLELIST ? i * 3 + k : type == D3DPT_LINELIST ? i * 2 + k : type == D3DPT_TRIANGLEFAN ? (k ? i + k : 0) : i + k;
                memset(&v[k], 0, sizeof(V)); memcpy(&v[k], (const char*)data + at * stride, stride < (int)sizeof(V) ? stride : sizeof(V));
                // Al pixel. Se redondea a 1/64: en 2D devuelve las coordenadas que pidio el renderer.
                const float X = v[k].x, Y = v[k].y, Z = v[k].z, cw = mvp[3] * X + mvp[7] * Y + mvp[11] * Z + mvp[15];
                if (cw < 0.01f) { behind = true; break; }
                v[k].x = Snap(((mvp[0] * X + mvp[4] * Y + mvp[8] * Z + mvp[12]) / cw * 0.5f + 0.5f) * w);
                v[k].y = Snap((0.5f - (mvp[1] * X + mvp[5] * Y + mvp[9] * Z + mvp[13]) / cw * 0.5f) * h);
            }
            if (behind) continue;
            if (n == 2) Line(v[0], v[1]); else Tri(v[0], v[1], v[2], t);
        }
    }
    static float Snap(float a) { return floorf(a * 64.0f + 0.5f) / 64.0f; }
    static float F(float a) { return a < 0 ? 0 : a > 255 ? 255 : a; }
    void Put(int x, int y, float a, float r, float g, float b) {
        if (x < 0 || y < 0 || x >= w || y >= h || a <= 0) return;
        DWORD& d = fb[y * w + x]; const float k = a / 255.0f, i = additive ? 1.0f : 1.0f - k;
        const float R = F(((d >> 16) & 255) * i + r * k), G = F(((d >> 8) & 255) * i + g * k), B = F((d & 255) * i + b * k);
        d = 0xFF000000u | ((DWORD)(R + .5f) << 16) | ((DWORD)(G + .5f) << 8) | (DWORD)(B + .5f);
    }
    void Line(const V& a, const V& b) {
        const float dx = b.x - a.x, dy = b.y - a.y; const float L = fabsf(dx) > fabsf(dy) ? fabsf(dx) : fabsf(dy); const int n = (int)L + 1;
        for (int i = 0; i <= n; ++i) { const float t = (float)i / n; float c[4]; for (int k = 0; k < 4; ++k) c[k] = ((a.c >> (24 - 8 * k)) & 255) * (1 - t) + ((b.c >> (24 - 8 * k)) & 255) * t; Put((int)floorf(a.x + dx * t), (int)floorf(a.y + dy * t), c[0], c[1], c[2], c[3]); }
    }
    static bool TopLeft(float dx, float dy) { return dy < 0 || (dy == 0 && dx > 0); }
    void Tri(V a, V b, V c, bool textured) {
        float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
        if (area == 0) return; if (area < 0) { V t = b; b = c; c = t; area = -area; }
        float x0 = a.x, x1 = a.x, y0 = a.y, y1 = a.y; const V* p[3] = { &a, &b, &c };
        for (int i = 1; i < 3; ++i) { if (p[i]->x < x0) x0 = p[i]->x; if (p[i]->x > x1) x1 = p[i]->x; if (p[i]->y < y0) y0 = p[i]->y; if (p[i]->y > y1) y1 = p[i]->y; }
        if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > w) x1 = (float)w; if (y1 > h) y1 = (float)h;
        for (int y = (int)y0; y < (int)ceilf(y1); ++y) for (int x = (int)x0; x < (int)ceilf(x1); ++x) {
            const float X = x + .5f, Y = y + .5f;     // centro del pixel
            const float e0 = (c.x - b.x) * (Y - b.y) - (c.y - b.y) * (X - b.x), e1 = (a.x - c.x) * (Y - c.y) - (a.y - c.y) * (X - c.x), e2 = (b.x - a.x) * (Y - a.y) - (b.y - a.y) * (X - a.x);
            if (e0 < 0 || e1 < 0 || e2 < 0) continue;
            if ((e0 == 0 && !TopLeft(c.x - b.x, c.y - b.y)) || (e1 == 0 && !TopLeft(a.x - c.x, a.y - c.y)) || (e2 == 0 && !TopLeft(b.x - a.x, b.y - a.y))) continue;
            const float i0 = e0 / area, i1 = e1 / area, i2 = e2 / area; float q[4];
            for (int k = 0; k < 4; ++k) { const int s = 24 - 8 * k; q[k] = ((a.c >> s) & 255) * i0 + ((b.c >> s) & 255) * i1 + ((c.c >> s) & 255) * i2; }
            if (textured && tex) { float s[4]; Sample((a.u * i0 + b.u * i1 + c.u * i2) * tex->w, (a.v * i0 + b.v * i1 + c.v * i2) * tex->h, s); for (int k = 0; k < 4; ++k) q[k] = q[k] * s[k] / 255.0f; }
            Put(x, y, q[0], q[1], q[2], q[3]);
        }
    }
    DWORD At(int x, int y) const { x = x < 0 ? 0 : x >= tex->w ? tex->w - 1 : x; y = y < 0 ? 0 : y >= tex->h ? tex->h - 1 : y; return tex->px[y * tex->w + x]; }
    void Sample(float u, float v, float out[4]) const {
        if (point) { const DWORD d = At((int)floorf(u), (int)floorf(v)); for (int k = 0; k < 4; ++k) out[k] = (float)((d >> (24 - 8 * k)) & 255); return; }
        u -= .5f; v -= .5f; const int x = (int)floorf(u), y = (int)floorf(v); const float fx = u - x, fy = v - y;
        const DWORD d[4] = { At(x, y), At(x + 1, y), At(x, y + 1), At(x + 1, y + 1) }; const float k4[4] = { (1 - fx) * (1 - fy), fx * (1 - fy), (1 - fx) * fy, fx * fy };
        for (int k = 0; k < 4; ++k) { out[k] = 0; for (int j = 0; j < 4; ++j) out[k] += ((d[j] >> (24 - 8 * k)) & 255) * k4[j]; }
    }
};
struct IDirect3D9 : FakeObject {
    HRESULT CreateDevice(int, int, void*, int, D3DPRESENT_PARAMETERS* p, IDirect3DDevice9** o) { *o = new IDirect3DDevice9(p->BackBufferWidth, p->BackBufferHeight); return 0; }
};
inline IDirect3D9* Direct3DCreate9(int) { return new IDirect3D9; }
