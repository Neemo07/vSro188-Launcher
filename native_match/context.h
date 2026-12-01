// Native (32-bit) layouts for the byte-exact matching lane.
//
// This header describes Silkroad.exe as it shipped: MSVC 8.0, /O2, x86. The
// offsets come from the instructions that touch the fields, and
// tools/re/verify_match_handlers.py proves every function in
// launcher_handlers.cpp stays byte-identical to the binary. It is deliberately
// separate from Silkroad/Launcher (the x64 reconstruction), whose layout and
// calling conventions differ.
#pragma once

typedef int BOOL;
typedef unsigned int UINT;
typedef unsigned int WPARAM;
typedef unsigned int LPARAM;
typedef long LRESULT;
typedef void* HANDLE;

// Imports are declared here so the translation unit needs no SDK headers; the
// dllimport form produces the same IAT call the launcher makes.
extern "C" __declspec(dllimport) HANDLE __stdcall GetStockObject(int index);
extern "C" __declspec(dllimport) HANDLE __stdcall SetCursor(HANDLE cursor);
extern "C" __declspec(dllimport) BOOL __stdcall InvalidateRect(void* hwnd, const void* rect, BOOL erase);

struct CWnd {
    unsigned char pad_0x00[0x20];
    void* m_hWnd;              // +0x20
};

struct CImgStaticWnd : CWnd {
    unsigned char pad_0x24[0xa4 - 0x24];
    HANDLE m_hCursor;          // +0xa4, WM_SETCURSOR installs it
    unsigned char pad_0xa8[0xd2 - 0xa8];
    unsigned char m_selected;  // +0xd2, 0x464 stores the selected state

    LRESULT OnSelect(WPARAM wParam, LPARAM lParam);
    BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
    HANDLE OnNullBrush(WPARAM wParam, LPARAM lParam);
};

enum { NULL_BRUSH = 5 };
