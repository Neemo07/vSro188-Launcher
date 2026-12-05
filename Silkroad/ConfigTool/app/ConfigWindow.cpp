#include "ConfigWindow.h"

#include "ConfigCodec.h"
#include "FileUtil.h"
#include "GlobalIni.h"

#include <windows.h>
#include <commdlg.h>
#include <objbase.h>
#include <shlobj.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace srocfg {
namespace {

constexpr char kTitle[] = "Silkroad Client Config";
constexpr char kWindowClass[] = "SilkroadConfigToolWindow";

constexpr int kIdFolder = 100;
constexpr int kIdBrowse = 101;
constexpr int kIdFormat = 110;
constexpr int kIdVersion = 111;
constexpr int kIdWidth = 112;
constexpr int kIdHeight = 113;
constexpr int kIdGraphic = 114;
constexpr int kIdBrightness = 115;
constexpr int kIdSound = 116;
constexpr int kIdLanguage = 117;
constexpr int kIdGraphic2 = 118;
constexpr int kIdGraphic1Check = 119;
constexpr int kIdIniInfo = 130;
constexpr int kIdIniName = 131;
constexpr int kIdPayloadOut = 132;
constexpr int kIdPayloadIn = 133;
constexpr int kIdTrailerOut = 134;
constexpr int kIdTrailerIn = 135;
constexpr int kIdText = 136;
constexpr int kIdSave = 150;
constexpr int kIdReload = 151;
constexpr int kIdRestore = 152;
constexpr int kIdClose = 153;
constexpr int kIdStatus = 160;

struct Window {
    HWND window{};
    HWND folderLabel{};
    HWND folder{};
    HWND browse{};

    HWND configGroup{};
    HWND formatLabel{};
    HWND format{};
    HWND versionLabel{};
    HWND version{};
    HWND widthLabel{};
    HWND width{};
    HWND heightLabel{};
    HWND height{};
    HWND graphicLabel{};
    HWND graphic{};
    HWND brightnessLabel{};
    HWND brightness{};
    HWND soundLabel{};
    HWND sound{};
    HWND languageLabel{};
    HWND language{};
    HWND graphic2Label{};
    HWND graphic2{};
    HWND checkLabel{};
    HWND check{};

    HWND iniGroup{};
    HWND iniInfo{};
    HWND iniNameLabel{};
    HWND iniName{};
    HWND payloadOut{};
    HWND payloadIn{};
    HWND trailerOut{};
    HWND trailerIn{};
    HWND text{};

    HWND save{};
    HWND reload{};
    HWND restore{};
    HWND close{};
    HWND status{};
    HFONT font{};

    std::filesystem::path directory;
    LauncherConfig config;
    GlobalIni ini;
    bool configLoaded{};
    bool iniLoaded{};
};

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
    std::string text(static_cast<size_t>(length) + 1, '\0');
    const int copied = ::GetWindowTextA(control, text.data(), length + 1);
    if (copied <= 0) {
        return {};
    }
    text.resize(static_cast<size_t>(copied));
    return text;
}

void SetControlText(HWND control, const std::string& text) {
    ::SetWindowTextA(control, text.c_str());
}

void SetStatus(Window& state, const std::string& text) {
    SetControlText(state.status, text);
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

HWND CreateControl(const Window& state, const char* cls, const char* text, DWORD style,
                   int id) {
    HWND control = ::CreateWindowExA(
        0, cls, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, state.window,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), ::GetModuleHandleA(nullptr), nullptr);
    if (control && state.font) {
        ::SendMessageA(control, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), TRUE);
    }
    return control;
}

