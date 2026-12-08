#pragma once

// Native File: Silkroad/Launcher/ui/LauncherControls.cpp (header companion)
// RTTI classes (vtable / primary override slot):
//   CProgress         0x00497564 / 0x004457B0
//   CImgScrollBar     0x004970CC / 0x004440A0
//   CImgComboBox      0x00496EB4 / 0x00443950
//   CImgStaticWnd     0x00497204 / slot 82
//   CBitmapCheckButton 0x0049665C / slot 82
//   CDivisionInfoButton 0x004967D4 / slot 82
//   CDlgHoverButton   0x00496B1C / slot 82
//   CToolBarButton    0x00498984 / slot 82

#include <afxwin.h>

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "DIB.h"

// Shared backdrop for controls that paint alpha bitmaps. A child window DC
// holds the dialog background but also the control's previous frame, so
// blending a translucent PNG straight onto it ghosts text and old plates.
// Repainting the background slice first gives AlphaBlend a clean surface.
class CImageBackdrop {
public:
    void SetBackdrop(const CDIB* image, CPoint origin) noexcept {
        m_backdrop = image;
        m_backdropOrigin = origin;
    }
    void ClearBackdrop() noexcept { m_backdrop = nullptr; }

protected:
    bool PaintBackdrop(CDC& dc, const CRect& client) const;

private:
    const CDIB* m_backdrop{nullptr};
    CPoint      m_backdropOrigin{0, 0};
};

class CLauncherImageControl : public CWnd {
public:
    CLauncherImageControl() noexcept = default;
    ~CLauncherImageControl() override = default;

    bool SetImage(const std::string& path);
    void SetImage(CDIB image);
    [[nodiscard]] const CDIB& Image() const noexcept { return m_image; }

protected:
    void DrawImage(CDC& dc, int32_t x, int32_t y, int32_t width, int32_t height);

    CDIB m_image;
};

class CProgress : public CWnd {
public:
    CProgress() noexcept = default;
    ~CProgress() override = default;

    void SetRange(int32_t minimum, int32_t maximum);
    void SetPos(int32_t position);
    // sub_445920: the gauge bitmap is stretched to the filled percentage.
    void SetGauge(CDIB gauge);
    // sub_445E00: custom caption; empty shows the native "NN%" text.
    void SetText(std::string text);
    [[nodiscard]] int32_t Position() const noexcept { return m_position; }
    [[nodiscard]] int32_t Percentage() const noexcept;
    [[nodiscard]] const std::string& Text() const noexcept { return m_text; }

    DECLARE_MESSAGE_MAP()
    afx_msg BOOL OnEraseBkgnd(CDC* dc);
    afx_msg void OnPaint();
    afx_msg void OnDestroy();

protected:
    CDIB        m_gauge;
    std::string m_text;
    int32_t     m_minimum{0};
    int32_t     m_maximum{100};
    int32_t     m_position{0};
};

// sub_444600: vertical image scroll bar. The up/down bitmaps hold three 16 px
// animation frames (normal, focus, pressed); the move bitmap is the thumb and
// the back bitmap paints the track.
class CImgScrollBar : public CWnd, public CImageBackdrop {
public:
    CImgScrollBar() noexcept = default;
    ~CImgScrollBar() override = default;

    void SetFrames(CDIB up, CDIB move, CDIB down, CDIB back);
    void SetRange(int32_t minimum, int32_t maximum);
    void SetPos(int32_t position);
    void SetLineStep(int32_t pixels) noexcept { m_lineStep = pixels; }
    void SetPageStep(int32_t pixels) noexcept { m_pageStep = pixels; }
    [[nodiscard]] int32_t Position() const noexcept { return m_position; }
    [[nodiscard]] int32_t PageStep() const noexcept { return m_pageStep; }

    DECLARE_MESSAGE_MAP()
    afx_msg int OnCreate(LPCREATESTRUCT lpCreateStruct);
    afx_msg void OnDestroy();
    afx_msg void OnLButtonDown(UINT flags, CPoint point);
    afx_msg void OnLButtonUp(UINT flags, CPoint point);
    afx_msg void OnMouseMove(UINT flags, CPoint point);
    afx_msg LRESULT OnMouseLeave(WPARAM, LPARAM);
    afx_msg BOOL OnSetCursor(CWnd* window, UINT hitTest, UINT message);
    afx_msg void OnPaint();
    afx_msg void OnTimer(UINT_PTR eventId);
    BOOL PreTranslateMessage(MSG* msg) override;

private:
    enum class Part : uint8_t { None, Up, Thumb, Down, TrackAbove, TrackBelow };

    [[nodiscard]] Part HitTestPart(CPoint point) const noexcept;
    [[nodiscard]] int32_t TrackLength() const noexcept;
    [[nodiscard]] int32_t ThumbTop() const noexcept;
    void ScrollBy(int32_t delta);
    void DrawFrame(CDC& dc, const CDIB& strip, uint32_t frames, uint32_t frame, int32_t x, int32_t y) const;

