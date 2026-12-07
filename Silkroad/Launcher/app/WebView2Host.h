#pragma once

#include "StdAfx.h"

#include <memory>
#include <string>

namespace launcher {

class CWebView2Host {
public:
    static std::unique_ptr<CWebView2Host> Create(CWnd* parent, const CRect& bounds,
                                                 const std::string& embedUrl,
                                                 const std::string& browserUrl);
    ~CWebView2Host();

    CWebView2Host(const CWebView2Host&) = delete;
    CWebView2Host& operator=(const CWebView2Host&) = delete;

    struct State;

private:
    CWebView2Host() = default;

    std::shared_ptr<State> m_state;
    HWND m_hwnd{nullptr};
};

} // namespace launcher