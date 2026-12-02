#include "EditorWindow.h"

#include "LauncherEntries.h"

#include <windows.h>
#include <commdlg.h>

#include <algorithm>
#include <climits>
#include <cstddef>
#include <exception>
#include <string>
#include <utility>
#include <vector>

namespace pk2tool {
namespace {

constexpr char kTitle[] = "Silkroad PK2 Editor";
constexpr char kWindowClass[] = "SilkroadPK2ipinputWindow";
constexpr char kPromptClass[] = "SilkroadPK2ipinputPrompt";

constexpr int kIdPath = 100;
constexpr int kIdBrowse = 101;
constexpr int kIdDivisionList = 110;
constexpr int kIdAddDivision = 111;
constexpr int kIdDelDivision = 112;
constexpr int kIdAddressList = 120;
constexpr int kIdAddAddress = 121;
constexpr int kIdDelAddress = 122;
constexpr int kIdContentId = 130;
constexpr int kIdVersion = 131;
constexpr int kIdPort = 132;
constexpr int kIdSave = 140;
constexpr int kIdReload = 141;
constexpr int kIdCancel = 142;
constexpr int kIdStatus = 150;

constexpr size_t kNoDivision = static_cast<size_t>(-1);

struct Editor {
    HWND window{};
    HWND pathLabel{};
    HWND path{};
    HWND browse{};
    HWND divisionGroup{};
    HWND divisionBox{};
    HWND addDivision{};
    HWND delDivision{};
    HWND addressGroup{};
    HWND addressBox{};
    HWND addAddress{};
    HWND delAddress{};
    HWND contentLabel{};
    HWND content{};
    HWND versionLabel{};
    HWND version{};
    HWND portLabel{};
    HWND port{};
    HWND save{};
    HWND reload{};
    HWND cancel{};
    HWND status{};
    HFONT font{};

