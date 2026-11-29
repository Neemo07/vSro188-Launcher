#pragma once

// Native File: Silkroad/Launcher/app/HTMLDrawer.cpp (header companion)
// RTTI classes: CHTMLAtom (0x0049? base CObject), CHTMLDrawer (vtable 0x0049771C),
// CHTMLFont, CMStream (vtable slot 0 = 0x0044E120 drawer).

#include <afxwin.h>

#include <cstdint>
#include <string>
#include <vector>

class CHTMLAtom {
public:
    enum class Kind : uint8_t { Text, Link, Image, Break };

    CHTMLAtom() noexcept = default;
    ~CHTMLAtom() = default;

    Kind    kind{Kind::Text};
    std::string text;
    std::string link;
    CRect       rect{};
};

class CHTMLFont {
public:
    CHTMLFont() noexcept = default;
    ~CHTMLFont() = default;

    bool Create(const std::string& face, int32_t height, int32_t weight = FW_NORMAL);
    HFONT Handle() const noexcept { return static_cast<HFONT>(m_font.GetSafeHandle()); }

private:
    CFont m_font;
};

class CMStream {
public:
    CMStream() noexcept = default;
    virtual ~CMStream() = default;

    void Reset();
    void Write(const void* data, size_t bytes);
    [[nodiscard]] size_t Size() const noexcept { return m_data.size(); }
    [[nodiscard]] const std::vector<std::byte>& Data() const noexcept { return m_data; }

private:
    std::vector<std::byte> m_data;
};

class CHTMLDrawer {
public:
    CHTMLDrawer() noexcept = default;
    virtual ~CHTMLDrawer() = default;

    bool Parse(const std::string& html);
    void Layout(int32_t width);
    void Draw(CDC& dc, const CRect& bounds, int32_t offsetY = 0);
    bool HitTest(CPoint point, std::string& linkOut) const;

    [[nodiscard]] const std::vector<CHTMLAtom>& Atoms() const noexcept { return m_atoms; }
    // Line pitch comes from the drawer font: tmHeight + tmExternalLeading.
    [[nodiscard]] int32_t LineHeight() const noexcept { return m_lineHeight; }
    // Bottom of the laid-out text, i.e. the scrollable content height.
    [[nodiscard]] int32_t ContentHeight() const noexcept;

private:
    std::vector<CHTMLAtom> m_atoms;
    CHTMLFont              m_defaultFont;
    int32_t                m_lineHeight{18};
};