    CDIB    m_up;
    CDIB    m_move;
    CDIB    m_down;
    CDIB    m_back;
    int32_t m_minimum{0};
    int32_t m_maximum{100};
    int32_t m_position{0};
    int32_t m_lineStep{19};
    int32_t m_pageStep{100};
    bool    m_dragging{false};
    int32_t m_dragOffset{0};
    Part    m_hovered{Part::None};
    bool    m_trackingLeave{false};
};

class CImgComboBox : public CComboBox, public CImageBackdrop {
public:
    CImgComboBox() noexcept = default;
    ~CImgComboBox() override = default;

    void SetImages(CDIB normal, CDIB focus = {}, CDIB down = {}) {
        m_normal = std::move(normal);
        m_focus = std::move(focus);
        m_down = std::move(down);
        Invalidate();
    }

    // new_scroll_down.dat: normal / pressed / focus frames, in that order.
    void SetArrow(CDIB normal, CDIB pressed = {}, CDIB focus = {}) {
        m_arrowNormal = std::move(normal);
        m_arrowPressed = std::move(pressed);
        m_arrowFocus = std::move(focus);
        Invalidate();
    }

    void SetFontObject(CFont* font) noexcept {
        m_font = font;
        if (m_hWnd != nullptr && font != nullptr && font->GetSafeHandle() != nullptr) {
            // sub_4431C0: WM_SETFONT with redraw, which also fixes the closed
            // combo height the system derives from the font.
            ::SendMessageA(m_hWnd, WM_SETFONT,
                           reinterpret_cast<WPARAM>(font->GetSafeHandle()), TRUE);
        }
        Invalidate();
    }

    DECLARE_MESSAGE_MAP()
    afx_msg void OnDestroy();
    afx_msg void OnLButtonDown(UINT flags, CPoint point);
    afx_msg void OnLButtonUp(UINT flags, CPoint point);
    afx_msg void OnMouseMove(UINT flags, CPoint point);
    afx_msg LRESULT OnMouseLeave(WPARAM, LPARAM);
    afx_msg BOOL OnEraseBkgnd(CDC* dc);
    afx_msg void OnPaint();

protected:
    CDIB  m_normal;
    CDIB  m_focus;
    CDIB  m_down;
    CDIB  m_arrowNormal;
    CDIB  m_arrowPressed;
    CDIB  m_arrowFocus;
    CFont* m_font{nullptr};
    uint8_t m_state{0};  // 0 normal, 1 focus, 2 pressed
    bool m_trackingLeave{false};
};

class CImgStaticWnd : public CStatic {
public:
    CImgStaticWnd() noexcept = default;
    ~CImgStaticWnd() override = default;

    // sub_4451B0: the row shows a slice of the launcher background, swaps in
    // update_focus.dat while the pointer is over it, and update_select.dat while
    // it is the selected headline.
    void SetImages(CDIB background, CDIB focus, CDIB selected);
    // sub_444D60: parent-relative origin of the background slice.
    void SetSliceOrigin(CPoint origin) noexcept { m_sliceOrigin = origin; }
    // sub_444600: row index reported to the parent with 0x471.
    void SetRowIndex(uint8_t index) noexcept { m_rowIndex = index; }
    // sub_455C04: caption drawn by sub_444E80.
    void SetRowText(std::string text);
    void SetSelected(bool selected);
    [[nodiscard]] bool Selected() const noexcept { return m_selected; }
    // ImgStaticWnd.h:69 m_bImageOnly at +0xD4, read by ImgStaticWnd.cpp:152: the
    // control blits m_background and returns, without the text and plate path.
    // The review picture uses it.
    void SetImageOnly(bool imageOnly) noexcept { m_imageOnly = imageOnly; }

    DECLARE_MESSAGE_MAP()
    afx_msg BOOL OnEraseBkgnd(CDC* dc);
    afx_msg void OnPaint();
    afx_msg void OnDestroy();
    afx_msg BOOL OnSetCursor(CWnd* window, UINT hitTest, UINT message);
    afx_msg void OnMouseMove(UINT flags, CPoint point);
    afx_msg void OnLButtonUp(UINT flags, CPoint point);
    afx_msg LRESULT OnSelectState(WPARAM wParam, LPARAM);

protected:
    CDIB        m_background;
    CDIB        m_focus;
    CDIB        m_selection;
    CPoint      m_sliceOrigin{0, 0};
    uint8_t     m_rowIndex{0};
    std::string m_text;
    bool        m_selected{false};
    bool        m_hovered{false};
    bool        m_imageOnly{false};
};

class CBitmapCheckButton : public CButton, public CImageBackdrop {
public:
    CBitmapCheckButton() noexcept = default;
    ~CBitmapCheckButton() override = default;

    void SetChecked(bool checked) noexcept { m_checked = checked; Invalidate(TRUE); }
    void SetImages(CDIB normal, CDIB checked) {
        m_normal = std::move(normal);
        m_checkedImage = std::move(checked);
        Invalidate();
    }
    // sub_442170: two boxes form a pair; checking either one clears the other.
    void SetPartner(CBitmapCheckButton* partner) noexcept { m_partner = partner; }
    [[nodiscard]] bool Checked() const noexcept { return m_checked; }