void CreateControls(Window& state) {
    state.font = static_cast<HFONT>(::GetStockObject(DEFAULT_GUI_FONT));
    state.folderLabel = CreateControl(state, "STATIC", "Client folder :", SS_LEFT, 0);
    state.folder = CreateControl(state, "EDIT", "",
                                 WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, kIdFolder);
    state.browse = CreateControl(state, "BUTTON", "...", BS_PUSHBUTTON | WS_TABSTOP, kIdBrowse);

    state.configGroup = CreateControl(state, "BUTTON", "silkcfg.dat", BS_GROUPBOX, 0);
    state.formatLabel = CreateControl(state, "STATIC", "Format :", SS_LEFT, 0);
    state.format = CreateControl(state, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP,
                                 kIdFormat);
    state.versionLabel = CreateControl(state, "STATIC", "Version :", SS_LEFT, 0);
    state.version = CreateControl(state, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP,
                                  kIdVersion);
    state.widthLabel = CreateControl(state, "STATIC", "Width :", SS_LEFT, 0);
    state.width = CreateControl(state, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP,
                                kIdWidth);
    state.heightLabel = CreateControl(state, "STATIC", "Height :", SS_LEFT, 0);
    state.height = CreateControl(state, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP,
                                 kIdHeight);
    state.graphicLabel = CreateControl(state, "STATIC", "Graphic :", SS_LEFT, 0);
    state.graphic = CreateControl(state, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP,
                                  kIdGraphic);
    state.brightnessLabel = CreateControl(state, "STATIC", "Brightness :", SS_LEFT, 0);
    state.brightness = CreateControl(state, "EDIT", "",
                                     WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP, kIdBrightness);
    state.soundLabel = CreateControl(state, "STATIC", "Sound :", SS_LEFT, 0);
    state.sound = CreateControl(state, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP,
                                kIdSound);
    state.languageLabel = CreateControl(state, "STATIC", "Language :", SS_LEFT, 0);
    state.language = CreateControl(state, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP,
                                   kIdLanguage);
    state.graphic2Label = CreateControl(state, "STATIC", "Graphic 2 :", SS_LEFT, 0);
    state.graphic2 = CreateControl(state, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP,
                                   kIdGraphic2);
    state.checkLabel = CreateControl(state, "STATIC", "Check box :", SS_LEFT, 0);
    state.check = CreateControl(state, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP,
                                kIdGraphic1Check);

    state.iniGroup = CreateControl(state, "BUTTON", "SilkRoadGlobal.ini", BS_GROUPBOX, 0);
    state.iniInfo = CreateControl(state, "STATIC", "Open a client folder to begin.",
                                  SS_LEFT | SS_CENTERIMAGE | WS_BORDER, kIdIniInfo);
    state.iniNameLabel = CreateControl(state, "STATIC", "Embedded name :", SS_LEFT, 0);
    state.iniName = CreateControl(state, "EDIT", "", WS_BORDER | ES_AUTOHSCROLL | WS_TABSTOP,
                                  kIdIniName);
    state.payloadOut = CreateControl(state, "BUTTON", "Export payload",
                                     BS_PUSHBUTTON | WS_TABSTOP, kIdPayloadOut);
    state.payloadIn = CreateControl(state, "BUTTON", "Import payload",
                                    BS_PUSHBUTTON | WS_TABSTOP, kIdPayloadIn);
    state.trailerOut = CreateControl(state, "BUTTON", "Export trailer",
                                     BS_PUSHBUTTON | WS_TABSTOP, kIdTrailerOut);
    state.trailerIn = CreateControl(state, "BUTTON", "Import trailer",
                                    BS_PUSHBUTTON | WS_TABSTOP, kIdTrailerIn);
    state.text = CreateControl(state, "BUTTON", "Edit as text", BS_PUSHBUTTON | WS_TABSTOP,
                               kIdText);

    state.save = CreateControl(state, "BUTTON", "Save", BS_PUSHBUTTON | WS_TABSTOP, kIdSave);
    state.reload = CreateControl(state, "BUTTON", "Reload", BS_PUSHBUTTON | WS_TABSTOP,
                                 kIdReload);
    state.restore = CreateControl(state, "BUTTON", "Restore backup",
                                  BS_PUSHBUTTON | WS_TABSTOP, kIdRestore);
    state.close = CreateControl(state, "BUTTON", "Close", BS_PUSHBUTTON | WS_TABSTOP, kIdClose);
    state.status = CreateControl(state, "STATIC", "Open a client folder to begin.",
                                 SS_LEFT | SS_CENTERIMAGE | WS_BORDER, kIdStatus);
}