    std::filesystem::path archive;
    bool loaded{};
    std::vector<Division> divisions;
    size_t current{kNoDivision};
};

struct Prompt {
    HWND window{};
    HWND edit{};
    HWND ok{};
    HWND cancel{};
    std::string label;
    std::string text;
    bool accepted{};
};

WNDPROC g_promptEditProc = nullptr;

bool IsPlainAscii(const std::string& text, size_t maxLength) {
    if (text.empty() || text.size() > maxLength) {
        return false;
    }
    for (const char ch : text) {
        const auto value = static_cast<unsigned char>(ch);
        if (value < 0x20 || value > 0x7E) {
            return false;
        }
    }
    return true;
}

std::string TrimSpace(std::string text) {
    const auto space = [](char ch) {
        return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\v' || ch == '\f';
    };
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && space(text[begin])) {
        ++begin;
    }
    while (end > begin && space(text[end - 1])) {
        --end;
    }
    return text.substr(begin, end - begin);
}

std::string WindowText(HWND control) {
    const int length = ::GetWindowTextLengthA(control);
    if (length <= 0) {
        return {};
    }
    std::string text(static_cast<size_t>(length), '\0');
    ::GetWindowTextA(control, text.data(), length + 1);
    return text;
}

void SetControlText(HWND control, const std::string& text) {
    ::SetWindowTextA(control, text.c_str());
}

void SetStatus(Editor& editor, const std::string& text) {
    SetControlText(editor.status, text);
}

void ShowError(HWND owner, const std::string& message) {
    ::MessageBoxA(owner, message.c_str(), kTitle, MB_OK | MB_ICONERROR);
}

void ShowInfo(HWND owner, const std::string& message) {
    ::MessageBoxA(owner, message.c_str(), kTitle, MB_OK | MB_ICONINFORMATION);
}

bool Confirm(HWND owner, const std::string& message) {
    return ::MessageBoxA(owner, message.c_str(), kTitle, MB_YESNO | MB_ICONQUESTION) == IDYES;
}

HWND CreateControl(const Editor& editor, const char* cls, const char* text, DWORD style,
                   int id) {
    HWND control = ::CreateWindowExA(0, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0,
                                     editor.window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                     ::GetModuleHandleA(nullptr), nullptr);
    if (control && editor.font) {
        ::SendMessageA(control, WM_SETFONT, reinterpret_cast<WPARAM>(editor.font), TRUE);
    }
    return control;
}

void CreateControls(Editor& editor) {
    editor.font = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));
    editor.pathLabel = CreateControl(editor, "STATIC", "PK2 Path :", SS_LEFT, 0);
    editor.path = CreateControl(editor, "EDIT", "",
                                WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, kIdPath);
    editor.browse = CreateControl(editor, "BUTTON", "...", BS_PUSHBUTTON | WS_TABSTOP, kIdBrowse);
    editor.divisionGroup = CreateControl(editor, "BUTTON", "Division",
                                        BS_GROUPBOX, 0);
    editor.divisionBox = CreateControl(editor, "LISTBOX", "",
                                       WS_BORDER | WS_VSCROLL | WS_TABSTOP | LBS_NOTIFY |
                                           LBS_NOINTEGRALHEIGHT,
                                       kIdDivisionList);
    editor.addDivision = CreateControl(editor, "BUTTON", "Add", BS_PUSHBUTTON | WS_TABSTOP,
                                       kIdAddDivision);
    editor.delDivision = CreateControl(editor, "BUTTON", "Del", BS_PUSHBUTTON | WS_TABSTOP,
                                       kIdDelDivision);
    editor.addressGroup = CreateControl(editor, "BUTTON", "Division URL (gateway address)",
                                        BS_GROUPBOX, 0);
    editor.addressBox = CreateControl(editor, "LISTBOX", "",
                                      WS_BORDER | WS_VSCROLL | WS_TABSTOP |
                                          LBS_NOINTEGRALHEIGHT,
                                      kIdAddressList);
    editor.addAddress = CreateControl(editor, "BUTTON", "Add", BS_PUSHBUTTON | WS_TABSTOP,
                                      kIdAddAddress);
    editor.delAddress = CreateControl(editor, "BUTTON", "Del", BS_PUSHBUTTON | WS_TABSTOP,
                                      kIdDelAddress);
    editor.contentLabel = CreateControl(editor, "STATIC", "Content ID :", SS_LEFT, 0);
    editor.content = CreateControl(editor, "EDIT", "",
                                   WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP,
                                   kIdContentId);
    editor.versionLabel = CreateControl(editor, "STATIC", "Version :", SS_LEFT, 0);
    editor.version = CreateControl(editor, "EDIT", "",
                                   WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, kIdVersion);
    editor.portLabel = CreateControl(editor, "STATIC", "Port :", SS_RIGHT, 0);
    editor.port = CreateControl(editor, "EDIT", "",
                                WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, kIdPort);
    editor.save = CreateControl(editor, "BUTTON", "Save", BS_PUSHBUTTON | WS_TABSTOP, kIdSave);
    editor.reload = CreateControl(editor, "BUTTON", "Reload", BS_PUSHBUTTON | WS_TABSTOP,
                                  kIdReload);
    editor.cancel = CreateControl(editor, "BUTTON", "Cancel", BS_PUSHBUTTON | WS_TABSTOP,
                                  kIdCancel);
    editor.status = CreateControl(editor, "STATIC", "Open an archive to begin.",
                                  SS_LEFT | SS_CENTERIMAGE | WS_BORDER, kIdStatus);
}

