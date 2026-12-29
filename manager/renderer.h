// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <xtl.h>
#include <d3d9.h>
#include "manager_layout.h"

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

    // Forma de la imagen y tamano del texto (ManagerAspectPref). No cambian el modo de video.
    void SetScreenPrefs(int aspectPref, bool largeText);
    // Mira si el usuario ha cambiado el modo de video y, si es asi, se adapta. true: cambio.
    bool PollVideoMode();
    // Sin pantalla hasta que PollVideoMode consiga recuperarla.
    bool Lost() const { return m_lost; }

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
    // Trozo de una textura (u0,v0)-(u1,v1) en un cuadrilatero cualquiera. xy: arriba
    // izquierda, arriba derecha, abajo izquierda y abajo derecha.
    void DrawTextureQuad(IDirect3DTexture9* tex, const float xy[8], float u0, float v0, float u1, float v1, D3DCOLOR tint);
    // Sin filtrado: para el QR, que tiene que quedar con bordes duros.
    void DrawTextureSharp(IDirect3DTexture9* tex, float x, float y, float w, float h);
    void ReleaseTexture(IDirect3DTexture9*& tex);
    // Llamadas de dibujo del ultimo fotograma (contador de rendimiento).
    unsigned long GetDrawCalls() const { return m_drawCalls; }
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
    // Ajuste obligatorio para filas de 2 columnas: reduce la escala (sin
    // deformar el glifo) hasta minScale y, si aun no cabe, trunca con "...".
    void DrawTextFitted(
        float x, float y,
        float maxWidthPx,
        float maxScale,
        float minScale,
        D3DCOLOR col,
        const char* text,
        TextAlign align = TEXT_ALIGN_LEFT,
        bool dropShadow = true
    );
    float MeasureTextWidth(const char* text, float scale) const;
    // Alto de la letra: 8 por esta escala. El ancho lo dan TextAdvance y MeasureTextWidth.
    float EffectiveTextScale(float scale) const;
    float TextAdvance(float scale) const;
    // Letras del texto; una china vale 1,5, o 2 en la compacta.
    float TextCells(const char* text) const;
    int   WideHalves() const { return Manager_WideHalves(m_textGrid); }
    ManagerTextFitResult FitText(float cells, float maxWidthPx, float maxScale, float minScale) const;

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

    // Lienzo de pixeles cuadrados: a 640x480 panoramico mide 853x480.
    int   GetWidth() const { return m_width; }
    int   GetHeight() const { return m_height; }
    float GetAspect() const { return m_aspect; }
    bool  Is4x3() const { return m_is4x3; }
    float GetScaleX() const { return m_scaleX; }
    float GetScaleY() const { return m_scaleY; }
    float GetUiScale() const { return m_uiScale; }
    float GetSafeMarginX() const { return m_safeMarginX; }
    float GetSafeMarginY() const { return m_safeMarginY; }
    // SD, 4:3 o texto grande: una sola columna.
    bool  Compact() const { return m_textGrid.compact; }
    float GetBodyScale() const { return m_bodyScale; }
    float GetPixelX() const { return m_textGrid.pixelX; }

private:
    bool CreateShaders();
    bool CreateProceduralTextures();
    void CreateSmoothFont();
    bool CreateCjkFont();
    void ApplyLayout();
    bool ResetDevice(int w, int h);
    void SetDefaultStates();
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
    IDirect3DTexture9*      m_smoothFontTex;    // solo con la rejilla suave
    IDirect3DTexture9*      m_cjkTex;           // se crea con la primera letra china
    bool  m_cjkFailed;

    int   m_width;
    int   m_height;
    float m_aspect;
    bool  m_is4x3;
    float m_scaleX;
    float m_scaleY;
    float m_uiScale;
    ManagerTextGrid m_textGrid;
    float m_bodyScale;
    int   m_realWidth;      // backbuffer
    int   m_realHeight;
    ManagerVideoModeIn m_videoMode;
    int   m_aspectPref;
    bool  m_largeText;
    bool  m_lost;
    float m_safeMarginX;
    float m_safeMarginY;
    bool  m_texModeActive;
    IDirect3DTexture9* m_boundTex;
    IDirect3DTexture9* m_pointTex;
    unsigned long m_drawCalls;
    float m_mvp[16];
};

#ifdef SCREEN_PROBE
// Para las pruebas: cada texto dibujado, en unidades del lienzo. advReal: ancho de una letra en
// pixeles de la pantalla. cut: no cabia y acaba en puntos suspensivos.
struct ScreenTextProbe { float x0, y0, x1, y1, advReal; bool cut; char text[128]; };
extern ScreenTextProbe g_screenText[1024];
extern int g_screenTextCount;
#endif