void Layout(Window& state) {
    RECT client{};
    ::GetClientRect(state.window, &client);
    const int width = client.right;
    const int height = client.bottom;
    if (width <= 0 || height <= 0) {
        return;
    }

    constexpr int kMargin = 10;
    constexpr int kGap = 6;
    constexpr int kRowHeight = 24;
    constexpr int kLabelWidth = 88;
    constexpr int kButtonWidth = 34;
    constexpr int kStatusHeight = 26;
    constexpr int kActionsHeight = 28;

    int y = kMargin;
    ::MoveWindow(state.folderLabel, kMargin, y + 3, 80, 18, TRUE);
    const int browseX = width - kMargin - kButtonWidth;
    const int editX = kMargin + 84;
    ::MoveWindow(state.folder, editX, y, browseX - kGap - editX, kRowHeight, TRUE);
    ::MoveWindow(state.browse, browseX, y, kButtonWidth, kRowHeight, TRUE);
    y += kRowHeight + kGap;

    const int statusY = height - kMargin - kStatusHeight;
    const int actionsY = statusY - kGap - kActionsHeight;
    const int groupWidth = width - kMargin * 2;

    // silkcfg.dat group: two columns of label/edit pairs.
    const int configTop = y;
    const int configHeight = 150;
    ::MoveWindow(state.configGroup, kMargin, configTop, groupWidth, configHeight, TRUE);
    const int columnWidth = (groupWidth - 24) / 2;
    const int rowTop = configTop + 22;
    constexpr int kFieldHeight = 22;
    constexpr int kFieldGap = 6;
    const int fieldWidth = 76;
    const HWND labels[] = {state.formatLabel, state.versionLabel, state.widthLabel,
                           state.heightLabel, state.graphicLabel, state.brightnessLabel,
                           state.soundLabel, state.languageLabel, state.graphic2Label,
                           state.checkLabel};
    HWND fields[] = {state.format, state.version, state.width, state.height, state.graphic,
                     state.brightness, state.sound, state.language, state.graphic2,
                     state.check};
    for (int index = 0; index < 10; ++index) {
        const int column = index / 5;
        const int row = index % 5;
        const int x = kMargin + 10 + column * columnWidth;
        const int fieldY = rowTop + row * (kFieldHeight + kFieldGap);
        ::MoveWindow(labels[index], x, fieldY + 3, kLabelWidth, 18, TRUE);
        ::MoveWindow(fields[index], x + kLabelWidth, fieldY, fieldWidth, kFieldHeight, TRUE);
    }
    y = configTop + configHeight + kGap;

    // SilkRoadGlobal.ini group: info line, name field, five buttons.
    const int iniTop = y;
    const int iniHeight = actionsY - kGap - iniTop;
    ::MoveWindow(state.iniGroup, kMargin, iniTop, groupWidth, iniHeight, TRUE);
    const int innerX = kMargin + 10;
    const int innerWidth = groupWidth - 20;
    int innerY = iniTop + 22;
    ::MoveWindow(state.iniInfo, innerX, innerY, innerWidth, kFieldHeight, TRUE);
    innerY += kFieldHeight + kFieldGap;
    ::MoveWindow(state.iniNameLabel, innerX, innerY + 3, kLabelWidth, 18, TRUE);
    ::MoveWindow(state.iniName, innerX + kLabelWidth, innerY,
                 innerWidth - kLabelWidth, kFieldHeight, TRUE);
    innerY += kFieldHeight + kFieldGap;
    const int buttonWidth = (innerWidth - kGap * 4) / 5;
    const HWND buttons[] = {state.payloadOut, state.payloadIn, state.trailerOut,
                            state.trailerIn, state.text};
    for (int index = 0; index < 5; ++index) {
        ::MoveWindow(buttons[index], innerX + index * (buttonWidth + kGap), innerY, buttonWidth,
                     kFieldHeight + 4, TRUE);
    }

    ::MoveWindow(state.save, kMargin, actionsY, 100, kActionsHeight, TRUE);
    ::MoveWindow(state.reload, kMargin + 106, actionsY, 100, kActionsHeight, TRUE);
    ::MoveWindow(state.restore, kMargin + 212, actionsY, 130, kActionsHeight, TRUE);
    ::MoveWindow(state.close, width - kMargin - 100, actionsY, 100, kActionsHeight, TRUE);
    ::MoveWindow(state.status, kMargin, statusY, width - kMargin * 2, kStatusHeight, TRUE);
}