void Layout(Editor& editor) {
    RECT client{};
    ::GetClientRect(editor.window, &client);
    const int width = client.right;
    const int height = client.bottom;
    if (width <= 0 || height <= 0) {
        return;
    }
    constexpr int kMargin = 10;
    constexpr int kGap = 6;
    constexpr int kLabelWidth = 78;
    constexpr int kRowHeight = 24;
    constexpr int kButtonWidth = 34;

    int y = kMargin;
    ::MoveWindow(editor.pathLabel, kMargin, y + 3, kLabelWidth, 18, TRUE);
    const int browseX = width - kMargin - kButtonWidth;
    const int editX = kMargin + kLabelWidth + 4;
    ::MoveWindow(editor.path, editX, y, browseX - kGap - editX, kRowHeight, TRUE);
    ::MoveWindow(editor.browse, browseX, y, kButtonWidth, kRowHeight, TRUE);
    y += kRowHeight + kGap;

    constexpr int kStatusHeight = 26;
    constexpr int kActionsHeight = 28;
    const int statusY = height - kMargin - kStatusHeight;
    const int actionsY = statusY - kGap - kActionsHeight;
    const int fieldsY = actionsY - kGap - 58;

    const int listsWidth = width - kMargin * 2;
    const int half = (listsWidth - kGap) / 2;
    const int listsHeight = fieldsY - kGap - y;
    ::MoveWindow(editor.divisionGroup, kMargin, y, half, listsHeight, TRUE);
    ::MoveWindow(editor.addressGroup, kMargin + half + kGap, y, listsWidth - half - kGap,
                 listsHeight, TRUE);

    constexpr int kInset = 8;
    constexpr int kGroupTitle = 18;
    const int listHeight = listsHeight - kGroupTitle - kGap - kRowHeight - 8;
    const int listY = y + kGroupTitle;
    ::MoveWindow(editor.divisionBox, kMargin + kInset, listY, half - kInset * 2, listHeight,
                 TRUE);
    ::MoveWindow(editor.addDivision, kMargin + kInset, listY + listHeight + kGap, 70,
                 kRowHeight, TRUE);
    ::MoveWindow(editor.delDivision, kMargin + half - kInset - 70, listY + listHeight + kGap,
                 70, kRowHeight, TRUE);
    const int rightX = kMargin + half + kGap;
    const int rightWidth = listsWidth - half - kGap;
    ::MoveWindow(editor.addressBox, rightX + kInset, listY, rightWidth - kInset * 2,
                 listHeight, TRUE);
    ::MoveWindow(editor.addAddress, rightX + kInset, listY + listHeight + kGap, 70,
                 kRowHeight, TRUE);
    ::MoveWindow(editor.delAddress, rightX + rightWidth - kInset - 70,
                 listY + listHeight + kGap, 70, kRowHeight, TRUE);

    ::MoveWindow(editor.contentLabel, kMargin, fieldsY + 3, 80, 18, TRUE);
    ::MoveWindow(editor.content, kMargin + 86, fieldsY, 70, kRowHeight, TRUE);
    const int secondRow = fieldsY + 30;
    ::MoveWindow(editor.versionLabel, kMargin, secondRow + 3, 78, 18, TRUE);
    ::MoveWindow(editor.version, kMargin + 86, secondRow, 90, kRowHeight, TRUE);
    ::MoveWindow(editor.portLabel, kMargin + 200, secondRow + 3, 60, 18, TRUE);
    ::MoveWindow(editor.port, kMargin + 260, secondRow, 90, kRowHeight, TRUE);

    ::MoveWindow(editor.save, kMargin, actionsY, 100, kActionsHeight, TRUE);
    ::MoveWindow(editor.reload, kMargin + 106, actionsY, 100, kActionsHeight, TRUE);
    ::MoveWindow(editor.cancel, width - kMargin - 100, actionsY, 100, kActionsHeight, TRUE);
    ::MoveWindow(editor.status, kMargin, statusY, width - kMargin * 2, kStatusHeight, TRUE);
}

void RefreshAddresses(Editor& editor) {
    ::SendMessageA(editor.addressBox, LB_RESETCONTENT, 0, 0);
    if (editor.current >= editor.divisions.size()) {
        return;
    }
    for (const std::string& address : editor.divisions[editor.current].addresses) {
        ::SendMessageA(editor.addressBox, LB_ADDSTRING, 0,
                       reinterpret_cast<LPARAM>(address.c_str()));
    }
}

void RefreshDivisions(Editor& editor) {
    ::SendMessageA(editor.divisionBox, LB_RESETCONTENT, 0, 0);
    for (const Division& division : editor.divisions) {
        ::SendMessageA(editor.divisionBox, LB_ADDSTRING, 0,
                       reinterpret_cast<LPARAM>(division.name.c_str()));
    }
    if (editor.current < editor.divisions.size()) {
        ::SendMessageA(editor.divisionBox, LB_SETCURSEL, editor.current, 0);
    }
    RefreshAddresses(editor);
}

LRESULT CALLBACK PromptEditProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_KEYDOWN && (wparam == VK_RETURN || wparam == VK_ESCAPE)) {
        ::PostMessageA(::GetParent(hwnd), WM_COMMAND,
                       wparam == VK_RETURN ? IDOK : IDCANCEL, 0);
        return 0;
    }
    return ::CallWindowProcA(g_promptEditProc, hwnd, message, wparam, lparam);
}

