#include "WebView2Host.h"

#include <WebView2.h>
#include <wrl/client.h>
#include <wrl/event.h>

#include <filesystem>
#include <utility>

namespace launcher {

struct CWebView2Host::State {
    HWND hwnd{nullptr};
    std::wstring embedUrl;
    std::wstring browserUrl;
    Microsoft::WRL::ComPtr<ICoreWebView2Controller> controller;
    Microsoft::WRL::ComPtr<ICoreWebView2> webview;
    bool active{true};
    bool fallbackOpened{false};
};

namespace {

using Microsoft::WRL::Callback;
using Microsoft::WRL::ComPtr;

constexpr wchar_t kHostClassName[] = L"SroLauncherWebView2Host";

// The player checks the HTTP Referer to identify the embedder and shows
// "Error 153: video player configuration error" without one.  A top-level
// navigation of a desktop WebView has no embedding page, so the header is
// injected on the document request instead - the fix YouTube documents for
// WebView hosts (developers.google.com/youtube/terms/required-minimum-functionality).
// The value must NOT be a youtube.com origin: the embed refuses a page that
// claims to be YouTube itself with "Error 152-4: this video is unavailable".
// A reserved .invalid name can never resolve, so it identifies the launcher
// without borrowing anybody's domain.
constexpr wchar_t kEmbedReferer[] = L"https://silkroad-launcher.invalid/";
constexpr wchar_t kEmbedFilter[] = L"https://www.youtube.com/*";
constexpr wchar_t kRefererHeader[] = L"Referer";

void EnsureComInitialized() noexcept {
    static const HRESULT result = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    (void)result;
}

std::wstring Widen(const std::string& value) {
    if (value.empty()) {
        return {};
    }
    const int length = ::MultiByteToWideChar(CP_UTF8, 0, value.data(),
                                             static_cast<int>(value.size()), nullptr, 0);
    if (length <= 0) {
        return std::wstring(value.begin(), value.end());
    }
    std::wstring wide(static_cast<size_t>(length), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
                          wide.data(), length);
    return wide;
}

std::wstring UserDataFolder() {
    std::error_code error;
    std::filesystem::path root;
    wchar_t local[MAX_PATH]{};
    const DWORD length = ::GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
        root = local;
    } else {
        root = std::filesystem::temp_directory_path(error);
        if (error) {
            return {};
        }
    }
    root /= L"SilkroadLauncher\\WebView2";
    std::filesystem::create_directories(root, error);
    return error ? std::wstring() : root.wstring();
}

void OpenBrowser(const std::wstring& url) {
    if (url.empty()) {
        return;
    }
    ::ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void OpenFallback(CWebView2Host::State& state) {
    if (!state.active || state.fallbackOpened) {
        return;
    }
    state.fallbackOpened = true;
    OpenBrowser(state.browserUrl.empty() ? state.embedUrl : state.browserUrl);
}

LRESULT CALLBACK HostWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                            reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* state = reinterpret_cast<CWebView2Host::State*>(
        ::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_SIZE && state != nullptr && state->controller) {
        RECT bounds{};
        ::GetClientRect(hwnd, &bounds);
        state->controller->put_Bounds(bounds);
        return 0;
    }
    if (message == WM_ERASEBKGND) {
        return 1;
    }
    if (message == WM_NCDESTROY) {
        if (state != nullptr) {
            state->hwnd = nullptr;
        }
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
    }
    return ::DefWindowProcW(hwnd, message, wParam, lParam);
}

} // namespace