// -- fields -----------------------------------------------------------------

bool ParseWholeText(std::string_view raw, long long& value) {
    const std::string text = TrimSpace(std::string(raw));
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
    unsigned long long magnitude = 0;
    for (; pos < text.size(); ++pos) {
        const char ch = text[pos];
        if (ch < '0' || ch > '9') {
            return false;
        }
        magnitude = magnitude * 10ull + static_cast<unsigned long long>(ch - '0');
        if (magnitude > 0xFFFFFFFFull) {
            return false;
        }
    }
    value = negative ? -static_cast<long long>(magnitude) : static_cast<long long>(magnitude);
    return true;
}

void FillConfigFields(Window& state) {
    SetControlText(state.format, std::to_string(state.config.format));
    SetControlText(state.version, std::to_string(state.config.version));
    SetControlText(state.width, std::to_string(state.config.width));
    SetControlText(state.height, std::to_string(state.config.height));
    SetControlText(state.graphic, std::to_string(state.config.graphic));
    SetControlText(state.brightness, std::to_string(state.config.brightness));
    SetControlText(state.sound, std::to_string(state.config.sound));
    SetControlText(state.language, std::to_string(state.config.language));
    SetControlText(state.graphic2, std::to_string(state.config.graphic2));
    SetControlText(state.check, std::to_string(state.config.graphic1Check));
}

void ClearConfigFields(Window& state) {
    for (HWND control : {state.format, state.version, state.width, state.height, state.graphic,
                         state.brightness, state.sound, state.language, state.graphic2,
                         state.check}) {
        SetControlText(control, "");
    }
}

bool ReadConfigFields(Window& state, LauncherConfig& config, std::string& error) {
    struct Field {
        HWND control;
        const char* name;
        uint32_t* wide;
        uint8_t* narrow;
    };
    LauncherConfig candidate = state.config;
    const Field fields[] = {
        {state.format, "format", &candidate.format, nullptr},
        {state.version, "version", &candidate.version, nullptr},
        {state.width, "width", &candidate.width, nullptr},
        {state.height, "height", &candidate.height, nullptr},
        {state.graphic, "graphic", nullptr, &candidate.graphic},
        {state.brightness, "brightness", nullptr, &candidate.brightness},
        {state.sound, "sound", nullptr, &candidate.sound},
        {state.language, "language", nullptr, &candidate.language},
        {state.graphic2, "graphic2", nullptr, &candidate.graphic2},
        {state.check, "graphic1_check", nullptr, &candidate.graphic1Check},
    };
    for (const Field& field : fields) {
        long long value = 0;
        if (!ParseWholeText(WindowText(field.control), value)) {
            error = std::string("Enter a whole number for ") + field.name + ".";
            return false;
        }
        if (value < 0 || value > 0xFFFFFFFFll) {
            error = std::string(field.name) + " is out of range.";
            return false;
        }
        if (field.wide) {
            *field.wide = static_cast<uint32_t>(value);
        } else {
            if (value > 255) {
                error = std::string(field.name) + " must fit in one byte.";
                return false;
            }
            *field.narrow = static_cast<uint8_t>(value);
        }
    }
    config = candidate;
    return true;
}