LRESULT CALLBACK PromptProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    Prompt* prompt = reinterpret_cast<Prompt*>(::GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTA*>(lparam);
        prompt = static_cast<Prompt*>(create->lpCreateParams);
        prompt->window = hwnd;
        ::SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(prompt));
    }
    if (!prompt) {
        return ::DefWindowProcA(hwnd, message, wparam, lparam);
    }
    switch (message) {
        case WM_CREATE: {
            const HFONT font = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));
            HWND label = ::CreateWindowExA(0, "STATIC", prompt->label.c_str(),
                                           WS_CHILD | WS_VISIBLE | SS_LEFT, 12, 10, 416, 34,
                                           hwnd, nullptr, ::GetModuleHandleA(nullptr), nullptr);
            prompt->edit = ::CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
                                             WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                                 ES_AUTOHSCROLL,
                                             12, 48, 416, 24, hwnd,
                                             reinterpret_cast<HMENU>(static_cast<INT_PTR>(1001)),
                                             ::GetModuleHandleA(nullptr), nullptr);
            prompt->ok = ::CreateWindowExA(0, "BUTTON", "OK",
                                           WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                               BS_DEFPUSHBUTTON,
                                           336, 84, 92, 26, hwnd,
                                           reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDOK)),
                                           ::GetModuleHandleA(nullptr), nullptr);
            prompt->cancel = ::CreateWindowExA(0, "BUTTON", "Cancel",
                                               WS_CHILD | WS_VISIBLE | WS_TABSTOP, 238, 84, 92,
                                               26, hwnd,
                                               reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDCANCEL)),
                                               ::GetModuleHandleA(nullptr), nullptr);
            for (HWND control : {label, prompt->edit, prompt->ok, prompt->cancel}) {
                ::SendMessageA(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
            }
            g_promptEditProc = reinterpret_cast<WNDPROC>(::SetWindowLongPtrA(
                prompt->edit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(&PromptEditProc)));
            ::SetWindowTextA(prompt->edit, prompt->text.c_str());
            ::SetFocus(prompt->edit);
            ::SendMessageA(prompt->edit, EM_SETSEL, 0, -1);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wparam) == IDOK) {
                prompt->text = WindowText(prompt->edit);
                prompt->accepted = true;
                ::DestroyWindow(hwnd);
                return 0;
            }
            if (LOWORD(wparam) == IDCANCEL) {
                ::DestroyWindow(hwnd);
                return 0;
            }
            break;
        case WM_CLOSE:
            ::DestroyWindow(hwnd);
            return 0;
        default:
            break;
    }
    return ::DefWindowProcA(hwnd, message, wparam, lparam);
}

bool AskText(HWND owner, const char* title, const char* label, std::string& value) {
    Prompt prompt;
    prompt.label = label;
    ::EnableWindow(owner, FALSE);
    HWND window = ::CreateWindowExA(WS_EX_DLGMODALFRAME, kPromptClass, title,
                                    WS_POPUP | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT,
                                    CW_USEDEFAULT, 456, 152, owner, nullptr,
                                    ::GetModuleHandleA(nullptr), &prompt);
    bool accepted = false;
    if (window) {
        RECT ownerRect{};
        RECT rect{};
        ::GetWindowRect(owner, &ownerRect);
        ::GetWindowRect(window, &rect);
        const int x = ownerRect.left + (ownerRect.right - ownerRect.left -
                                        (rect.right - rect.left)) / 2;
        const int y = ownerRect.top + (ownerRect.bottom - ownerRect.top -
                                       (rect.bottom - rect.top)) / 2;
        ::SetWindowPos(window, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
        ::ShowWindow(window, SW_SHOW);
        ::SetFocus(prompt.edit);
        MSG message{};
        while (::IsWindow(window) && ::GetMessageA(&message, nullptr, 0, 0) > 0) {
            ::TranslateMessage(&message);
            ::DispatchMessageA(&message);
        }
        accepted = prompt.accepted;
    }
    ::EnableWindow(owner, TRUE);
    ::SetForegroundWindow(owner);
    if (!accepted) {
        return false;
    }
    value = TrimSpace(prompt.text);
    return !value.empty();
}

// -- actions -----------------------------------------------------------------

std::string StripQuotes(std::string text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end && text[begin] == '"') {
        ++begin;
    }
    while (end > begin && text[end - 1] == '"') {
        --end;
    }
    return text.substr(begin, end - begin);
}