std::unique_ptr<CWebView2Host> CWebView2Host::Create(CWnd* parent, const CRect& bounds,
                                                     const std::string& embedUrl,
                                                     const std::string& browserUrl) {
    if (parent == nullptr || parent->GetSafeHwnd() == nullptr || embedUrl.empty()) {
        return nullptr;
    }
    EnsureComInitialized();

    WNDCLASSW windowClass{};
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = HostWndProc;
    windowClass.hInstance = ::GetModuleHandleW(nullptr);
    windowClass.hCursor = ::LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    windowClass.lpszClassName = kHostClassName;
    if (::RegisterClassW(&windowClass) == 0 && ::GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return nullptr;
    }

    std::unique_ptr<CWebView2Host> host(new CWebView2Host());
    host->m_state = std::make_shared<State>();
    host->m_state->embedUrl = Widen(embedUrl);
    host->m_state->browserUrl = Widen(browserUrl);

    const HWND hwnd = ::CreateWindowExW(
        0, kHostClassName, L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS,
        bounds.left, bounds.top, bounds.Width(), bounds.Height(), parent->GetSafeHwnd(),
        nullptr, windowClass.hInstance, host->m_state.get());
    if (hwnd == nullptr) {
        return nullptr;
    }
    host->m_hwnd = hwnd;
    host->m_state->hwnd = hwnd;

    const std::wstring userData = UserDataFolder();
    const HRESULT started = ::CreateCoreWebView2EnvironmentWithOptions(
        nullptr, userData.empty() ? nullptr : userData.c_str(), nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [state = host->m_state](HRESULT result,
                                    ICoreWebView2Environment* environment) -> HRESULT {
                if (!state->active) {
                    return S_OK;
                }
                if (FAILED(result) || environment == nullptr) {
                    OpenFallback(*state);
                    return S_OK;
                }
                environment->CreateCoreWebView2Controller(
                    state->hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [state](HRESULT controllerResult,
                                ICoreWebView2Controller* controller) -> HRESULT {
                            if (!state->active) {
                                if (controller != nullptr) {
                                    controller->Close();
                                }
                                return S_OK;
                            }
                            if (FAILED(controllerResult) || controller == nullptr) {
                                OpenFallback(*state);
                                return S_OK;
                            }
                            state->controller = controller;
                            if (FAILED(controller->get_CoreWebView2(&state->webview)) ||
                                !state->webview) {
                                OpenFallback(*state);
                                return S_OK;
                            }
                            RECT client{};
                            ::GetClientRect(state->hwnd, &client);
                            controller->put_Bounds(client);
                            controller->put_IsVisible(TRUE);
                            state->webview->add_WebResourceRequested(
                                Callback<ICoreWebView2WebResourceRequestedEventHandler>(
                                    [](ICoreWebView2*,
                                       ICoreWebView2WebResourceRequestedEventArgs* args)
                                        -> HRESULT {
                                        ComPtr<ICoreWebView2WebResourceRequest> request;
                                        if (SUCCEEDED(args->get_Request(&request)) &&
                                            request) {
                                            ComPtr<ICoreWebView2HttpRequestHeaders> headers;
                                            if (SUCCEEDED(request->get_Headers(&headers)) &&
                                                headers) {
                                                headers->SetHeader(kRefererHeader, kEmbedReferer);
                                            }
                                        }
                                        return S_OK;
                                    }).Get(),
                                nullptr);
                            state->webview->AddWebResourceRequestedFilter(
                                kEmbedFilter, COREWEBVIEW2_WEB_RESOURCE_CONTEXT_DOCUMENT);
                            state->webview->add_NewWindowRequested(
                                Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                                    [](ICoreWebView2*,
                                       ICoreWebView2NewWindowRequestedEventArgs* args)
                                        -> HRESULT {
                                        LPWSTR uri = nullptr;
                                        if (SUCCEEDED(args->get_Uri(&uri)) && uri != nullptr) {
                                            OpenBrowser(uri);
                                            ::CoTaskMemFree(uri);
                                        }
                                        args->put_Handled(TRUE);
                                        return S_OK;
                                    }).Get(),
                                nullptr);
                            state->webview->Navigate(state->embedUrl.c_str());
                            return S_OK;
                        }).Get());
                return S_OK;
            }).Get());
    if (FAILED(started)) {
        OpenFallback(*host->m_state);
    }
    return host;
}

CWebView2Host::~CWebView2Host() {
    if (!m_state) {
        return;
    }
    m_state->active = false;
    if (m_state->controller) {
        m_state->controller->Close();
        m_state->controller = nullptr;
    }
    m_state->webview = nullptr;
    if (m_hwnd != nullptr) {
        ::DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
    m_state->hwnd = nullptr;
}

} // namespace launcher