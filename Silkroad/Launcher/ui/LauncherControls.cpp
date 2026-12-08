// Native File: Silkroad/Launcher/ui/LauncherControls.cpp
// Message-map handler addresses recovered from AFX_MSGMAP tables:
//   CProgress:          0x00445C10, 0x00445590, 0x00445620
//   CImgScrollBar:      0x004440A0, 0x00443BD0, 0x00444120, 0x00443C20,
//                       0x004442D0, 0x00443A00, 0x00443F50
//   CImgComboBox:       0x00443250, 0x004430B0, 0x004430E0, 0x00443110,
//                       0x00443160, 0x00443180, 0x004431B0, 0x004431F0
//   CImgStaticWnd:      0x00444B60, 0x00444B70, 0x00444A20, 0x00444D00,
//                       0x00444E80, 0x00444A40, 0x00444E20, 0x00444D40
//   CBitmapCheckButton: 0x004420A0
//   CDivisionInfoButton:0x004423D0, 0x00442220, 0x00442230, 0x004423A0,
//                       0x00442650, 0x00442420, 0x00454F90, 0x004422F0, 0x00442310
//   CDlgHoverButton:    0x00444B60, 0x00442C20, 0x00442A60, 0x00442C70, 0x00442C90

#include "LauncherControls.h"

#include <algorithm>
#include <cstring>
#include <tlhelp32.h>
#include <utility>

bool CLauncherImageControl::SetImage(const std::string& path) {
    CDIB image;
    if (!image.Load(path)) {
        return false;
    }
    m_image = std::move(image);
    Invalidate();
    return true;
}

void CLauncherImageControl::SetImage(CDIB image) {
    m_image = std::move(image);
    Invalidate();
}

void CLauncherImageControl::DrawImage(CDC& dc, int32_t x, int32_t y, int32_t width, int32_t height) {
    if (!m_image.Bitmap()) {
        return;
    }
    m_image.DrawPart(dc.m_hDC, x, y, width, height, 0, 0, m_image.Width(), m_image.Height());
}

bool CImageBackdrop::PaintBackdrop(CDC& dc, const CRect& client) const {
    if (m_backdrop == nullptr || !m_backdrop->Bitmap() || client.IsRectEmpty()) {
        return false;
    }
    const int32_t imageWidth = m_backdrop->Width();
    const int32_t imageHeight = m_backdrop->Height();
    if (imageWidth <= 0 || imageHeight <= 0) {
        return false;
    }

    // Clip the requested slice to the bitmap; a control hanging off the edge
    // keeps the dialog's own paint where the backdrop has no pixels.
    int32_t x = 0;
    int32_t y = 0;
    int32_t width = client.Width();
    int32_t height = client.Height();
    int32_t sourceX = m_backdropOrigin.x;
    int32_t sourceY = m_backdropOrigin.y;
    if (sourceX < 0) {
        x = -sourceX;
        width -= x;
        sourceX = 0;
    }
    if (sourceY < 0) {
        y = -sourceY;
        height -= y;
        sourceY = 0;
    }
    width = std::min(width, imageWidth - sourceX);
    height = std::min(height, imageHeight - sourceY);
    if (width <= 0 || height <= 0) {
        return false;
    }
    // The launcher composites every backdrop over black, so mirror that base
    // here; it keeps an alpha backdrop from blending twice over the parent.
    const CRect target(x, y, x + width, y + height);
    dc.FillSolidRect(&target, RGB(0, 0, 0));
    return m_backdrop->DrawPart(dc.m_hDC, x, y, width, height, sourceX, sourceY, width, height);
}

int32_t CProgress::Percentage() const noexcept {
    const int32_t span = m_maximum - m_minimum;
    if (span <= 0) {
        return 0;
    }
    return static_cast<int32_t>((static_cast<int64_t>(m_position - m_minimum) * 100) / span);
}

void CProgress::SetRange(int32_t minimum, int32_t maximum) {
    m_minimum = minimum;
    m_maximum = std::max(minimum + 1, maximum);
    m_position = std::clamp(m_position, m_minimum, m_maximum);
    Invalidate();
}