bool ParseWhole(const std::string& raw, long long& value) {
    const std::string text = TrimSpace(raw);
    if (text.empty()) {
        return false;
    }
    size_t pos = 0;
    bool negative = false;
    if (text[pos] == '+' || text[pos] == '-') {
        negative = text[pos] == '-';
        ++pos;
    }
    if (pos == text.size()) {
        return false;
    }
    constexpr unsigned long long kLimit = static_cast<unsigned long long>(LLONG_MAX);
    unsigned long long magnitude = 0;
    for (; pos < text.size(); ++pos) {
        const char ch = text[pos];
        if (ch < '0' || ch > '9') {
            return false;
        }
        const auto digit = static_cast<unsigned long long>(ch - '0');
        if (magnitude > (kLimit - digit) / 10ull) {
            magnitude = kLimit;
            continue;
        }
        magnitude = magnitude * 10ull + digit;
    }
    value = negative ? -static_cast<long long>(magnitude) : static_cast<long long>(magnitude);
    return true;
}

void SelectDivision(Editor& editor, size_t index) {
    editor.current = index;
    RefreshDivisions(editor);
}

void ReloadArchive(Editor& editor);

void Browse(Editor& editor) {
    std::string initial = std::filesystem::path(WindowText(editor.path)).parent_path().string();
    std::string buffer(4096, '\0');
    const std::string current = WindowText(editor.path);
    if (!current.empty()) {
        buffer.assign(current.begin(), current.end());
        buffer.resize(4095, '\0');
    }
    const char filter[] = "PK2 archive (*.pk2)\0*.pk2\0All files (*.*)\0*.*\0\0";
    OPENFILENAMEA dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = editor.window;
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = buffer.data();
    dialog.nMaxFile = static_cast<DWORD>(buffer.size());
    dialog.lpstrInitialDir = initial.empty() ? nullptr : initial.c_str();
    dialog.lpstrTitle = "Select Media.pk2";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!::GetOpenFileNameA(&dialog)) {
        return;
    }
    SetControlText(editor.path, buffer.c_str());
    ReloadArchive(editor);
}

void ReloadArchive(Editor& editor) {
    const std::string cleaned = StripQuotes(TrimSpace(WindowText(editor.path)));
    if (cleaned.empty()) {
        SetStatus(editor, "Enter the path to Media.pk2.");
        return;
    }
    LauncherEntries state;
    std::string error;
    bool ok = false;
    try {
        ok = LoadEntries(cleaned, state, error);
    } catch (const std::exception& exc) {
        error = exc.what();
    }
    if (!ok) {
        SetStatus(editor, "Cannot read the archive: " + error);
        ShowError(editor.window, error);
        return;
    }

    editor.archive = cleaned;
    editor.loaded = true;
    editor.divisions = std::move(state.divisions);
    editor.current = editor.divisions.empty() ? kNoDivision : 0;
    SetControlText(editor.content,
                  state.contentId ? std::to_string(static_cast<unsigned>(*state.contentId))
                                  : std::string());
    SetControlText(editor.version,
                  state.version ? std::to_string(*state.version) : std::string());
    SetControlText(editor.port, state.port ? std::to_string(*state.port) : std::string());
    RefreshDivisions(editor);

    std::string missing;
    for (size_t index = 0; index < kEntryNames.size(); ++index) {
        if (!state.present[index]) {
            if (!missing.empty()) {
                missing += ", ";
            }
            missing += kEntryNames[index];
        }
    }
    const std::string name = editor.archive.filename().string();
    SetStatus(editor, name + ": " + std::to_string(editor.divisions.size()) +
                          " division(s), version " +
                          (state.version ? std::to_string(*state.version) : "?") + ", port " +
                          (state.port ? std::to_string(*state.port) : "?") +
                          (missing.empty() ? "" : "  Missing: " + missing));
}

void AddDivision(Editor& editor) {
    std::string name;
    if (!AskText(editor.window, "Add division", "Division name (for example DIV01):", name)) {
        return;
    }
    if (!IsPlainAscii(name, 64)) {
        ShowError(editor.window, "Use plain ASCII, 64 characters at most.");
        return;
    }
    const bool duplicate = std::any_of(
        editor.divisions.begin(), editor.divisions.end(),
        [&name](const Division& division) { return division.name == name; });
    if (duplicate) {
        ShowError(editor.window, name + " is already in the list.");
        return;
    }
    editor.divisions.push_back(Division{name, {}});
    SelectDivision(editor, editor.divisions.size() - 1);
    SetStatus(editor, "Added " + name + ". Give it at least one gateway address.");
}

