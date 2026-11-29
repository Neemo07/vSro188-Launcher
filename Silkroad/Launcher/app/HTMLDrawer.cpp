// Native File: Silkroad/Launcher/app/HTMLDrawer.cpp
// Anchors: 0x0044E120 (CHTMLDrawer slot 0), 0x00454FD0 (UIC_STT_FONTNAME loader),
//          0x0044B150 (text-string lookup).

#include "HTMLDrawer.h"

#include "Managers.h"

#include <algorithm>
#include <cstring>

namespace {

std::string Lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(::tolower(c));
    });
    return value;
}

} // namespace

bool CHTMLFont::Create(const std::string& face, int32_t height, int32_t weight) {
    // The text table stores UTF-8, so the face name needs a real conversion.
    std::wstring wideFace;
    if (!face.empty()) {
        const int length = MultiByteToWideChar(CP_UTF8, 0, face.c_str(), static_cast<int>(face.size()),
                                              nullptr, 0);
        if (length > 0) {
            wideFace.resize(static_cast<size_t>(length));
            MultiByteToWideChar(CP_UTF8, 0, face.c_str(), static_cast<int>(face.size()),
                                wideFace.data(), length);
        }
    }
    if (wideFace.empty()) {
        wideFace = L"System";
    }
    // The native drawer asks for a character height, so the request is negative:
    // Arial at -16 yields an 18 px cell plus 1 px external leading, the 19 px
    // article line pitch measured in the shipped launcher.
    HFONT created = CreateFontW(-height, 0, 0, 0, weight, 0, 0, 0,
                                DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                DEFAULT_PITCH | FF_DONTCARE, wideFace.c_str());
    if (!created) {
        return false;
    }
    m_font.DeleteObject();
    m_font.Attach(created);
    return true;
}

void CMStream::Reset() {
    m_data.clear();
}

void CMStream::Write(const void* data, size_t bytes) {
    if (!data || bytes == 0) {
        return;
    }
    const auto* p = static_cast<const std::byte*>(data);
    m_data.insert(m_data.end(), p, p + bytes);
}

bool CHTMLDrawer::Parse(const std::string& html) {
    m_atoms.clear();
    // sub_454FD0: the drawer face comes from UIC_STT_FONTNAME in the launcher
    // text table (Arial in the shipped data).
    // The article body is set smaller than the dialog font: the shipped page
    // fits eleven "Test" words in 281 px, an Arial -12 advance.
    m_defaultFont.Create(LauncherTextStrings().Resolve("UIC_STT_FONTNAME"), 12);

    size_t pos = 0;
    while (pos < html.size()) {
        const size_t lt = html.find('<', pos);
        if (lt == std::string::npos) {
            CHTMLAtom atom;
            atom.kind = CHTMLAtom::Kind::Text;
            atom.text = html.substr(pos);
            if (!atom.text.empty()) {
                m_atoms.push_back(std::move(atom));
            }
            break;
        }
        if (lt > pos) {
            CHTMLAtom atom;
            atom.kind = CHTMLAtom::Kind::Text;
            atom.text = html.substr(pos, lt - pos);
            m_atoms.push_back(std::move(atom));
        }
        const size_t gt = html.find('>', lt + 1);
        if (gt == std::string::npos) {
            break;
        }
        const std::string tag = Lower(html.substr(lt + 1, gt - lt - 1));
        CHTMLAtom atom;
        if (tag == "br" || tag == "br/") {
            atom.kind = CHTMLAtom::Kind::Break;
        } else if (tag.rfind("img ", 0) == 0) {
            atom.kind = CHTMLAtom::Kind::Image;
            const size_t quote = tag.find('"');
            if (quote != std::string::npos) {
                const size_t endQuote = tag.find('"', quote + 1);
                if (endQuote != std::string::npos) {
                    atom.link = tag.substr(quote + 1, endQuote - quote - 1);
                }
            }
        } else if (tag.rfind("a ", 0) == 0) {
            const size_t quote = tag.find('"');
            if (quote != std::string::npos) {
                const size_t endQuote = tag.find('"', quote + 1);
                if (endQuote != std::string::npos) {
                    atom.link = tag.substr(quote + 1, endQuote - quote - 1);
                    atom.kind = CHTMLAtom::Kind::Link;
                }
            }
        }
        if (atom.kind != CHTMLAtom::Kind::Text) {
            m_atoms.push_back(std::move(atom));
        }
        pos = gt + 1;
    }
    return true;
}

