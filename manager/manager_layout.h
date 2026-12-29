// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// AnyLink 360 Manager: matematicas puras de video/layout/texto para Xbox 360.
// Probado en host con la matriz SD/HD 4:3/16:9 y modos extremos (0x0, t240).
// Sin dependencias de D3D9 ni de XTL para poder ejecutar pruebas unitarias.

struct ManagerVideoModeIn {
    unsigned int width;
    unsigned int height;
    bool wideScreen;
};

// Ajustes de imagen que elige el usuario (screen_aspect y text_size de config.ini).
enum ManagerAspectPref { MANAGER_ASPECT_AUTO = 0, MANAGER_ASPECT_4X3, MANAGER_ASPECT_16X9, MANAGER_ASPECT_COUNT };

// Rejilla del texto. En la via de siempre (HD 16:9) la letra mide 8 x 8 por la escala. Con
// smooth el paso es un numero entero de pixeles de la pantalla, nunca menos de 8, para que
// no se pierdan columnas; con compact la letra es ademas mas alta que ancha.
struct ManagerTextGrid {
    float floorScale;       // escala minima
    float pixelX;           // pixeles reales por unidad horizontal del lienzo
    bool  smooth;
    bool  compact;
};

// width y height son el lienzo en el que se dibuja, de pixeles cuadrados. realWidth y
// realHeight, el backbuffer: a 640x480 panoramico el lienzo mide 853x480.
struct ManagerLayoutInfo {
    int width;
    int height;
    int realWidth;
    int realHeight;
    bool compact;           // una columna y letra grande: SD, 4:3 o texto grande
    float bodyScale;        // texto normal de la maqueta compacta
    ManagerTextGrid text;
    float aspect;
    bool is4x3;
    float scaleX;
    float scaleY;
    float uiScale;
    float textScaleFloor;
    float safeMarginX;
    float safeMarginY;
};

struct ManagerHubBars {
    float top;
    float height;
    float gap;
};

// Filas del menu principal: el alto se reparte entre las entradas para no invadir
// la capsula de estado (badgeY) ni el pie, incluso con 10 en 640x480.
static inline ManagerHubBars Manager_HubBars(float safeT, float safeH, float u, float badgeY, int count, bool advanced) {
    ManagerHubBars b;
    b.top = safeT + safeH * ((count > 6) ? 0.15f : (advanced ? 0.18f : 0.205f));
    b.gap = safeH * ((count > 6) ? 0.013f : (advanced ? 0.019f : 0.024f));
    b.height = (badgeY - 8.0f * u - b.top - b.gap * static_cast<float>(count - 1)) / static_cast<float>(count);
    const float maxH = safeH * (count > 6 ? 0.088f : (advanced ? 0.079f : 0.094f));
    if (b.height > maxH) b.height = maxH;
    if (b.height < 20.0f * u) b.height = 20.0f * u;
    return b;
}

struct ManagerTextFitResult {
    bool canDraw;
    bool truncated;
    float scale;
    int maxChars;
};

static inline bool Manager_FiniteF(float v) {
    return (v == v) && ((v - v) == 0.0f);
}

static inline int Manager_AlignDim8(int v) {
    if (v <= 0) return 0;
    const int a = v & ~7;
    return (a > 0) ? a : 0;
}

static inline bool Manager_ValidCurrentMode(unsigned int w, unsigned int h) {
    return (w >= 640u && w <= 1920u && h >= 480u && h <= 1080u);
}