void DeleteDivision(Editor& editor) {
    if (editor.current >= editor.divisions.size()) {
        return;
    }
    const std::string name = editor.divisions[editor.current].name;
    if (!Confirm(editor.window, "Remove " + name + " and its addresses?")) {
        return;
    }
    editor.divisions.erase(editor.divisions.begin() +
                           static_cast<std::ptrdiff_t>(editor.current));
    SelectDivision(editor, editor.divisions.empty() ? kNoDivision : 0);
    SetStatus(editor, "Removed " + name + ".");
}

void AddAddress(Editor& editor) {
    if (editor.current >= editor.divisions.size()) {
        ShowInfo(editor.window, "Select a division first.");
        return;
    }
    const std::string name = editor.divisions[editor.current].name;
    std::string address;
    if (!AskText(editor.window, "Add gateway address",
                 ("Address for " + name + " (IP or host name):").c_str(), address)) {
        return;
    }
    if (!IsPlainAscii(address, 255)) {
        ShowError(editor.window, "Use plain ASCII, 255 characters at most.");
        return;
    }
    editor.divisions[editor.current].addresses.push_back(address);
    RefreshAddresses(editor);
    SetStatus(editor, name + ": " +
                          std::to_string(editor.divisions[editor.current].addresses.size()) +
                          " address(es).");
}

void DeleteAddress(Editor& editor) {
    if (editor.current >= editor.divisions.size()) {
        return;
    }
    const LRESULT selection = ::SendMessageA(editor.addressBox, LB_GETCURSEL, 0, 0);
    if (selection == LB_ERR) {
        return;
    }
    Division& division = editor.divisions[editor.current];
    const std::string removed = division.addresses[static_cast<size_t>(selection)];
    division.addresses.erase(division.addresses.begin() + selection);
    RefreshAddresses(editor);
    SetStatus(editor, "Removed " + removed + " from " + division.name + ".");
}

void Save(Editor& editor) {
    if (!editor.loaded) {
        ShowInfo(editor.window, "Open an archive first.");
        return;
    }
    long long version = 0;
    long long port = 0;
    long long contentId = 0;
    if (!ParseWhole(WindowText(editor.version), version) ||
        !ParseWhole(WindowText(editor.port), port) ||
        !ParseWhole(WindowText(editor.content), contentId)) {
        ShowError(editor.window, "Version, port and content id must be whole numbers.");
        return;
    }
    if (version <= 0 || version >= 4000000000LL) {
        ShowError(editor.window, "Version must be a positive number.");
        return;
    }
    if (port <= 0 || port >= 65536) {
        ShowError(editor.window, "Port must be between 1 and 65535.");
        return;
    }
    if (contentId < 0 || contentId > 255) {
        ShowError(editor.window, "Content id must be between 0 and 255.");
        return;
    }
    std::string empty;
    for (const Division& division : editor.divisions) {
        if (division.addresses.empty()) {
            if (!empty.empty()) {
                empty += ", ";
            }
            empty += division.name;
        }
    }
    if (!empty.empty()) {
        ShowError(editor.window, "These divisions have no address: " + empty);
        return;
    }
    const std::string confirm =
        "Write version, port and divisions into the archive?\n\nVersion " +
        std::to_string(version) + ", port " + std::to_string(port) + ", content id " +
        std::to_string(contentId) + ", " + std::to_string(editor.divisions.size()) +
        " division(s).\n\nThe previous entries are saved beside the archive.";
    if (!Confirm(editor.window, confirm)) {
        return;
    }

    std::string error;
    bool ok = false;
    try {
        ok = SaveEntries(editor.archive, static_cast<uint32_t>(version),
                         static_cast<uint16_t>(port), static_cast<uint8_t>(contentId),
                         editor.divisions, error);
    } catch (const std::exception& exc) {
        error = exc.what();
    }
    if (!ok) {
        ShowError(editor.window, "Save failed: " + error + "\n\nClose the launcher and try again.");
        SetStatus(editor, "Save failed: " + error);
        return;
    }
    SetStatus(editor, "Saved version " + std::to_string(version) + ", port " +
                          std::to_string(port) + ", " +
                          std::to_string(editor.divisions.size()) + " division(s) to " +
                          editor.archive.filename().string() + ".");
    ShowInfo(editor.window, "Saved.");
}