void CProgress::SetPos(int32_t position) {
    m_position = std::clamp(position, m_minimum, m_maximum);
    Invalidate();
}

void CProgress::SetGauge(CDIB gauge) {
    m_gauge = std::move(gauge);
    Invalidate();
}

void CProgress::SetText(std::string text) {
    m_text = std::move(text);
    Invalidate();
}

BEGIN_MESSAGE_MAP(CProgress, CWnd)
    ON_WM_ERASEBKGND()
    ON_WM_PAINT()
    ON_WM_DESTROY()
END_MESSAGE_MAP()

BOOL CProgress::OnEraseBkgnd(CDC*) {
    return TRUE;
}

// sub_445A00: black cell, gauge.dat stretched to the filled percentage, then
// the caption ("NN%" unless a custom string was set) centred over the cell.
void CProgress::OnPaint() {
    CPaintDC dc(this);
    CRect rect;
    GetClientRect(&rect);
    if (rect.IsRectEmpty()) {
        return;
    }
    dc.FillSolidRect(&rect, RGB(0, 0, 0));

    const int32_t filled = (rect.Width() * Percentage()) / 100;
    if (m_gauge.Bitmap() && filled > 0) {
        m_gauge.Draw(dc.m_hDC, 0, 0, filled, rect.Height());
    }

    std::string text = m_text;
    if (text.empty()) {
        char buffer[16]{};
        std::snprintf(buffer, sizeof(buffer), "%d%%", Percentage());
        text = buffer;
    }
    dc.SetBkMode(TRANSPARENT);
    dc.SetTextColor(RGB(255, 255, 255));
    CRect textRect(0, 0, rect.Width(), rect.Height() - 1);
    dc.DrawTextA(text.c_str(), static_cast<int>(text.size()), &textRect,
                 DT_CENTER | DT_SINGLELINE);
}

void CProgress::OnDestroy() {
    CWnd::OnDestroy();
}

void CImgScrollBar::SetFrames(CDIB up, CDIB move, CDIB down, CDIB back) {
    m_up = std::move(up);
    m_move = std::move(move);
    m_down = std::move(down);
    m_back = std::move(back);
    Invalidate();
}

void CImgScrollBar::SetRange(int32_t minimum, int32_t maximum) {
    m_minimum = minimum;
    m_maximum = std::max(minimum, maximum);
    m_position = std::clamp(m_position, m_minimum, m_maximum);
    Invalidate();
}

void CImgScrollBar::SetPos(int32_t position) {
    const int32_t clamped = std::clamp(position, m_minimum, m_maximum);
    if (clamped != m_position) {
        m_position = clamped;
        Invalidate();
    }
}

BEGIN_MESSAGE_MAP(CImgScrollBar, CWnd)
    ON_WM_CREATE()
    ON_WM_DESTROY()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_MOUSEMOVE()
    ON_WM_SETCURSOR()
    ON_WM_PAINT()
    ON_WM_TIMER()
    ON_MESSAGE(WM_MOUSELEAVE, &CImgScrollBar::OnMouseLeave)
END_MESSAGE_MAP()

int CImgScrollBar::OnCreate(LPCREATESTRUCT) {
    SetTimer(1, 50, nullptr);
    return 0;
}

void CImgScrollBar::OnDestroy() {
    KillTimer(1);
    CWnd::OnDestroy();
}

// The arrow bitmaps carry three 16 px frames side by side.
void CImgScrollBar::DrawFrame(CDC& dc, const CDIB& strip, uint32_t frames, uint32_t frame,
                              int32_t x, int32_t y) const {
    if (!strip.Bitmap() || frames == 0) {
        return;
    }
    const int32_t frameWidth = strip.Width() / static_cast<int32_t>(frames);
    if (frameWidth <= 0) {
        return;
    }
    const int32_t sourceX = frameWidth * static_cast<int32_t>(frame);
    strip.DrawPart(dc.m_hDC, x, y, frameWidth, strip.Height(), sourceX, 0, frameWidth,
                   strip.Height());
}

