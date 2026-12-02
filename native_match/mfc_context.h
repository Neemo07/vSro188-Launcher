// Native (32-bit) layouts for the byte-exact matching lane, MFC half.
//
// The small handlers in launcher_handlers.cpp need no SDK headers. The paint
// handler is different: its body is mostly inline MFC (CPaintDC, CString,
// CDC::BitBlt, CDC::SelectObject), so it must be compiled against the real
// Visual Studio 8 MFC headers to reproduce the same inline code the vendor
// build contains. This header mirrors CImgStaticWnd on top of a real CStatic
// so every member lands at the offset the shipped instructions use.
#pragma once

#include <afxwin.h>

// The launcher's CDC wrapper: MFC CDC plus the custom BitBlt the launcher
// implements at 0x4338A0. It is declared, not defined; only the call site is
// matched.
class CImgDib : public CDC {
public:
    BOOL BitBlt(int x, int y, int nWidth, int nHeight, CImgDib* pSrcDC, int xSrc,
                int ySrc, DWORD dwRop);
};

class CImgStaticWnd : public CStatic {
public:
    CImgDib m_dc1;              // +0x54
    HGDIOBJ m_hOld1;            // +0x64
    CImgDib m_dc2;              // +0x68
    HGDIOBJ m_hOld2;            // +0x78
    CImgDib m_dc3;              // +0x7c
    HGDIOBJ m_hOld3;            // +0x8c
    CImgDib m_dc4;              // +0x90
    HGDIOBJ m_hOld4;            // +0xa0
    int     m_padA4;            // +0xa4
    CRect   m_rc;               // +0xa8
    int     m_srcX;             // +0xb8
    int     m_srcY;             // +0xbc
    int     m_padC0;            // +0xc0
    int     m_padC4;            // +0xc4
    HGDIOBJ m_hFont1;           // +0xc8
    HGDIOBJ m_hFont2;           // +0xcc
    unsigned char m_padD0;      // +0xd0
    unsigned char m_padD1;      // +0xd1
    unsigned char m_selected;   // +0xd2
    unsigned char m_over;       // +0xd3
    int     m_mode;             // +0xd4

    // 0x444E80, WM_PAINT.
    void OnPaint();
};

// The toolbar banner button: CButton plus the state the seven matched handlers
// read. Only the offsets the instructions touch are named; the 0x454FD0 image
// loader fills the gap at +0x78..+0x9c and is outside the matched slice.
class CToolBarManager {
public:
    void OnClick(int state);
};

extern CToolBarManager* g_toolBarManager;

class CToolBarButton : public CButton {
public:
    // 0x454CF0 WM_SETCURSOR
    BOOL OnSetCursor(CWnd* pWnd, UINT nHitTest, UINT message);
    // 0x454F00 custom 0xBD11 (ON_MESSAGE_VOID: no arguments)
    void OnToolBarClick();
    // 0x454F20 WM_MOUSEMOVE
    void OnMouseMove(UINT nFlags, CPoint point);
    // 0x454F70 WM_MOUSELEAVE
    LRESULT OnMouseLeave(WPARAM wParam, LPARAM lParam);
    // 0x454F90 WM_MOUSEHOVER
    LRESULT OnMouseHover(WPARAM wParam, LPARAM lParam);
    // 0x454FB0 WM_CLOSE
    void OnClose();
    // 0x455220 WM_CREATE
    BOOL OnCreate(LPCREATESTRUCT lpCreateStruct);
    // 0x454FD0 and 0x454E70, called by OnCreate; bodies are not in the slice.
    void RefreshImages();
    void PaintBackground();

    unsigned char m_state;      // +0x54
    unsigned char m_pad55[3];   // +0x55
    RECT  m_rc;                 // +0x58
    int   m_pad68;              // +0x68
    int   m_pressed;            // +0x6c
    int   m_tracking;           // +0x70
    HCURSOR m_hCursor;          // +0x74
    unsigned char m_pad78[0x28];// +0x78
    HFONT m_hFont;              // +0xa0
    HFONT m_hFont2;             // +0xa4
    int   m_padA8;              // +0xa8
};

typedef char CToolBarButtonLayout[(sizeof(CToolBarButton) == 0xac) ? 1 : -1];
