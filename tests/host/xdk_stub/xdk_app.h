// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Lo que manager_app.cpp e ipc_client.cpp usan del XDK, para compilarlos en el PC (test_manager_screens).
#include <xinput.h>
#include <stdlib.h>
#ifndef XINPUT_GAMEPAD_GUIDE
#define XINPUT_GAMEPAD_GUIDE 0x0400
#endif
#ifndef XINPUT_FLAG_KEYBOARD
#define XINPUT_FLAG_KEYBOARD 1
#endif
#define XUSER_MAX_COUNT_APP 4
#define XNOTIFY_SYSTEM 1
#define XN_SYS_UI 9
#define VKBD_LATIN_FULL 0
#define XLAUNCH_KEYWORD_DEFAULT_APP ""
#define XNET_GET_XNADDR_PENDING 0
#define XNET_GET_XNADDR_NONE 1
typedef OVERLAPPED XOVERLAPPED;
struct XNADDR { IN_ADDR ina; };
enum XUSER_SIGNIN_STATE { eXUserSigninState_NotSignedIn = 0 };
inline HANDLE XNotifyCreateListener(ULONGLONG) { return NULL; }
inline BOOL XNotifyGetNext(HANDLE, DWORD, DWORD*, ULONG_PTR*) { return FALSE; }
inline DWORD XShowKeyboardUI(DWORD, DWORD, const wchar_t*, const wchar_t*, const wchar_t*, wchar_t*, DWORD, XOVERLAPPED*) { return ERROR_ACCESS_DENIED; }
inline void XCancelOverlapped(XOVERLAPPED*) {}
inline DWORD XGetOverlappedExtendedError(XOVERLAPPED*) { return 0; }
inline DWORD XGetOverlappedResult(XOVERLAPPED*, DWORD*, BOOL) { return 0; }
inline bool XHasOverlappedIoCompleted(XOVERLAPPED*) { return true; }
inline void XLaunchNewImage(const char*, DWORD) {}
inline DWORD XNetGetTitleXnAddr(XNADDR* a) { a->ina.s_addr = 0; return XNET_GET_XNADDR_NONE; }
inline XUSER_SIGNIN_STATE XUserGetSigninState(DWORD) { return eXUserSigninState_NotSignedIn; }
#undef DrawText
