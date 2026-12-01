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
typedef void* HWND;

struct RECT {
    long left;
    long top;
    long right;
    long bottom;
};

// Imports are declared here so the translation unit needs no SDK headers; the
// dllimport form produces the same IAT call the launcher makes.
extern "C" __declspec(dllimport) HANDLE __stdcall GetStockObject(int index);
extern "C" __declspec(dllimport) HANDLE __stdcall SetCursor(HANDLE cursor);
extern "C" __declspec(dllimport) BOOL __stdcall InvalidateRect(HWND hwnd, const RECT* rect, BOOL erase);
extern "C" __declspec(dllimport) HWND __stdcall GetParent(HWND hwnd);
extern "C" __declspec(dllimport) LRESULT __stdcall SendMessageA(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
extern "C" __declspec(dllimport) BOOL __stdcall PtInRect(const RECT* rect, long x, long y);
extern "C" __declspec(dllimport) HWND __stdcall SetCapture(HWND hwnd);
extern "C" __declspec(dllimport) BOOL __stdcall ReleaseCapture();
extern "C" __declspec(dllimport) BOOL __stdcall RedrawWindow(HWND hwnd, const RECT* rect, void* rgn, UINT flags);

struct CWnd {
    unsigned char pad_0x00[0x20];
    HWND m_hWnd;                                // +0x20

    static CWnd* __stdcall FromHandle(HWND hwnd);  // 0x458C62
    LRESULT Default();                             // 0x458BBE
};

struct CImgStaticWnd : CWnd {
    unsigned char pad_0x24[0xa4 - 0x24];
    HANDLE m_hCursor;          // +0xa4, WM_SETCURSOR installs it
    RECT m_rc;                 // +0xa8, hover rectangle tested by 0x200
    unsigned char pad_0xb8[0xd0 - 0xb8];
    unsigned char m_state;     // +0xd0, 0xBD11 reports it to the parent
    unsigned char pad_0xd1;
    unsigned char m_selected;  // +0xd2, 0x464 stores the selected state
    unsigned char m_over;      // +0xd3, 0x200 tracks hover entry and exit

    LRESULT OnSelect(WPARAM wParam, LPARAM lParam);
    BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
    HANDLE OnNullBrush(WPARAM wParam, LPARAM lParam);
    LRESULT OnCreate(LPARAM lParam);
    void OnNotifyParent();
    void OnMouseMove(UINT flags, int x, int y);
};

enum {
    NULL_BRUSH = 5,
    RDW_INVALIDATE = 0x1,
    RDW_ERASE = 0x4,
    RDW_UPDATENOW = 0x100,
};