std::string IniSummary(const GlobalIni& ini) {
    switch (ini.kind) {
        case GlobalIniKind::Encoded:
            return "encoded container: payload " + std::to_string(ini.payloadLen) +
                   " B, name " + std::to_string(ini.nameLen) + " B, trailer " +
                   std::to_string(ini.trailerLen) + " B, total " +
                   std::to_string(ini.Bytes().size()) + " B";
        case GlobalIniKind::Text:
            return "plain-text INI, " + std::to_string(ini.Bytes().size()) + " B";
        default:
            return "unrecognized layout; use Replace file from the CLI";
    }
}

void FillIniFields(Window& state) {
    SetControlText(state.iniInfo, IniSummary(state.ini));
    const bool encoded = state.ini.kind == GlobalIniKind::Encoded;
    SetControlText(state.iniName, encoded ? state.ini.name : std::string());
    ::EnableWindow(state.iniName, encoded ? TRUE : FALSE);
    ::EnableWindow(state.payloadOut, encoded ? TRUE : FALSE);
    ::EnableWindow(state.payloadIn, encoded ? TRUE : FALSE);
    ::EnableWindow(state.trailerOut, encoded ? TRUE : FALSE);
    ::EnableWindow(state.trailerIn, encoded ? TRUE : FALSE);
    ::EnableWindow(state.text, state.ini.kind == GlobalIniKind::Text ? TRUE : FALSE);
}

// -- loading ----------------------------------------------------------------

void ReloadAll(Window& state);

void SetFolder(Window& state, const std::filesystem::path& directory) {
    state.directory = directory;
    SetControlText(state.folder, PathToUtf8(directory));
    ReloadAll(state);
}

void ReloadAll(Window& state) {
    std::string error;
    state.configLoaded = false;
    state.iniLoaded = false;

    LauncherConfig config;
    if (LoadConfigFile(state.directory / "silkcfg.dat", config, error)) {
        state.config = config;
        state.configLoaded = true;
        FillConfigFields(state);
    } else {
        ClearConfigFields(state);
    }
    std::string configError = error;
    error.clear();

    GlobalIni ini;
    const bool iniOk = LoadGlobalIniFile(state.directory / "SilkRoadGlobal.ini", ini, error);
    if (iniOk) {
        state.ini = std::move(ini);
        state.iniLoaded = true;
        FillIniFields(state);
    } else {
        state.ini = GlobalIni{};
        SetControlText(state.iniInfo, "not found");
        SetControlText(state.iniName, "");
    }
    std::string iniError = error;

    ::EnableWindow(state.save, (state.configLoaded || state.iniLoaded) ? TRUE : FALSE);

    std::string summary = PathToUtf8(state.directory.filename());
    if (summary.empty()) {
        summary = PathToUtf8(state.directory);
    }
    summary += ": ";
    summary += state.configLoaded ? "silkcfg.dat ok" : "silkcfg.dat unreadable";
    summary += ", ";
    summary += state.iniLoaded ? ("SilkRoadGlobal.ini " +
                                  std::string(state.ini.kind == GlobalIniKind::Encoded
                                                  ? "encoded"
                                                  : (state.ini.kind == GlobalIniKind::Text
                                                         ? "text"
                                                         : "unknown")))
                               : "SilkRoadGlobal.ini missing";
    if (!state.configLoaded && !configError.empty()) {
        summary += " (" + configError + ")";
    }
    if (!state.iniLoaded && !iniError.empty()) {
        summary += " (" + iniError + ")";
    }
    SetStatus(state, summary);
}

