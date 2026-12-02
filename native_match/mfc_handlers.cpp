// Byte-exact C++ for the launcher handlers whose bodies are inline MFC.
//
// Compiled with the original toolchain (MSVC 8.0, x86, /O2) against the real
// Visual Studio 8 MFC headers, then compared with Silkroad.exe by
// tools/re/verify_match_handlers.py.
#include "mfc_context.h"

// 0x444E80, WM_PAINT: paint the white plate, the image pair and the caption.
void CImgStaticWnd::OnPaint() {
    CPaintDC dc(this);
    if (m_mode != 0) {
        dc.BitBlt(0, 0, m_rc.Width(), m_rc.Height(), &m_dc2, 0, 0, SRCCOPY);
        return;
    }
    HGDIOBJ old = NULL;
    m_dc1.PatBlt(0, 0, m_rc.Width(), m_rc.Height(), WHITENESS);
    m_dc1.SetBkMode(TRANSPARENT);
    CString text;
    GetWindowText(text);
    if (text.IsEmpty()) {
        return;
    }
    CRect rect(m_rc.left + 14, m_rc.top + 1, m_rc.right, m_rc.bottom);
    if (m_selected == 2) {
        m_dc1.SetTextColor(RGB(255, 255, 255));
        old = m_dc1.SelectObject(m_hFont1);
        dc.BitBlt(0, 0, m_rc.Width(), m_rc.Height(), &m_dc3, 0, 0, SRCCOPY);
    } else {
        m_dc1.SetTextColor(RGB(255, 236, 180));
        old = m_dc1.SelectObject(m_hFont2);
        if (m_over == 1) {
            m_dc1.BitBlt(0, 0, m_rc.Width(), m_rc.Height(), &m_dc4, 0, 0, SRCCOPY);
        } else {
            m_dc1.BitBlt(0, 0, m_rc.Width(), m_rc.Height(), &m_dc2, m_srcX, m_srcY,
                         SRCCOPY);
        }
    }
    m_dc1.DrawText(text, text.GetLength(), &rect, 0x34);
    if (old != 0) {
        m_dc1.SelectObject(old);
    }
    dc.BitBlt(0, 0, m_rc.Width(), m_rc.Height(), &m_dc1, 0, 0, SRCCOPY);
}

// 0x454CF0, WM_SETCURSOR.
BOOL CToolBarButton::OnSetCursor(CWnd*, UINT, UINT) {
    ::SetCursor(m_hCursor);
    return TRUE;
}

// 0x454F00, custom 0xBD11: forward the button state to the toolbar manager.
void CToolBarButton::OnToolBarClick() {
    g_toolBarManager->OnClick(m_state);
}

// 0x454F20, WM_MOUSEMOVE: request hover and leave once per entry.
// The vendor fills the struct out of member order (window handle before the
// flags), and the shipped store sequence proves it; member assignment keeps
// that order where a braced initializer sorts by declaration.
void CToolBarButton::OnMouseMove(UINT, CPoint) {
    if (m_tracking == 0) {
        TRACKMOUSEEVENT track;
        track.cbSize = sizeof(TRACKMOUSEEVENT);
        track.hwndTrack = m_hWnd;
        track.dwFlags = TME_LEAVE | TME_HOVER;
        track.dwHoverTime = 1;
        m_tracking = ::TrackMouseEvent(&track);
    }
    Default();
}

// 0x454F70, WM_MOUSELEAVE.
LRESULT CToolBarButton::OnMouseLeave(WPARAM, LPARAM) {
    m_tracking = 0;
    m_pressed = 0;
    ::InvalidateRect(m_hWnd, NULL, TRUE);
    return 0;
}

// 0x454F90, WM_MOUSEHOVER.
LRESULT CToolBarButton::OnMouseHover(WPARAM, LPARAM) {
    m_pressed = 1;
    ::InvalidateRect(m_hWnd, NULL, TRUE);
    return 0;
}

// 0x454FB0, WM_CLOSE: the button owns its first font.
void CToolBarButton::OnClose() {
    ::DeleteObject(m_hFont);
    Default();
}

// 0x455220, WM_CREATE.
BOOL CToolBarButton::OnCreate(LPCREATESTRUCT) {
    if (Default() == -1)
        return -1;
    RefreshImages();
    PaintBackground();
    return 0;
}