int32_t CImgScrollBar::TrackLength() const noexcept {
    CRect rect;
    GetClientRect(&rect);
    return std::max(0, rect.Height() - 32);
}

int32_t CImgScrollBar::ThumbTop() const noexcept {
    const int32_t span = m_maximum - m_minimum;
    const int32_t travel = std::max(0, TrackLength() - 16);
    if (span <= 0 || travel <= 0) {
        return 0;
    }
    return 16 + ((m_position - m_minimum) * travel) / span;
}

CImgScrollBar::Part CImgScrollBar::HitTestPart(CPoint point) const noexcept {
    CRect rect;
    GetClientRect(&rect);
    if (point.y < 16) {
        return Part::Up;
    }
    if (point.y >= rect.Height() - 16) {
        return Part::Down;
    }
    const int32_t top = ThumbTop();
    if (point.y >= top && point.y < top + 16) {
        return Part::Thumb;
    }
    return point.y < top ? Part::TrackAbove : Part::TrackBelow;
}

void CImgScrollBar::ScrollBy(int32_t delta) {
    SetPos(m_position + delta);
    if (CWnd* parent = GetParent()) {
        parent->PostMessage(WM_VSCROLL, MAKEWPARAM(SB_THUMBPOSITION, 0), 0);
    }
}

void CImgScrollBar::OnLButtonDown(UINT, CPoint point) {
    switch (HitTestPart(point)) {
        case Part::Up:
            ScrollBy(-m_lineStep);
            break;
        case Part::Down:
            ScrollBy(m_lineStep);
            break;
        case Part::TrackAbove:
            ScrollBy(-m_pageStep);
            break;
        case Part::TrackBelow:
            ScrollBy(m_pageStep);
            break;
        case Part::Thumb:
            m_dragging = true;
            m_dragOffset = point.y - ThumbTop();
            SetCapture();
            break;
        case Part::None:
            break;
    }
    Invalidate();
}

void CImgScrollBar::OnLButtonUp(UINT, CPoint) {
    if (m_dragging) {
        ReleaseCapture();
        m_dragging = false;
        Invalidate();
    }
}

void CImgScrollBar::OnMouseMove(UINT flags, CPoint point) {
    if (m_dragging && (flags & MK_LBUTTON) != 0) {
        const int32_t travel = std::max(0, TrackLength() - 16);
        const int32_t span = m_maximum - m_minimum;
        if (travel > 0 && span > 0) {
            const int32_t offset = point.y - 16 - m_dragOffset;
            SetPos(m_minimum + (offset * span) / travel);
            if (CWnd* parent = GetParent()) {
                parent->PostMessage(WM_VSCROLL, MAKEWPARAM(SB_THUMBTRACK, 0), 0);
            }
        }
        return;
    }
    const Part hovered = HitTestPart(point);
    if (hovered != m_hovered) {
        m_hovered = hovered;
        Invalidate();
    }
    if (!m_trackingLeave) {
        TRACKMOUSEEVENT track{};
        track.cbSize = sizeof(track);
        track.dwFlags = TME_LEAVE;
        track.hwndTrack = GetSafeHwnd();
        if (::TrackMouseEvent(&track)) {
            m_trackingLeave = true;
        }
    }
}

LRESULT CImgScrollBar::OnMouseLeave(WPARAM, LPARAM) {
    m_trackingLeave = false;
    if (m_hovered != Part::None) {
        m_hovered = Part::None;
        Invalidate();
    }
    return 0;
}

BOOL CImgScrollBar::OnSetCursor(CWnd*, UINT, UINT) {
    ::SetCursor(::LoadCursorA(nullptr, IDC_ARROW));
    return TRUE;
}

// ImgScrollBar.cpp:102: the scroll bar eats Escape so the article page keeps
// focus handling instead of letting the dialog cancel.
BOOL CImgScrollBar::PreTranslateMessage(MSG* msg) {
    if (msg->message == WM_KEYDOWN && msg->wParam == VK_ESCAPE) {
        return TRUE;
    }
    return CWnd::PreTranslateMessage(msg);
}

