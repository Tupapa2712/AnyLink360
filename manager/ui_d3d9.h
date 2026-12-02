#ifndef BT360_UI_D3D9_H
#define BT360_UI_D3D9_H

#include <xtl.h>
#include <stdint.h>

/*
 * Virtual UI coordinate space: 960 x 540.
 * Automatically scales cleanly to 1280x720 (16:9 HD) or 640x480 (4:3 SDTV 480i/480p)
 * with overscan-safe margins and linear-filtered anti-aliased typography + soft vector icons.
 */
#define UI_VIRTUAL_W 960.0f
#define UI_VIRTUAL_H 540.0f

/* Soft anti-aliased icons baked into ui_atlas.h */
#define UI_ICON_CIRCLE      0u
#define UI_ICON_RING        1u
#define UI_ICON_CORNER_TL   2u
#define UI_ICON_GAMEPAD     3u
#define UI_ICON_HEADPHONES  4u
#define UI_ICON_SPEAKER     5u
#define UI_ICON_MUTE        6u
#define UI_ICON_BLUETOOTH   7u
#define UI_ICON_USB         8u
#define UI_ICON_RUMBLE      9u
#define UI_ICON_SLIDERS     10u
#define UI_ICON_SEARCH      11u

#ifdef __cplusplus
extern "C" {
#endif

BOOL  Ui_Init(VOID);
VOID  Ui_Shutdown(VOID);
BOOL  Ui_IsWidescreen(VOID);

VOID  Ui_BeginFrame(DWORD clearColor);
VOID  Ui_EndFrame(VOID);

VOID  Ui_FillRect(float x, float y, float w, float h, DWORD color);
VOID  Ui_FillGradRect(float x, float y, float w, float h, DWORD colTop, DWORD colBot);
VOID  Ui_DrawRoundRect(float x, float y, float w, float h, float radius, DWORD color);
VOID  Ui_DrawCard(float x, float y, float w, float h, float radius, DWORD fillCol, DWORD borderCol, BOOL glow);
VOID  Ui_DrawIcon(UINT iconId, float x, float y, float size, DWORD color);
VOID  Ui_DrawXboxBtn(float x, float y, float size, const char* label, DWORD fillCol);

float Ui_MeasureText(float scale, const char* text);
VOID  Ui_DrawText(float x, float y, float scale, DWORD color, const char* text);
VOID  Ui_DrawTextF(float x, float y, float scale, DWORD color, const char* fmt, ...);
VOID  Ui_DrawTextCenter(float cx, float y, float scale, DWORD color, const char* text);

#ifdef __cplusplus
}
#endif

#endif /* BT360_UI_D3D9_H */