// Escalera segura: modo actual saneado/alineado -> 1280x720 -> 640x480.
// Devuelve 1..3 candidatos unicos; nunca devuelve 0 ni dimensiones negativas.
static inline int Manager_BuildBackbufferCandidates(const ManagerVideoModeIn& vm, int out[3][2]) {
    int n = 0;
    if (Manager_ValidCurrentMode(vm.width, vm.height)) {
        int w = Manager_AlignDim8(static_cast<int>(vm.width));
        int h = Manager_AlignDim8(static_cast<int>(vm.height));
        if (w < 640) w = 640;
        if (w > 1920) w = 1920;
        if (h < 480) h = 480;
        if (h > 1080) h = 1080;
        if (w > 0 && h > 0) {
            out[n][0] = w;
            out[n][1] = h;
            ++n;
        }
    }
    bool has720 = false;
    for (int i = 0; i < n; ++i) {
        if (out[i][0] == 1280 && out[i][1] == 720) has720 = true;
    }
    if (!has720 && n < 3) {
        out[n][0] = 1280;
        out[n][1] = 720;
        ++n;
    }
    bool has480 = false;
    for (int i = 0; i < n; ++i) {
        if (out[i][0] == 640 && out[i][1] == 480) has480 = true;
    }
    if (!has480 && n < 3) {
        out[n][0] = 640;
        out[n][1] = 480;
        ++n;
    }
    if (n == 0) {
        out[0][0] = 1280;
        out[0][1] = 720;
        n = 1;
    }
    return n;
}

static inline ManagerLayoutInfo Manager_ComputeLayout(int w, int h, bool wideScreen,
                                                     int aspectPref = MANAGER_ASPECT_AUTO, bool largeText = false) {
    ManagerLayoutInfo info;
    bool valid = (w >= 320 && w <= 1920 && h >= 240 && h <= 1080);
    if (!valid) {
        w = 1280;
        h = 720;
        wideScreen = true; // fallback 16:9 seguro si XGetVideoMode devolvio basura
    }
    if (aspectPref == MANAGER_ASPECT_4X3) wideScreen = false;
    else if (aspectPref == MANAGER_ASPECT_16X9) wideScreen = true;
    info.realWidth = w;
    info.realHeight = h;
    // La forma de la imagen la dice el modo de video, no ancho/alto: 640x480 y 720x576
    // tambien pueden ser panoramicos, con pixeles que no son cuadrados.
    const bool square = wideScreen && h > 576 && w * 2 >= h * 3;
    if (!square) {
        const int v = wideScreen ? (h * 16 + 4) / 9 : (h * 4 + 1) / 3;
        const int diff = v > w ? v - w : w - v;
        if (diff * 100 > w) w = v;
    }
    info.width = w;
    info.height = h;
    info.aspect = static_cast<float>(w) / static_cast<float>(h);
    if (!Manager_FiniteF(info.aspect) || info.aspect <= 0.01f) info.aspect = 16.0f / 9.0f;
    info.is4x3 = !wideScreen;
    info.compact = !wideScreen || h <= 576 || largeText;
    info.scaleX = static_cast<float>(w) / 1280.0f;
    info.scaleY = static_cast<float>(h) / 720.0f;
    if (!Manager_FiniteF(info.scaleX) || info.scaleX <= 0.0f) info.scaleX = 1.0f;
    if (!Manager_FiniteF(info.scaleY) || info.scaleY <= 0.0f) info.scaleY = 1.0f;
    info.uiScale = (info.compact || info.scaleY < info.scaleX) ? info.scaleY : info.scaleX;
    if (!Manager_FiniteF(info.uiScale) || info.uiScale <= 0.01f) info.uiScale = 1.0f;
    info.textScaleFloor = 0.9f;
    info.bodyScale = 1.6f * info.uiScale;
    if (info.compact) {
        const float lines = static_cast<float>(h) / 480.0f;
        info.bodyScale = 1.25f * (0.55f + 0.45f * lines) * (largeText ? 1.2f : 1.0f);
        if (wideScreen && h > 576) info.bodyScale = 2.2f * info.uiScale;    // texto grande en HD
        info.textScaleFloor = info.bodyScale * 0.8f;
        if (info.textScaleFloor < 1.0f) info.textScaleFloor = 1.0f;
    }
    info.text.floorScale = info.textScaleFloor;
    info.text.pixelX = static_cast<float>(info.realWidth) / static_cast<float>(w);
    info.text.smooth = info.compact || info.realWidth != w;
    info.text.compact = info.compact;
    info.safeMarginX = static_cast<float>(w) * 0.05f;
    info.safeMarginY = static_cast<float>(h) * 0.05f;
    if (!Manager_FiniteF(info.safeMarginX) || info.safeMarginX < 1.0f) info.safeMarginX = 1.0f;
    if (!Manager_FiniteF(info.safeMarginY) || info.safeMarginY < 1.0f) info.safeMarginY = 1.0f;
    return info;
}