void CImgScrollBar::OnPaint() {
    CPaintDC dc(this);
    CRect rect;
    GetClientRect(&rect);
    if (rect.IsRectEmpty()) {
        return;
    }
    if (!PaintBackdrop(dc, rect)) {
        dc.FillSolidRect(&rect, RGB(0, 0, 0));
    }
    if (m_back.Bitmap()) {
        m_back.Draw(dc.m_hDC, 0, 0, rect.Width(), rect.Height());
    }
    const int32_t centeredX = (rect.Width() - 16) / 2;
    const uint32_t upFrame = m_hovered == Part::Up ? 1u : 0u;
    const uint32_t downFrame = m_hovered == Part::Down ? 1u : 0u;
    DrawFrame(dc, m_up, 3, upFrame, centeredX, 0);
    DrawFrame(dc, m_down, 3, downFrame, centeredX, rect.Height() - 16);
    if (m_move.Bitmap()) {
        m_move.Draw(dc.m_hDC, centeredX, ThumbTop(), 16, 16);
    }
}

void CImgScrollBar::OnTimer(UINT_PTR) {
    if (m_dragging) {
        Invalidate();
    }
}

BEGIN_MESSAGE_MAP(CImgComboBox, CComboBox)
    ON_WM_DESTROY()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_MOUSEMOVE()
    ON_MESSAGE(WM_MOUSELEAVE, &CImgComboBox::OnMouseLeave)
    ON_WM_ERASEBKGND()
    ON_WM_PAINT()
END_MESSAGE_MAP()

void CImgComboBox::OnDestroy() { CComboBox::OnDestroy(); }

void CImgComboBox::OnLButtonDown(UINT flags, CPoint point) {
    // sub_442B40 state 2: pressed arrow frame while the list is being opened.
    m_state = 2;
    Invalidate(FALSE);
    CComboBox::OnLButtonDown(flags, point);
}

void CImgComboBox::OnLButtonUp(UINT flags, CPoint point) {
    m_state = 1;
    Invalidate(FALSE);
    CComboBox::OnLButtonUp(flags, point);
}

void CImgComboBox::OnMouseMove(UINT flags, CPoint point) {
    if (!m_trackingLeave) {
        // sub_443110: TME_HOVER | TME_LEAVE so the control learns when the
        // pointer leaves and can fall back to the normal frame.
        TRACKMOUSEEVENT track{};
        track.cbSize = sizeof(track);
        track.hwndTrack = m_hWnd;
        track.dwFlags = TME_HOVER | TME_LEAVE;
        track.dwHoverTime = 1;
        m_trackingLeave = ::TrackMouseEvent(&track) != FALSE;
    }
    if (m_state == 0) {
        m_state = 1;
        Invalidate(FALSE);
    }
    CComboBox::OnMouseMove(flags, point);
}

LRESULT CImgComboBox::OnMouseLeave(WPARAM, LPARAM) {
    m_trackingLeave = false;
    if (m_state != 0) {
        m_state = 0;
        Invalidate(FALSE);
    }
    return 0;
}

BOOL CImgComboBox::OnEraseBkgnd(CDC*) { return TRUE; }

