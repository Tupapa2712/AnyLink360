// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Utilidades de las pruebas que pintan pantallas del Manager en el PC.
#include "renderer.h"
#include <stdarg.h>
#include <stdio.h>
XVIDEO_MODE g_fakeVideo = { 1280, 720, TRUE };
int g_fakeTextures = 0;
size_t g_fakeTextureBytes = 0;
bool g_fakeFailTextures = false;
bool g_fakeRaster = true;
int g_fakeResetFails = 0;
void ManagerLog(const char*, ...) {}
static bool ShotInit(XboxClassicRenderer& r, int w, int h) {
    r.Shutdown();
    g_fakeVideo.dwDisplayWidth = w; g_fakeVideo.dwDisplayHeight = h; g_fakeVideo.fIsWideScreen = h != 480;
    return r.Initialize();
}
static bool ShotSave(const char* path) {
    const IDirect3DDevice9* d = IDirect3DDevice9::Last();
    FILE* f = d ? fopen(path, "wb") : NULL;
    if (!f) return false;
    BITMAPFILEHEADER h = { 0x4D42, static_cast<DWORD>(54 + d->w * d->h * 4), 0, 0, 54 };
    BITMAPINFOHEADER i = { sizeof(i), d->w, -d->h, 1, 32, BI_RGB, 0, 0, 0, 0, 0 };
    fwrite(&h, sizeof(h), 1, f); fwrite(&i, sizeof(i), 1, f);
    const bool ok = fwrite(&d->fb[0], 4, d->fb.size(), f) == d->fb.size();
    fclose(f);
    return ok;
}