void HandleCommand(Editor& editor, int id, int code) {
    switch (id) {
        case kIdBrowse:
            if (code == BN_CLICKED) Browse(editor);
            break;
        case kIdDivisionList:
            if (code == LBN_SELCHANGE) {
                const LRESULT selection =
                    ::SendMessageA(editor.divisionBox, LB_GETCURSEL, 0, 0);
                editor.current = selection == LB_ERR ? kNoDivision
                                                     : static_cast<size_t>(selection);
                RefreshAddresses(editor);
            }
            break;
        case kIdAddDivision:
            if (code == BN_CLICKED) AddDivision(editor);
            break;
        case kIdDelDivision:
            if (code == BN_CLICKED) DeleteDivision(editor);
            break;
        case kIdAddAddress:
            if (code == BN_CLICKED) AddAddress(editor);
            break;
        case kIdDelAddress:
            if (code == BN_CLICKED) DeleteAddress(editor);
            break;
        case kIdSave:
            if (code == BN_CLICKED) Save(editor);
            break;
        case kIdReload:
            if (code == BN_CLICKED) ReloadArchive(editor);
            break;
        case kIdCancel:
            if (code == BN_CLICKED) ::DestroyWindow(editor.window);
            break;
        default:
            break;
    }
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    Editor* editor = reinterpret_cast<Editor*>(::GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTA*>(lparam);
        editor = static_cast<Editor*>(create->lpCreateParams);
        editor->window = hwnd;
        ::SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(editor));
    }
    if (!editor) {
        return ::DefWindowProcA(hwnd, message, wparam, lparam);
    }
    switch (message) {
        case WM_CREATE:
            CreateControls(*editor);
            return 0;
        case WM_SIZE:
            Layout(*editor);
            return 0;
        case WM_GETMINMAXINFO: {
            auto* info = reinterpret_cast<MINMAXINFO*>(lparam);
            info->ptMinTrackSize = POINT{640, 600};
            return 0;
        }
        case WM_COMMAND:
            HandleCommand(*editor, LOWORD(wparam), HIWORD(wparam));
            return 0;
        case WM_CLOSE:
            ::DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            ::PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return ::DefWindowProcA(hwnd, message, wparam, lparam);
}

} // namespace

int RunEditor(const std::filesystem::path* archive) {
    const HINSTANCE instance = ::GetModuleHandleA(nullptr);

    WNDCLASSA windowClass{};
    windowClass.style = CS_HREDRAW | CS_VREDRAW;
    windowClass.lpfnWndProc = &WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = ::LoadCursorA(nullptr, IDC_ARROW);
    windowClass.hbrBackground =
        reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE + 1));
    windowClass.lpszClassName = kWindowClass;
    ::RegisterClassA(&windowClass);

    WNDCLASSA promptClass{};
    promptClass.style = CS_HREDRAW | CS_VREDRAW;
    promptClass.lpfnWndProc = &PromptProc;
    promptClass.hInstance = instance;
    promptClass.hCursor = ::LoadCursorA(nullptr, IDC_ARROW);
    promptClass.hbrBackground =
        reinterpret_cast<HBRUSH>(static_cast<INT_PTR>(COLOR_BTNFACE + 1));
    promptClass.lpszClassName = kPromptClass;
    ::RegisterClassA(&promptClass);

    Editor editor;
    HWND window = ::CreateWindowExA(0, kWindowClass, kTitle, WS_OVERLAPPEDWINDOW,
                                    CW_USEDEFAULT, CW_USEDEFAULT, 660, 620, nullptr, nullptr,
                                    instance, &editor);
    if (!window) {
        return 1;
    }
    ::ShowWindow(window, SW_SHOW);
    ::UpdateWindow(window);
    if (archive) {
        SetControlText(editor.path, archive->string());
        ReloadArchive(editor);
    }

    MSG message{};
    while (::GetMessageA(&message, nullptr, 0, 0) > 0) {
        ::TranslateMessage(&message);
        ::DispatchMessageA(&message);
    }
    return 0;
}

} // namespace pk2tool