void BrowseFolder(Window& state) {
    std::string buffer(4096, '\0');
    const std::string current = WindowText(state.folder);
    std::copy_n(current.begin(), (std::min)(current.size(), buffer.size() - 1), buffer.begin());
    const char title[] = "Select the Silkroad client folder";
    BROWSEINFOA info{};
    info.hwndOwner = state.window;
    info.lpszTitle = title;
    info.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_USENEWUI;
    LPITEMIDLIST item = ::SHBrowseForFolderA(&info);
    if (item == nullptr) {
        return;
    }
    char path[MAX_PATH]{};
    const bool ok = ::SHGetPathFromIDListA(item, path) != FALSE;
    ::CoTaskMemFree(item);
    if (!ok) {
        return;
    }
    SetFolder(state, std::filesystem::path(path));
}

// -- file pickers -----------------------------------------------------------

std::filesystem::path PickFile(HWND owner, bool save, const char* filter, const char* title,
                               const std::string& suggested) {
    std::string buffer(4096, '\0');
    std::copy_n(suggested.begin(), (std::min)(suggested.size(), buffer.size() - 1),
                buffer.begin());
    OPENFILENAMEA dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = buffer.data();
    dialog.nMaxFile = static_cast<DWORD>(buffer.size());
    dialog.lpstrTitle = title;
    dialog.Flags = save ? (OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST)
                        : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST);
    const BOOL ok = save ? ::GetSaveFileNameA(&dialog) : ::GetOpenFileNameA(&dialog);
    if (!ok) {
        return {};
    }
    return std::filesystem::path(buffer.c_str());
}

constexpr char kBinaryFilter[] = "All files (*.*)\0*.*\0\0";
constexpr char kIniFilter[] = "INI files (*.ini)\0*.ini\0All files (*.*)\0*.*\0\0";

// -- actions ----------------------------------------------------------------

void SaveConfig(Window& state) {
    if (!state.configLoaded) {
        ShowError(state.window, "No readable silkcfg.dat in this folder.");
        return;
    }
    LauncherConfig config;
    std::string error;
    if (!ReadConfigFields(state, config, error)) {
        ShowError(state.window, error);
        return;
    }
    if (!SaveConfigFile(state.directory / "silkcfg.dat", config, error)) {
        ShowError(state.window, error);
        return;
    }
    state.config = config;
    FillConfigFields(state);
    SetStatus(state, "silkcfg.dat saved (" + std::to_string(config.width) + "x" +
                         std::to_string(config.height) + "), previous bytes in silkcfg.dat.bak");
}

void SaveIniName(Window& state) {
    if (!state.iniLoaded || state.ini.kind != GlobalIniKind::Encoded) {
        return;
    }
    const std::string wanted = TrimSpace(WindowText(state.iniName));
    if (wanted == state.ini.name) {
        return;
    }
    std::string error;
    if (!state.ini.SetName(wanted, error)) {
        ShowError(state.window, error);
        SetControlText(state.iniName, state.ini.name);
        return;
    }
    if (!SaveGlobalIniFile(state.directory / "SilkRoadGlobal.ini", state.ini, error)) {
        ShowError(state.window, error);
        return;
    }
    FillIniFields(state);
    SetStatus(state, "SilkRoadGlobal.ini embedded name saved as " + state.ini.name);
}

void ExportPart(Window& state, bool payload) {
    if (!state.iniLoaded || state.ini.kind != GlobalIniKind::Encoded) {
        return;
    }
    const std::string suggested =
        payload ? (state.directory / "SilkRoadGlobal.payload.bin").string()
                : (state.directory / "SilkRoadGlobal.trailer.bin").string();
    const std::filesystem::path target =
        PickFile(state.window, true, kBinaryFilter,
                 payload ? "Export the container payload" : "Export the container trailer",
                 suggested);
    if (target.empty()) {
        return;
    }
    const std::vector<uint8_t> bytes = payload ? state.ini.Payload() : state.ini.Trailer();
    std::string error;
    if (!WriteAllBytes(target, bytes, error)) {
        ShowError(state.window, error);
        return;
    }
    SetStatus(state, "wrote " + std::to_string(bytes.size()) + " bytes to " +
                         PathToUtf8(target));
}

