// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <stdint.h>

// Unicos ordinales de xam.xex que GuidePanel puede enganchar en la IAT de
// hud.xex. La IAT de hud.xex debe quedar virgen para 855/857/858/867/863/802/421:
// Nova/Aurora/FSD/Stealth la recorren para encadenar sus propios hooks.
static const uint32_t kGuideHudIatOrdinals[] = { 714u, 745u };
static const uint32_t kGuideHudIatOrdinalCount =
    static_cast<uint32_t>(sizeof(kGuideHudIatOrdinals) / sizeof(kGuideHudIatOrdinals[0]));

// xam.xex@855 XuiSceneCreate se encadena con su propio trampolin, nunca via IAT
// de hud.xex. Se instala despues de que el arranque haya asentado.
static const uint32_t GUIDE_SCENE_CREATE_ORDINAL = 855u;
static const uint32_t GUIDE_TRAMPOLINE_SETTLE_MS = 20000u;

static inline bool GuideHookPolicy_IsHudIatOrdinal(uint32_t ordinal) {
    return ordinal == 714u || ordinal == 745u;
}

// ---------------------------------------------------------------------------
// #66: xam.xex@855 (XuiSceneCreate) es un export global. Lo llaman Aurora,
// vk.xex (teclado en pantalla), hud.xex (Guide) y otros. Recorrer y pedir
// XM_GET_SOURCE_TEXT a controles de una escena ajena que aun no termino de
// inicializarse hace que vk.xex lea 0x614 y la consola se cuelgue. Solo se
// recorren escenas de la Guide (hud.xex). Fail-closed: si no se puede
// demostrar que la escena es de la Guide, no se toca.
// ---------------------------------------------------------------------------
enum GuideSceneCaller {
    GUIDE_SCENE_CALLER_UNKNOWN = 0, // no se pudo resolver (p. ej. otro plugin encadenado delante)
    GUIDE_SCENE_CALLER_HUD     = 1, // direccion de retorno dentro de hud.xex
    GUIDE_SCENE_CALLER_DENY    = 2  // dentro de vk.xex u otro modulo de sistema conocido
};

static inline wchar_t GuideScene_LowerW(wchar_t c) {
    return (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c + (L'a' - L'A')) : c;
}

static inline bool GuideScene_ContainsNoCaseW(const wchar_t* hay, const wchar_t* needle, uint32_t maxScan) {
    if (!hay || !needle || !needle[0]) return false;
    for (uint32_t i = 0; hay[i] != 0 && i < maxScan; ++i) {
        uint32_t k = 0;
        while (needle[k] != 0 && hay[i + k] != 0 &&
               GuideScene_LowerW(hay[i + k]) == GuideScene_LowerW(needle[k])) {
            ++k;
        }
        if (needle[k] == 0) return true;
    }
    return false;
}

// Rutas XUI de recursos de hud.xex: "section://XXXXXXXX,hud#..." o "...hud.xex...".
static inline bool GuideScene_PathIsHud(const wchar_t* path) {
    return GuideScene_ContainsNoCaseW(path, L",hud#", 260u) ||
           GuideScene_ContainsNoCaseW(path, L"hud.xex", 260u);
}

// Rutas que nunca se tocan aunque otra regla diga que si.
static inline bool GuideScene_PathIsDenied(const wchar_t* path) {
    return GuideScene_ContainsNoCaseW(path, L",vk#", 260u) ||
           GuideScene_ContainsNoCaseW(path, L"vk.xex", 260u);
}

// processType: KeGetCurrentProcessType() (1 = titulo). cloudMode: E2/safe.
static inline bool GuideScene_ShouldWalk(GuideSceneCaller caller,
                                         const wchar_t* basePath,
                                         const wchar_t* scenePath,
                                         bool enabled,
                                         bool cloudMode,
                                         uint32_t processType) {
    if (!enabled || cloudMode || processType == 1u) return false;
    if (caller == GUIDE_SCENE_CALLER_DENY) return false;
    if (GuideScene_PathIsDenied(basePath) || GuideScene_PathIsDenied(scenePath)) return false;
    if (caller == GUIDE_SCENE_CALLER_HUD) return true;
    return GuideScene_PathIsHud(basePath) || GuideScene_PathIsHud(scenePath);
}