static inline float Manager_ClampScale(float scale, float floorVal) {
    if (!Manager_FiniteF(floorVal) || floorVal <= 0.05f) floorVal = 1.0f;
    if (floorVal > 8.0f) floorVal = 8.0f;
    if (!Manager_FiniteF(scale) || !(scale >= floorVal)) scale = floorVal;
    if (scale > 8.0f) scale = 8.0f;
    return scale;
}

static const int kManagerMinGlyphW = 8;         // pixeles reales
static const float kManagerMinGlyphH = 12.8f;

// Ancho de cada letra, separacion incluida, en unidades del lienzo.
static inline float Manager_TextAdvance(float scale, const ManagerTextGrid& g) {
    scale = Manager_ClampScale(scale, g.floorScale);
    if (!g.smooth) return 8.0f * scale;
    int px = static_cast<int>(8.0f * scale * g.pixelX + 0.5f);
    if (px < kManagerMinGlyphW) px = kManagerMinGlyphW;
    return static_cast<float>(px) / g.pixelX;
}

static inline float Manager_TextHeight(float scale, const ManagerTextGrid& g) {
    scale = Manager_ClampScale(scale, g.floorScale);
    if (!g.compact) return 8.0f * scale;
    const float h = 10.4f * scale;
    return h < kManagerMinGlyphH ? kManagerMinGlyphH : h;
}

// Lo que ocupa una letra china, en medias celdas (text_cells.h).
static inline int Manager_WideHalves(const ManagerTextGrid& g) { return g.compact ? 4 : 3; }

// cells: una por letra latina.
static inline float Manager_MeasureTextWidth(float cells, float scale, const ManagerTextGrid& g) {
    return cells <= 0.0f ? 0.0f : cells * Manager_TextAdvance(scale, g);
}

static inline ManagerTextFitResult Manager_ComputeTextFit(float cells, float maxWidthPx, float maxScale,
                                                          float minScale, const ManagerTextGrid& g) {
    ManagerTextFitResult r;
    r.canDraw = false;
    r.truncated = false;
    r.scale = 1.0f;
    r.maxChars = 0;
    if (!(cells > 0.0f)) return r;
    if (!Manager_FiniteF(maxWidthPx) || !(maxWidthPx > 0.0f)) return r;
    float floorVal = g.floorScale;
    if (!Manager_FiniteF(floorVal) || floorVal <= 0.05f) floorVal = 1.0f;
    if (floorVal > 8.0f) floorVal = 8.0f;
    const float mn = Manager_ClampScale(minScale, floorVal);
    float mx = Manager_FiniteF(maxScale) ? maxScale : mn;
    if (mx > 8.0f) mx = 8.0f;
    if (mx < mn) mx = mn;
    float chosen = maxWidthPx / (cells * 8.0f);
    if (g.smooth) {
        // El mayor paso entero que cabe. El margen absorbe el redondeo del que mide antes.
        const float px = static_cast<float>(static_cast<int>(maxWidthPx * g.pixelX / cells + 0.05f));
        chosen = Manager_TextAdvance(mx, g) * cells <= maxWidthPx + 0.05f * cells
                 ? mx : px / (8.0f * g.pixelX);
        if (px < static_cast<float>(kManagerMinGlyphW)) chosen = 0.0f;
    }
    if (!Manager_FiniteF(chosen)) return r;
    if (chosen > mx) chosen = mx;
    r.canDraw = true;
    if (!(chosen >= mn) && !(g.smooth && chosen > 0.0f &&
                             Manager_TextAdvance(chosen, g) >= Manager_TextAdvance(mn, g) - 0.001f)) {
        // No cabe ni al minimo legible: se dibuja truncado con "..." al minimo.
        r.truncated = true;
        r.scale = mn;
        int maxChars = static_cast<int>(maxWidthPx / Manager_TextAdvance(mn, g) + (g.smooth ? 0.01f : 0.0f));
        if (maxChars < 1) r.canDraw = false;
        if (maxChars > 250) maxChars = 250;
        r.maxChars = maxChars;
        return r;
    }
    r.scale = chosen;
    r.maxChars = static_cast<int>(cells + 0.5f);
    return r;
}