void CHTMLDrawer::Layout(int32_t width) {
    // The shipped launcher lays article text out on a fixed 19 px pitch; the
    // 12 px face only drives the glyph advances.
    constexpr int32_t lineHeight = 19;
    HDC screen = ::GetDC(nullptr);
    if (m_defaultFont.Handle()) {
        ::SelectObject(screen, m_defaultFont.Handle());
    }
    m_lineHeight = lineHeight;
    auto measure = [screen](const std::string& text) {
        if (text.empty()) {
            return 0;
        }
        SIZE size{};
        ::GetTextExtentPoint32A(screen, text.c_str(), static_cast<int>(text.size()), &size);
        return static_cast<int32_t>(size.cx);
    };

    std::vector<CHTMLAtom> laid;
    std::string line;
    int32_t lineWidth = 0;
    int32_t y = 0;
    auto flushLine = [&]() {
        if (line.empty()) {
            return;
        }
        CHTMLAtom atom;
        atom.kind = CHTMLAtom::Kind::Text;
        atom.text = line;
        atom.rect = CRect(0, y, lineWidth, y + lineHeight);
        laid.push_back(std::move(atom));
        line.clear();
        lineWidth = 0;
        y += lineHeight;
    };

    for (const auto& atom : m_atoms) {
        if (atom.kind == CHTMLAtom::Kind::Break) {
            if (line.empty()) {
                y += lineHeight;
            } else {
                flushLine();
            }
            continue;
        }
        if (atom.kind == CHTMLAtom::Kind::Link) {
            flushLine();
            CHTMLAtom link = atom;
            const int32_t linkWidth = measure(link.text);
            link.rect = CRect(0, y, linkWidth, y + lineHeight);
            laid.push_back(std::move(link));
            y += lineHeight;
            continue;
        }
        size_t pos = 0;
        while (pos < atom.text.size()) {
            const size_t space = atom.text.find(' ', pos);
            const std::string word = atom.text.substr(
                pos, space == std::string::npos ? std::string::npos : space - pos);
            if (!word.empty()) {
                const int32_t wordWidth = measure(word);
                const int32_t gap = line.empty() ? 0 : measure(" ");
                if (!line.empty() && lineWidth + gap + wordWidth > width) {
                    flushLine();
                }
                if (!line.empty()) {
                    line += ' ';
                    lineWidth += gap;
                }
                line += word;
                lineWidth += wordWidth;
            }
            pos = (space == std::string::npos) ? atom.text.size() : space + 1;
        }
    }
    flushLine();
    ::ReleaseDC(nullptr, screen);
    m_atoms = std::move(laid);
}

void CHTMLDrawer::Draw(CDC& dc, const CRect& bounds, int32_t offsetY) {
    const int saved = dc.SaveDC();
    dc.IntersectClipRect(bounds);
    dc.SetBkMode(TRANSPARENT);
    if (m_defaultFont.Handle()) {
        dc.SelectObject(m_defaultFont.Handle());
    }
    for (const auto& atom : m_atoms) {
        if (atom.kind == CHTMLAtom::Kind::Text || atom.kind == CHTMLAtom::Kind::Link) {
            CRect rect = atom.rect;
            rect.OffsetRect(bounds.left, bounds.top - offsetY);
            dc.DrawTextA(atom.text.c_str(), static_cast<int>(atom.text.size()), &rect, DT_LEFT | DT_TOP);
        }
    }
    dc.RestoreDC(saved);
}

int32_t CHTMLDrawer::ContentHeight() const noexcept {
    int32_t bottom = 0;
    for (const auto& atom : m_atoms) {
        bottom = std::max(bottom, static_cast<int32_t>(atom.rect.bottom));
    }
    return bottom;
}

bool CHTMLDrawer::HitTest(CPoint point, std::string& linkOut) const {
    for (const auto& atom : m_atoms) {
        if (atom.kind != CHTMLAtom::Kind::Link || atom.link.empty()) {
            continue;
        }
        if (atom.rect.PtInRect(point)) {
            linkOut = atom.link;
            return true;
        }
    }
    return false;
}