void ImportPart(Window& state, bool payload) {
    if (!state.iniLoaded || state.ini.kind != GlobalIniKind::Encoded) {
        return;
    }
    const std::filesystem::path source =
        PickFile(state.window, false, kBinaryFilter,
                 payload ? "Import a container payload" : "Import a container trailer",
                 std::string());
    if (source.empty()) {
        return;
    }
    std::vector<uint8_t> bytes;
    std::string error;
    if (!ReadAllBytes(source, bytes, error)) {
        ShowError(state.window, error);
        return;
    }
    const std::string label = payload ? "payload" : "trailer";
    if (!Confirm(state.window, "Replace the " + label + " with " +
                                   std::to_string(bytes.size()) + " bytes from\n" +
                                   PathToUtf8(source) + "?\n\nThe current file is backed up "
                                   "to SilkRoadGlobal.ini.bak first.")) {
        return;
    }
    const bool ok = payload ? state.ini.SetPayload(bytes, error)
                            : state.ini.SetTrailer(bytes, error);
    if (!ok) {
        ShowError(state.window, error);
        return;
    }
    if (!SaveGlobalIniFile(state.directory / "SilkRoadGlobal.ini", state.ini, error)) {
        ShowError(state.window, error);
        return;
    }
    FillIniFields(state);
    SetStatus(state, "SilkRoadGlobal.ini " + label + " replaced with " +
                         std::to_string(bytes.size()) + " bytes");
}

void EditIniText(Window& state) {
    if (!state.iniLoaded || state.ini.kind != GlobalIniKind::Text) {
        return;
    }
    const std::filesystem::path source = PickFile(
        state.window, false, kIniFilter, "Choose the plain-text INI to write", std::string());
    if (source.empty()) {
        return;
    }
    std::vector<uint8_t> bytes;
    std::string error;
    if (!ReadAllBytes(source, bytes, error)) {
        ShowError(state.window, error);
        return;
    }
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    if (!state.ini.SetText(text, error)) {
        ShowError(state.window, error);
        return;
    }
    if (!SaveGlobalIniFile(state.directory / "SilkRoadGlobal.ini", state.ini, error)) {
        ShowError(state.window, error);
        return;
    }
    FillIniFields(state);
    SetStatus(state, "SilkRoadGlobal.ini replaced with " + std::to_string(bytes.size()) +
                         " bytes of text");
}

void RestoreBackups(Window& state) {
    if (!Confirm(state.window,
                 "Put both files back from their .bak copies?\n\n"
                 "silkcfg.dat.bak and SilkRoadGlobal.ini.bak must exist.")) {
        return;
    }
    std::string error;
    const bool configOk = RestoreConfigFile(state.directory / "silkcfg.dat", error);
    std::string configError = error;
    error.clear();
    const bool iniOk = RestoreGlobalIniFile(state.directory / "SilkRoadGlobal.ini", error);

    ReloadAll(state);
    if (configOk && iniOk) {
        SetStatus(state, "both files restored from backup");
        return;
    }
    std::string message;
    if (!configOk) {
        message += "silkcfg.dat: " + configError + "\n";
    }
    if (!iniOk) {
        message += "SilkRoadGlobal.ini: " + error + "\n";
    }
    ShowError(state.window, message);
}

