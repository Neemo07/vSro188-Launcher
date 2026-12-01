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
