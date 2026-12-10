#pragma once

#include <xtl.h>
#include <d3d9.h>

// Log ligero del Manager (arranque, D3D, IPC). Se escribe junto al .xex.
void ManagerLog(const char* fmt, ...);

struct ColorVertex {
    float x, y, z, w;
    D3DCOLOR color;
};

struct TexVertex {
    float x, y, z, w;
    D3DCOLOR color;
    float u, v;
};

enum TextAlign {
    TEXT_ALIGN_LEFT = 0,
    TEXT_ALIGN_CENTER = 1,
    TEXT_ALIGN_RIGHT = 2
};

// Motor gráfico procedural Direct3D 9 a 60 FPS para AnyLink 360 Manager
// Cero dependencias de archivos externos (fuente 8x8 y textura glow generadas en RAM).
class XboxClassicRenderer {
public:
    XboxClassicRenderer();
    ~XboxClassicRenderer();

    bool Initialize();
    void Shutdown();

    void BeginFrame();
    void EndFrame();

    void SetOrtho2D();
    void SetPerspective3D(
        float fovYRad,
        float aspect,
        float nearZ,
        float farZ,
        float eyeX, float eyeY, float eyeZ,
        float lookX, float lookY, float lookZ
    );

    void SetBlendAlpha();
    void SetBlendAdditive();
    void SetDepthTest(bool enable);

    // Primitivas 2D estilo Xbox Clásica
    void DrawRectGrad(float x, float y, float w, float h, D3DCOLOR topCol, D3DCOLOR botCol);
    void DrawRectSolid(float x, float y, float w, float h, D3DCOLOR col);
    void DrawLine2D(float x0, float y0, float x1, float y1, D3DCOLOR c0, D3DCOLOR c1);
    void DrawBeveledPanel(
        float x, float y, float w, float h,
        float cutTL, float cutBR,
        D3DCOLOR fillTop, D3DCOLOR fillBot,
        D3DCOLOR borderCol, D3DCOLOR highlightCol
    );
    void DrawCircleGlow(float cx, float cy, float radius, D3DCOLOR col);
    void DrawCircleSolid(float cx, float cy, float radius, D3DCOLOR innerCol, D3DCOLOR outerCol, int segs);
    // Elipse rellena (innerCol en el centro, outerCol en el borde). Permite
    // dibujar cuerpos de mando y empunaduras con curvas suaves.
    void DrawEllipseSolid(float cx, float cy, float rx, float ry, D3DCOLOR innerCol, D3DCOLOR outerCol, int segs);
    // Triangulo con color interpolado por vertice (para degradados de silueta).
    void DrawTriangleGrad(float x0, float y0, D3DCOLOR c0,
                          float x1, float y1, D3DCOLOR c1,
                          float x2, float y2, D3DCOLOR c2);
    // Textura desde pixeles RGBA (fila superior primero); el renderer la
    // convierte al orden ARGB que usa D3DFMT_LIN_A8R8G8B8.
    IDirect3DTexture9* CreateTextureFromRGBA(int w, int h, const unsigned char* pixels);
    void DrawTexture2D(IDirect3DTexture9* tex, float x, float y, float w, float h, D3DCOLOR tint);
    void ReleaseTexture(IDirect3DTexture9*& tex);
    void DrawButtonPrompt(float x, float y, char btnChar, D3DCOLOR btnCol, const char* label, float uiScale = 1.0f);

    void DrawText(
        float x, float y,
        float scale,
        D3DCOLOR col,
        const char* text,
        TextAlign align = TEXT_ALIGN_LEFT,
        bool dropShadow = true
    );
    void DrawTextTruncated(
        float x, float y,
        float maxWidthPx,
        float scale,
        D3DCOLOR col,
        const char* text,
        TextAlign align = TEXT_ALIGN_LEFT,
        bool dropShadow = true
    );
    // Ajusta la escala para que el texto quepa sin recortar (hasta minScale).
    void DrawTextFit(
        float x, float y,
        float maxWidthPx,
        float maxScale,
        float minScale,
        D3DCOLOR col,
        const char* text,
        TextAlign align = TEXT_ALIGN_LEFT,
        bool dropShadow = true
    );
    // Ajuste por palabras en varias lineas (maxLines). La ultima puede llevar "...".
    void DrawTextWrapped(
        float x, float y,
        float maxWidthPx,
        float scale,
        float lineHeight,
        D3DCOLOR col,
        const char* text,
        int maxLines = 2,
        TextAlign align = TEXT_ALIGN_LEFT,
        bool dropShadow = true
    );
    float MeasureTextWidth(const char* text, float scale) const;

    // Primitivas y objetos 3D wireframe estilo Xbox Clásica
    void DrawLine3D(float x0, float y0, float z0, float x1, float y1, float z1, D3DCOLOR c0, D3DCOLOR c1);
    void DrawWireframeSphereGrid(
        float cx, float cy, float cz,
        float radius,
        float rotY, float rotX,
        D3DCOLOR colMajor, D3DCOLOR colMinor
    );
    void DrawOrbitalRing3D(
        float cx, float cy, float cz,
        float radius, float thickness,
        float rotX, float rotY, float rotZ,
        D3DCOLOR colInner, D3DCOLOR colOuter
    );
    void DrawXboxCenterX3D(float cx, float cy, float cz, float size, float rotY, D3DCOLOR col);
    void DrawBluetoothIcon3D(float cx, float cy, float cz, float size, float rotY, float pulsePhase, bool scanning);
    void DrawAudioVisualizerIcon3D(float cx, float cy, float cz, float size, float rotY, float levelL, float levelR);
    void DrawDiagCubeIcon3D(float cx, float cy, float cz, float size, float rotX, float rotY);
    void DrawSettingsGearIcon3D(float cx, float cy, float cz, float size, float rotZ, float rotY);

    int   GetWidth() const { return m_width; }
    int   GetHeight() const { return m_height; }
    float GetAspect() const { return m_aspect; }
    bool  Is4x3() const { return m_is4x3; }
    float GetScaleX() const { return m_scaleX; }
    float GetScaleY() const { return m_scaleY; }
    float GetUiScale() const { return m_uiScale; }
    float GetSafeMarginX() const { return m_safeMarginX; }
    float GetSafeMarginY() const { return m_safeMarginY; }

private:
    bool CreateShaders();
    bool CreateProceduralTextures();
    void SetColorMode();
    void SetTexMode(IDirect3DTexture9* tex);

    IDirect3DDevice9*       m_device;
    IDirect3DVertexDeclaration9* m_declColor;
    IDirect3DVertexDeclaration9* m_declTex;
    IDirect3DVertexShader9* m_vsColor;
    IDirect3DPixelShader9*  m_psColor;
    IDirect3DVertexShader9* m_vsTex;
    IDirect3DPixelShader9*  m_psTex;
    IDirect3DTexture9*      m_glowTex;
    IDirect3DTexture9*      m_fontTex;

    int   m_width;
    int   m_height;
    float m_aspect;
    bool  m_is4x3;
    float m_scaleX;
    float m_scaleY;
    float m_uiScale;
    float m_textScaleFloor; // escala minima de texto segun resolucion (480i..1080p)
    float m_safeMarginX;
    float m_safeMarginY;
    bool  m_texModeActive;
    IDirect3DTexture9* m_boundTex;
    float m_mvp[16];
};
