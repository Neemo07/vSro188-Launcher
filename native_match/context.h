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
typedef void* HDC;
typedef void* HGDIOBJ;

struct RECT {
    long left;
    long top;
    long right;
    long bottom;
};

// GDI object and DC wrappers: only the fields the handlers touch and the two
// inline calls MFC expands at the call site. Layout matches the real VS2005
// classes (CObject vftable first).
struct CGdiObject {
    void* m_vftable;      // +0x0
    HGDIOBJ m_hObject;    // +0x4

    HGDIOBJ GetSafeHandle() const { return this == 0 ? 0 : m_hObject; }
};

extern "C" CGdiObject* __stdcall SelectGdiObject(HDC hdc, HGDIOBJ object);  // 0x4614D8

struct CDC {
    void* m_vftable;      // +0x0
    HDC m_hDC;            // +0x4
    HDC m_hAttribDC;      // +0x8
    unsigned int m_nFlags;  // +0xc, only the 0x10-byte size matters here

    CGdiObject* SelectObject(CGdiObject* object) {
        return SelectGdiObject(m_hDC, object->GetSafeHandle());
    }
    BOOL DeleteDC();      // 0x4611F0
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
    unsigned char pad_0x24[0x54 - 0x24];
    CDC m_dc1;                 // +0x54
    CGdiObject* m_hOld1;       // +0x64
    CDC m_dc2;                 // +0x68
    CGdiObject* m_hOld2;       // +0x78
    CDC m_dc3;                 // +0x7c
    CGdiObject* m_hOld3;       // +0x8c
    CDC m_dc4;                 // +0x90
    CGdiObject* m_hOld4;       // +0xa0
    HANDLE m_hCursor;          // +0xa4, WM_SETCURSOR installs it
    RECT m_rc;                 // +0xa8, hover rectangle tested by 0x200
    unsigned char pad_0xb8[0xd0 - 0xb8];
    unsigned char m_state;     // +0xd0, 0xBD11 reports it to the parent
    unsigned char pad_0xd1;
    unsigned char m_selected;  // +0xd2, 0x464 stores the selected state
    unsigned char m_over;      // +0xd3, 0x200 tracks hover entry and exit

    LRESULT OnSelect(WPARAM wParam, LPARAM lParam);
    void OnClose();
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