void CImgComboBox::OnPaint() {
    CPaintDC dc(this);
    CRect rect;
    GetClientRect(&rect);
    const CDIB& image = m_focus.Bitmap() ? m_focus : m_normal;
    if (!image.Bitmap()) {
        CComboBox::OnPaint();
        return;
    }
    PaintBackdrop(dc, rect);

    // sub_4436E0 + sub_443030: the native control discards the system rcItem and
    // rebuilds it as (0, 0, rcButton.left, clientHeight); rcButton becomes
    // (rcButton.left, 0, clientWidth, clientHeight).
    COMBOBOXINFO info{};
    info.cbSize = sizeof(info);
    CRect item(0, 0, rect.Width(), rect.Height());
    CRect button(rect.Width(), 0, rect.Width(), rect.Height());
    if (::GetComboBoxInfo(m_hWnd, &info)) {
        item.right = info.rcButton.left;
        button.left = info.rcButton.left;
    } else {
        item.right = rect.Width() - 20;
        button.left = item.right;
    }

    image.Draw(dc.m_hDC, item.left, item.top, item.Width(), item.Height());

    const int selection = GetCurSel();
    if (selection >= 0) {
        CString value;
        GetLBText(selection, value);
        CRect text = item;
        dc.SetBkMode(TRANSPARENT);
        COLORREF oldText = dc.SetTextColor(RGB(255, 255, 255));
        CFont* oldFont = m_font ? dc.SelectObject(m_font) : nullptr;
        dc.DrawTextA(value, static_cast<int>(value.GetLength()), &text,
                     DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        if (oldFont) {
            dc.SelectObject(oldFont);
        }
        dc.SetTextColor(oldText);
    }

    // sub_443250 picks the arrow source row from the state byte at +224:
    // state 1 -> frame 2 (focus), state 2 -> frame 1 (pressed), else frame 0.
    const CDIB* arrow = &m_arrowNormal;
    if (m_state == 1 && m_arrowFocus.Bitmap()) {
        arrow = &m_arrowFocus;
    } else if (m_state == 2 && m_arrowPressed.Bitmap()) {
        arrow = &m_arrowPressed;
    }
    if (arrow->Bitmap() && button.Width() > 0 && button.Height() > 0) {
        arrow->Draw(dc.m_hDC, button.left, button.top, button.Width(), button.Height());
    }
}

BEGIN_MESSAGE_MAP(CImgStaticWnd, CStatic)
    ON_WM_ERASEBKGND()
    ON_WM_PAINT()
    ON_WM_DESTROY()
    ON_WM_SETCURSOR()
    ON_WM_MOUSEMOVE()
    ON_WM_LBUTTONUP()
    ON_MESSAGE(0x464, &CImgStaticWnd::OnSelectState)
END_MESSAGE_MAP()

BOOL CImgStaticWnd::OnEraseBkgnd(CDC*) { return TRUE; }

void CImgStaticWnd::SetImages(CDIB background, CDIB focus, CDIB selected) {
    m_background = std::move(background);
    m_focus = std::move(focus);
    m_selection = std::move(selected);
    Invalidate();
}

void CImgStaticWnd::SetRowText(std::string text) {
    m_text = std::move(text);
    SetWindowTextA(m_text.c_str());
    ShowWindow(SW_SHOW);
    Invalidate();
}

void CImgStaticWnd::SetSelected(bool selected) {
    if (m_selected == selected) {
        return;
    }
    m_selected = selected;
    Invalidate();
}

// sub_444D40: 0x464 carries the selection state, 2 selected and 0 cleared.
LRESULT CImgStaticWnd::OnSelectState(WPARAM wParam, LPARAM) {
    SetSelected(wParam == 2);
    return 0;
}

// sub_444E80: selected rows blit update_select.dat, hovered rows blit
// update_focus.dat, other rows blit the background slice under the control.
// The caption uses Arial 12 at weight 600 and white when selected, weight 400
// and RGB(255, 236, 180) otherwise, inset 14 px left and 1 px down.
void CImgStaticWnd::OnPaint() {
    CPaintDC dc(this);
    CRect rect;
    GetClientRect(&rect);
    if (rect.IsRectEmpty()) {
        return;
    }
    // ImgStaticWnd.cpp:152-156: image-only blits the normal image and returns,
    // skipping both the plate and the caption.
    if (m_imageOnly) {
        if (m_background.Bitmap()) {
            m_background.Draw(dc.m_hDC, 0, 0, rect.Width(), rect.Height());
        }
        return;
    }
    const bool focusPlate = !m_selected && m_hovered && m_focus.Bitmap();
    const CDIB* plate = m_selected ? &m_selection : (focusPlate ? &m_focus : nullptr);
    const bool hasPlate = plate != nullptr && plate->Bitmap();
    if (!m_background.Bitmap() && !hasPlate) {
        dc.FillSolidRect(&rect, RGB(0, 0, 0));
        return;
    }

    // The row always paints its background slice first. With an opaque plate
    // the output is unchanged; with a translucent plate the blend has real
    // pixels underneath instead of the previous hover/selection frame.
    if (m_background.Bitmap()) {
        dc.FillSolidRect(&rect, RGB(0, 0, 0));
        m_background.DrawPart(dc.m_hDC, 0, 0, rect.Width(), rect.Height(),
                              m_sliceOrigin.x, m_sliceOrigin.y, rect.Width(), rect.Height());
    }
    if (hasPlate) {
        plate->DrawPart(dc.m_hDC, 0, 0, rect.Width(), rect.Height(), 0, 0,
                        rect.Width(), rect.Height());
    }

    if (m_text.empty()) {
        return;
    }
    CFont font;
    font.CreateFontA(12, 0, 0, 0, m_selected ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE, FALSE,
                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                     DEFAULT_QUALITY, DEFAULT_PITCH, "Arial");
    CFont* previous = dc.SelectObject(&font);
    dc.SetBkMode(TRANSPARENT);
    dc.SetTextColor(m_selected ? RGB(255, 255, 255) : RGB(255, 236, 180));
    CRect textRect(14, 1, rect.right, rect.bottom);
    dc.DrawTextA(m_text.c_str(), static_cast<int>(m_text.size()), &textRect,
                 DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_EXPANDTABS);
    dc.SelectObject(previous);
}

// sub_444B70: the row emulates mouse-leave by hand. The first move claims the
// mouse and repaints with update_focus.dat; while hovered, a move outside the
// client rect clears the state and releases the capture.
void CImgStaticWnd::OnMouseMove(UINT, CPoint point) {
    if (!m_hovered) {
        m_hovered = true;
        RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
        SetCapture();
        return;
    }
    CRect client;
    GetClientRect(&client);
    if (client.PtInRect(point)) {
        return;
    }
    m_hovered = false;
    ReleaseCapture();
    RedrawWindow(nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
}

BOOL CImgStaticWnd::OnSetCursor(CWnd*, UINT, UINT) {
    ::SetCursor(::LoadCursorA(nullptr, IDC_HAND));
    return TRUE;
}

// The headline rows post the article request with their own control id.
void CImgStaticWnd::OnLButtonUp(UINT, CPoint) {
    CWnd* parent = GetParent();
    if (parent != nullptr) {
        parent->PostMessageA(0x471, m_rowIndex, 0);
    }
}

void CImgStaticWnd::OnDestroy() { CStatic::OnDestroy(); }

BEGIN_MESSAGE_MAP(CBitmapCheckButton, CButton)
    ON_WM_PAINT()
    // The config boxes use ids 1/2 and 7/8; the parent map would read 1/2 as
    // IDOK/IDCANCEL. Reflecting BN_CLICKED here consumes the notification
    // before CConfigWindow::OnCmdMsg runs and ends the modeless page.
    ON_CONTROL_REFLECT(BN_CLICKED, &CBitmapCheckButton::OnClicked)
END_MESSAGE_MAP()

// sub_4420A0: a click checks this box and clears its partner. The boxes never
// clear themselves.
void CBitmapCheckButton::OnClicked() {
    SetChecked(true);
    if (m_partner != nullptr) {
        m_partner->SetChecked(false);
    }
}

void CBitmapCheckButton::OnPaint() {
    CPaintDC dc(this);
    CRect rect;
    GetClientRect(&rect);
    PaintBackdrop(dc, rect);
    const CDIB& image = m_checked ? m_checkedImage : m_normal;
    if (image.Bitmap()) {
        image.Draw(dc.m_hDC, 0, 0, rect.Width(), rect.Height());
    }
}

BEGIN_MESSAGE_MAP(CDivisionInfoButton, CButton)
    ON_WM_LBUTTONUP()
    ON_WM_PAINT()
END_MESSAGE_MAP()

void CDivisionInfoButton::OnLButtonUp(UINT flags, CPoint point) {
    CButton::OnLButtonUp(flags, point);
    CRect rect;
    GetClientRect(&rect);
    if (rect.PtInRect(point)) {
        CWnd* parent = GetParent();
        if (parent != nullptr) {
            parent->PostMessage(0x464, m_row, 0);
        }
    }
}

void CDivisionInfoButton::OnPaint() {
    CPaintDC dc(this);
    CRect rect;
    GetClientRect(&rect);
    PaintBackdrop(dc, rect);
    if (m_normal.Bitmap()) {
        m_normal.Draw(dc.m_hDC, 0, 0, rect.Width(), rect.Height());
    }

    CFont font;
    font.CreateFontA(12, 6, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                     OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                     DEFAULT_PITCH, "Arial");
    CFont* previous = dc.SelectObject(&font);
    dc.SetBkMode(TRANSPARENT);
    dc.SetTextColor(RGB(255, 255, 255));

    // Column rects follow the native 2011/2012/2013 specs; only the top and
    // bottom are replaced with the row client rect. The ping column's right
    // edge is spec[2] (the width), not spec.left + spec.width.
    CRect nameRect(36, 0, rect.Width(), rect.Height());
    dc.DrawTextA(m_title.c_str(), -1, &nameRect, DT_SINGLELINE | DT_VCENTER);
    CRect pingRect(136, 0, 186, rect.Height());
    CString ping;
    if (m_ping >= 0) {
        ping.Format(_T("%d ms"), m_ping);
    } else {
        ping = _T("N/A");
    }
    dc.DrawText(ping, -1, &pingRect, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
    CRect conditionRect(211, 0, rect.Width(), rect.Height());
    dc.DrawTextA(m_condition.c_str(), -1, &conditionRect, DT_SINGLELINE | DT_VCENTER);

    if (m_selected && m_selection.Bitmap()) {
        m_selection.Draw(dc.m_hDC, 15, 5, m_selection.Width(), m_selection.Height());
    }
    dc.SelectObject(previous);
}

BEGIN_MESSAGE_MAP(CDlgHoverButton, CButton)
    ON_WM_ERASEBKGND()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONUP()
    ON_WM_MOUSEMOVE()
    ON_WM_PAINT()
    ON_MESSAGE(WM_MOUSELEAVE, &CDlgHoverButton::OnMouseLeave)
END_MESSAGE_MAP()

BOOL CDlgHoverButton::OnEraseBkgnd(CDC*) { return TRUE; }

void CDlgHoverButton::OnLButtonDown(UINT flags, CPoint point) {
    m_pressed = true;
    Invalidate();
    CButton::OnLButtonDown(flags, point);
}

void CDlgHoverButton::OnLButtonUp(UINT flags, CPoint point) {
    if (m_pressed) {
        m_pressed = false;
        Invalidate();
    }
    CButton::OnLButtonUp(flags, point);
}

void CDlgHoverButton::OnMouseMove(UINT flags, CPoint point) {
    if (!m_hover) {
        m_hover = true;
        Invalidate();
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, m_hWnd, 0};
        TrackMouseEvent(&track);
    }
    CButton::OnMouseMove(flags, point);
}

LRESULT CDlgHoverButton::OnMouseLeave(WPARAM, LPARAM) {
    m_hover = false;
    m_pressed = false;
    Invalidate();
    return 0;
}

void CDlgHoverButton::OnPaint() {
    CPaintDC dc(this);
    CRect rect;
    GetClientRect(&rect);
    PaintBackdrop(dc, rect);
    const CDIB& image = m_pressed && m_pressedImage.Bitmap()
                            ? m_pressedImage
                            : (m_hover && m_focus.Bitmap() ? m_focus : m_normal);
    if (image.Bitmap()) {
        image.Draw(dc.m_hDC, 0, 0, rect.Width(), rect.Height());
    }
}

BEGIN_MESSAGE_MAP(CToolBarButton, CButton)
    ON_WM_ERASEBKGND()
    ON_WM_MOUSEMOVE()
    ON_WM_SETCURSOR()
    ON_WM_PAINT()
    ON_CONTROL_REFLECT(BN_CLICKED, &CToolBarButton::OnBnClicked)
    ON_MESSAGE(WM_MOUSEHOVER, &CToolBarButton::OnMouseHover)
    ON_MESSAGE(WM_MOUSELEAVE, &CToolBarButton::OnMouseLeave)
END_MESSAGE_MAP()

// ToolBarButton.cpp:130-133: the press is forwarded with the button index. The
// parent is the launcher dialog, which owns the action (ToolBarManager.cpp:81).
void CToolBarButton::OnBnClicked() {
    if (CWnd* parent = GetParent()) {
        parent->PostMessage(kToolBarButtonClickedMessage, m_index, 0);
    }
}

void CToolBarButton::SetFontFace(std::string face) {
    // ToolBarButton.cpp:64-67: CreateFontA(12, 6, 0, 0, FW_SEMIBOLD, FALSE,
    // FALSE, FALSE, DEFAULT_CHARSET, 0, 0, 0, VARIABLE_PITCH, face) for the
    // normal face; the hover face passes TRUE for fdwUnderline. Height 12 with
    // width 6 is the reference's own sizing, not a derived metric.
    m_font.CreateFontA(12, 6, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, 0,
                       VARIABLE_PITCH, face.c_str());
    m_fontHover.CreateFontA(12, 6, 0, 0, FW_SEMIBOLD, FALSE, TRUE, FALSE, DEFAULT_CHARSET, 0, 0, 0,
                            VARIABLE_PITCH, face.c_str());
    Invalidate();
}

BOOL CToolBarButton::OnEraseBkgnd(CDC*) { return TRUE; }

// ToolBarButton.cpp:110-114: TrackMouseHover arms the WM_MOUSEHOVER that turns
// the caption underline on; the leave message clears both flags.
void CToolBarButton::OnMouseMove(UINT flags, CPoint point) {
    TRACKMOUSEEVENT track{sizeof(track), TME_HOVER | TME_LEAVE, m_hWnd, 1};
    TrackMouseEvent(&track);
    CButton::OnMouseMove(flags, point);
}

// ToolBarButton.cpp:124-128: SetStateAndRedraw sets the hover flag and repaints.
LRESULT CToolBarButton::OnMouseHover(WPARAM, LPARAM) {
    if (!m_hover) {
        m_hover = true;
        Invalidate(FALSE);
    }
    return 0;
}

LRESULT CToolBarButton::OnMouseLeave(WPARAM, LPARAM) {
    if (m_hover) {
        m_hover = false;
        Invalidate(FALSE);
    }
    return 0;
}

// ToolBarButton.cpp:151-155: the button keeps the hand cursor the reference
// installs in PreSubclassWindow.
BOOL CToolBarButton::OnSetCursor(CWnd*, UINT, UINT) {
    ::SetCursor(::LoadCursorA(nullptr, IDC_HAND));
    return TRUE;
}

// ToolBarButton.cpp:36-44 wires ON_CONTROL_REFLECT(BN_CLICKED): the button
// itself receives the notification the standard button procedure sends on
// mouse-up, and OnBnClicked forwards it. The dialog-side ON_BN_CLICKED(0) bind
// this port had instead never fired (verified live), because the notification
// carries control id 0, which the dialog's command routing drops.
void CToolBarButton::OnPaint() {
    CPaintDC dc(this);
    CRect rect;
    GetClientRect(&rect);
    if (rect.IsRectEmpty()) {
        return;
    }
    PaintBackdrop(dc, rect);
    if (m_caption.empty()) {
        return;
    }

    CFont* face = m_hover && m_fontHover.GetSafeHandle() != nullptr ? &m_fontHover
                  : (m_font.GetSafeHandle() != nullptr ? &m_font : nullptr);
    CFont* previous = face != nullptr ? dc.SelectObject(face) : nullptr;
    dc.SetBkMode(TRANSPARENT);

    CRect shadow = rect;
    shadow.OffsetRect(3, 2);
    dc.SetTextColor(RGB(0, 0, 0));
    dc.DrawTextA(m_caption.c_str(), static_cast<int>(m_caption.size()), &shadow, DT_RIGHT);

    dc.SetTextColor(m_captionColor);
    dc.DrawTextA(m_caption.c_str(), static_cast<int>(m_caption.size()), &rect, DT_RIGHT);
    if (previous != nullptr) {
        dc.SelectObject(previous);
    }
}