void OnCommand(Window& state, int id, int notification) {
    switch (id) {
        case kIdBrowse:
            if (notification == BN_CLICKED) {
                BrowseFolder(state);
            }
            break;
        case kIdSave:
            if (notification == BN_CLICKED) {
                SaveConfig(state);
            }
            break;
        case kIdReload:
            if (notification == BN_CLICKED) {
                ReloadAll(state);
            }
            break;
        case kIdRestore:
            if (notification == BN_CLICKED) {
                RestoreBackups(state);
            }
            break;
        case kIdClose:
            if (notification == BN_CLICKED) {
                ::PostMessageA(state.window, WM_CLOSE, 0, 0);
            }
            break;
        case kIdPayloadOut:
            if (notification == BN_CLICKED) {
                ExportPart(state, true);
            }
            break;
        case kIdPayloadIn:
            if (notification == BN_CLICKED) {
                ImportPart(state, true);
            }
            break;
        case kIdTrailerOut:
            if (notification == BN_CLICKED) {
                ExportPart(state, false);
            }
            break;
        case kIdTrailerIn:
            if (notification == BN_CLICKED) {
                ImportPart(state, false);
            }
            break;
        case kIdText:
            if (notification == BN_CLICKED) {
                EditIniText(state);
            }
            break;
        case kIdIniName:
            if (notification == EN_KILLFOCUS) {
                SaveIniName(state);
            }
            break;
        case kIdFolder:
            if (notification == EN_KILLFOCUS) {
                const std::filesystem::path wanted(TrimSpace(WindowText(state.folder)));
                if (!wanted.empty() && wanted != state.directory) {
                    SetFolder(state, wanted);
                }
            }
            break;
        default:
            break;
    }
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    Window* state = reinterpret_cast<Window*>(::GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTA*>(lparam);
        state = static_cast<Window*>(create->lpCreateParams);
        state->window = hwnd;
        ::SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
    }
    if (!state) {
        return ::DefWindowProcA(hwnd, message, wparam, lparam);
    }

    switch (message) {
        case WM_CREATE:
            CreateControls(*state);
            return 0;
        case WM_SIZE:
            Layout(*state);
            return 0;
        case WM_COMMAND:
            OnCommand(*state, LOWORD(wparam), HIWORD(wparam));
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

int RunConfigWindow(const std::filesystem::path* clientDirectory) {
    ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    ::SetProcessDPIAware();

    WNDCLASSEXA cls{};
    cls.cbSize = sizeof(cls);
    cls.style = CS_HREDRAW | CS_VREDRAW;
    cls.lpfnWndProc = &WindowProc;
    cls.hInstance = ::GetModuleHandleA(nullptr);
    cls.hCursor = ::LoadCursorA(nullptr, IDC_ARROW);
    cls.hbrBackground = static_cast<HBRUSH>(::GetStockObject(COLOR_BTNFACE + 1));
    cls.lpszClassName = kWindowClass;
    if (::RegisterClassExA(&cls) == 0) {
        return 1;
    }

    Window state;
    state.directory = clientDirectory ? *clientDirectory : ExecutableDirectory();

    RECT bounds{};
    ::SystemParametersInfoA(SPI_GETWORKAREA, 0, &bounds, 0);
    const int width = 640;
    const int height = 520;
    const int x = bounds.left + ((bounds.right - bounds.left) - width) / 2;
    const int y = bounds.top + ((bounds.bottom - bounds.top) - height) / 2;

    HWND window = ::CreateWindowExA(0, kWindowClass, kTitle,
                                    WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, width, height,
                                    nullptr, nullptr, ::GetModuleHandleA(nullptr), &state);
    if (!window) {
        return 1;
    }

    ::SetWindowTextA(state.folder, PathToUtf8(state.directory).c_str());
    ::ShowWindow(window, SW_SHOW);
    ::UpdateWindow(window);

    // Load after the controls exist so the status line and fields are filled.
    ::SendMessageA(window, WM_COMMAND, MAKEWPARAM(kIdReload, BN_CLICKED), 0);

    MSG message{};
    while (::GetMessageA(&message, nullptr, 0, 0) > 0) {
        if (!::IsDialogMessageA(window, &message)) {
            ::TranslateMessage(&message);
            ::DispatchMessageA(&message);
        }
    }

    ::CoUninitialize();
    return 0;
}

} // namespace srocfg
