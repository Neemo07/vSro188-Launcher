// Byte-exact C++ for the launcher's small CImgStaticWnd handlers.
//
// Each function below compiles with the original toolchain (MSVC 8.0, x86,
// /O2 /GS-) to the same bytes as Silkroad.exe. The proof is
// tools/re/verify_match_handlers.py, which compiles this file, parses the COFF
// object and compares every function against the shipped image.
#include "context.h"

// 0x444D40, message map 0x464: store the selected flag, then repaint the row.
LRESULT CImgStaticWnd::OnSelect(WPARAM wParam, LPARAM) {
    m_selected = static_cast<unsigned char>(wParam);
    InvalidateRect(m_hWnd, 0, 1);
    return 0;
}

// 0x444A20, WM_SETCURSOR: install the control's cursor and swallow the message.
BOOL CImgStaticWnd::OnSetCursor(CWnd*, UINT, UINT) {
    SetCursor(m_hCursor);
    return 1;
}

// 0x444A40, message map 0xBC19: hand back the hollow stock brush.
HANDLE CImgStaticWnd::OnNullBrush(WPARAM, LPARAM) {
    return GetStockObject(NULL_BRUSH);
}

// 0x444B60, message map 0x1: nothing to create, hand the message to the base.
LRESULT CImgStaticWnd::OnCreate(LPARAM) {
    return Default();
}

// 0x444D00, message map 0xBD11: tell the parent that the state changed.
void CImgStaticWnd::OnNotifyParent() {
    CWnd* parent = CWnd::FromHandle(GetParent(m_hWnd));
    SendMessageA(parent->m_hWnd, 0x471, m_state, 0);
    InvalidateRect(m_hWnd, 0, 1);
}

// 0x444E20, WM_CLOSE: put the saved objects back in the source contexts, then
// release the first DC. The second DeleteDC really targets m_dc1 in the shipped
// code, so the copy is kept to stay byte-identical.
void CImgStaticWnd::OnClose() {
    if (m_hOld1 != 0) {
        m_dc1.SelectObject(m_hOld1);
        m_dc1.DeleteDC();
    }
    if (m_hOld2 != 0) {
        m_dc2.SelectObject(m_hOld2);
        m_dc1.DeleteDC();
    }
    Default();
}

// 0x444B70, message map 0x200: enter on the first move inside, leave when the
// pointer crosses the rectangle, and repaint the row on both transitions.
void CImgStaticWnd::OnMouseMove(UINT, int x, int y) {
    Default();
    if (m_over == 1) {
        if (PtInRect(&m_rc, x, y))
            return;
        m_over = 0;
        ReleaseCapture();
        RedrawWindow(m_hWnd, 0, 0, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
        return;
    }
    m_over = 1;
    RedrawWindow(m_hWnd, 0, 0, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
    CWnd::FromHandle(SetCapture(m_hWnd));
}
