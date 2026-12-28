// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Pinta el dibujo de un mando con lo que tiene pulsado. Lo usan el probador, el remapeo, el
// asistente y la galeria. Solo hay en memoria el dibujo que se esta viendo (unos 1,4 MB).

#include "pad_art.h"
#include "renderer.h"

struct PadMark {        // control que se le pide al usuario
    int ctl;            // PadArtCtl; -1 ninguno
    int dx, dy;         // hacia donde mover el stick
};

class PadView {
public:
    PadView();
    // Encaja el dibujo en el rectangulo sin deformarlo. En 4:3 a 640x480 los pixeles son
    // cuadrados, asi que no hace falta corregir nada.
    void Draw(XboxClassicRenderer& r, PadArtId id, float x, float y, float w, float h,
              const PadArtState& st, const PadMark* mark, float timeSec);
    void Release(XboxClassicRenderer& r);
    PadArtId Loaded() const { return m_id; }

private:
    bool Load(XboxClassicRenderer& r, PadArtId id);
    void DrawPart(XboxClassicRenderer& r, const PadArtSheet& s, const PadArtPart& p, float ox, float oy,
                  float angle, float fromTop, D3DCOLOR tint) const;

    IDirect3DTexture9* m_base;
    IDirect3DTexture9* m_atlas;
    PadArtId m_id;          // PAD_ART_COUNT = nada cargado
    unsigned int m_failed;  // bit i: ese dibujo no se pudo cargar
    float m_x, m_y, m_k;
};