    DECLARE_MESSAGE_MAP()
    afx_msg void OnPaint();
    afx_msg void OnClicked();

protected:
    CDIB   m_normal;
    CDIB   m_checkedImage;
    bool   m_checked{false};
    CBitmapCheckButton* m_partner{nullptr};
};

class CDivisionInfoButton : public CButton, public CImageBackdrop {
public:
    CDivisionInfoButton() noexcept = default;
    ~CDivisionInfoButton() override = default;

    void SetRow(uint8_t row, std::string title, int32_t ping, std::string condition) {
        m_row = row;
        m_title = std::move(title);
        m_ping = ping;
        m_condition = std::move(condition);
        Invalidate();
    }
    void SetSelected(bool selected) { m_selected = selected; Invalidate(); }
    void SetImages(CDIB normal, CDIB selection) {
        m_normal = std::move(normal);
        m_selection = std::move(selection);
        Invalidate();
    }

    DECLARE_MESSAGE_MAP()
    afx_msg void OnLButtonUp(UINT flags, CPoint point);
    afx_msg void OnPaint();

protected:
    uint8_t     m_row{0};
    std::string m_title;
    std::string m_condition;
    int32_t     m_ping{-1};
    bool        m_selected{false};
    CDIB        m_normal;
    CDIB        m_selection;
};

class CDlgHoverButton : public CButton, public CImageBackdrop {
public:
    CDlgHoverButton() noexcept = default;
    ~CDlgHoverButton() override = default;

    void SetImages(CDIB normal, CDIB focus, CDIB pressed = {}) {
        m_normal = std::move(normal); m_focus = std::move(focus); m_pressedImage = std::move(pressed); Invalidate();
    }

    DECLARE_MESSAGE_MAP()
    afx_msg BOOL OnEraseBkgnd(CDC* dc);
    afx_msg void OnLButtonDown(UINT flags, CPoint point);
    afx_msg void OnLButtonUp(UINT flags, CPoint point);
    afx_msg void OnMouseMove(UINT flags, CPoint point);
    afx_msg LRESULT OnMouseLeave(WPARAM, LPARAM);
    afx_msg void OnPaint();

protected:
    bool m_hover{false};
    bool m_pressed{false};
    CDIB m_normal;
    CDIB m_focus;
    CDIB m_pressedImage;
};

// ToolBarButton.cpp:130-133 forwards the press to the manager with the button
// index. Here the button posts this message to its parent instead (the manager
// and the dialog are one class in this build). A private message rather than
// WM_COMMAND: the button is created with control id 0 exactly as the reference
// creates it (ToolBarManager.cpp:53), and a BN_CLICKED carrying id 0 never
// reaches an ON_BN_CLICKED(0) handler - verified live, the notification is
// dropped on the way. Reflection on the button itself has no id in it, which is
// why the reference uses it. Free slot next to the dialog's 0x13F0-0x13FB range.
inline constexpr UINT kToolBarButtonClickedMessage = 0x13FC;

class CToolBarButton : public CButton, public CImageBackdrop {
public:
    CToolBarButton() noexcept = default;
    ~CToolBarButton() override = default;

    // ToolBarButton.cpp:29-34: the button carries its index, and both the hover
    // and the tracking flags start cleared.
    void SetIndex(uint8_t index) noexcept { m_index = index; }
    [[nodiscard]] uint8_t Index() const noexcept { return m_index; }

    // ToolBarButton.cpp:19-23: the caption is a code-page-949 literal, and the
    // shadow is the same string drawn black at +3/+2. The colour is the
    // reference's TEXT_COLOR_0 for buttons 0 and 1.
    void SetCaption(std::string text, COLORREF color) {
        m_caption = std::move(text);
        m_captionColor = color;
        Invalidate();
    }

    // ToolBarButton.cpp:63-67: two faces, both FW_SEMIBOLD at 12x6 in the
    // launcher's own face; the hover one is underlined (fdwUnderline, the
    // seventh CreateFontA argument), not italic.
    void SetFontFace(std::string face);

    DECLARE_MESSAGE_MAP()
    afx_msg BOOL OnEraseBkgnd(CDC* dc);
    afx_msg void OnMouseMove(UINT flags, CPoint point);
    afx_msg void OnBnClicked();
    afx_msg LRESULT OnMouseHover(WPARAM, LPARAM);
    afx_msg LRESULT OnMouseLeave(WPARAM, LPARAM);
    afx_msg BOOL OnSetCursor(CWnd* window, UINT hitTest, UINT message);
    afx_msg void OnPaint();

protected:
    uint8_t    m_index{0};
    bool       m_hover{false};
    std::string m_caption;
    COLORREF   m_captionColor{RGB(0xE6, 0xFF, 0x82)};
    CFont      m_font;
    CFont      m_fontHover;
};

