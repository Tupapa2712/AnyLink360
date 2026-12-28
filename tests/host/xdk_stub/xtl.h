// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Lo justo del XDK para compilar en el PC renderer.cpp y las pantallas del Manager.
#include <windows.h>
#include <math.h>
#include <stdio.h>
#undef DrawText
struct XVIDEO_MODE { DWORD dwDisplayWidth, dwDisplayHeight; BOOL fIsWideScreen; };
extern XVIDEO_MODE g_fakeVideo;
inline void XGetVideoMode(XVIDEO_MODE* m) { *m = g_fakeVideo; }
#ifdef XDK_APP
#include "xdk_app.h"
#endif
