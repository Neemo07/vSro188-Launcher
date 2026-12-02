"""Check the reconstructed launcher dialogs against the native message maps."""
from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MAPS = json.loads((ROOT / "native_map" / "message_maps.json").read_text(encoding="utf-8"))
DIALOGS = (ROOT / "Silkroad" / "Launcher" / "app" / "Dialogs.cpp").read_text(encoding="utf-8")
CLIENT = (ROOT / "Silkroad" / "Launcher" / "app" / "BSClientDlg.cpp").read_text(encoding="utf-8")
MANAGERS = (ROOT / "Silkroad" / "Launcher" / "app" / "Managers.cpp").read_text(encoding="utf-8")

# Native message id -> macro text that must appear in the reconstructed map.
EXPECTED = {
    "CDivisionWindow": {
        20: "ON_WM_ERASEBKGND()",
        16: "ON_WM_CLOSE()",
        275: "ON_WM_TIMER()",
        2: "ON_WM_DESTROY()",
        1124: "ON_MESSAGE(0x464",
        3024: "ON_MESSAGE(0xBD0",
    },
    "CArticleWindow": {
        20: "ON_WM_ERASEBKGND()",
        513: "ON_WM_LBUTTONDOWN()",
        2: "ON_WM_DESTROY()",
        275: "ON_WM_TIMER()",
        32: "ON_WM_SETCURSOR()",
        522: "ON_MESSAGE(0x20A",
    },
    "CDownloadWindow": {
        16: "ON_WM_CLOSE()",
        20: "ON_WM_ERASEBKGND()",
    },
    "CBSClientDlg": {
        20: "ON_WM_ERASEBKGND()",
        55: "ON_WM_QUERYDRAGICON()",
        16: "ON_WM_CLOSE()",
        132: "ON_WM_NCHITTEST()",
        522: "ON_WM_MOUSEWHEEL()",
        2024: "ON_MESSAGE(0x7E8",
        1136: "ON_MESSAGE(0x470",
        1135: "ON_MESSAGE(0x46F",
        1137: "ON_MESSAGE(0x471",
        5104: "ON_MESSAGE(0x13F0",
        5105: "ON_MESSAGE(0x13F1",
        5108: "ON_MESSAGE(0x13F4",
        5109: "ON_MESSAGE(0x13F5",
        5110: "ON_MESSAGE(0x13F6",
        5111: "ON_MESSAGE(0x13F7",
        5112: "ON_MESSAGE(0x13F8",
        5113: "ON_MESSAGE(0x13F9",
        5114: "ON_MESSAGE(0x13FA",
        5115: "ON_MESSAGE(0x13FB",
    },
}


def section(text: str, start: str, end: str) -> str:
    first = text.index(start)
    return text[first:text.index(end, first)]


def main() -> int:
    failures: list[str] = []
    checked = 0
    for cls, messages in EXPECTED.items():
        native = {entry["msg"] for entry in MAPS[f".?AV{cls}@@"]["entries"]}
        for msg, marker in messages.items():
            checked += 1
            if msg not in native:
                failures.append(f"{cls}: message {msg} absent from the native map")
            source = CLIENT if cls == "CBSClientDlg" else DIALOGS
            if marker not in source:
                failures.append(f"{cls}: message {msg} handler marker missing ({marker})")

    division = section(DIALOGS, "BOOL CDivisionWindow::OnInitDialog", "BEGIN_MESSAGE_MAP(CDivisionWindow")
    for marker, reason in (
        ("ReadSavedDivision", "saved division restore"),
        ("DivisionApplicationName", "registry application key"),
        ("SetTimer(kDivisionTimer, kDivisionTimerPeriodMs", "10 s ping timer"),
        ("bg_division_", "division background asset"),
        ("division_select.dat", "selected-row overlay"),
        ("Crop(kDivisionListLeft", "per-row background slice"),
    ):
        checked += 1
        if marker not in division:
            failures.append(f"CDivisionWindow: {reason} missing ({marker})")

    for marker, reason in (
        ("read_byte(type)", "division type byte"),
        ("read_string(key)", "length-prefixed division name"),
        ("read_byte(channels)", "division channel count"),
        ("LauncherTextStrings().Find(key)", "text-table name resolution"),
        ("DivisionApplicationName", "registry application key"),
        ("RegQueryValueExA", "saved division read"),
        ("RegSetValueExA", "saved division write"),
    ):
        checked += 1
        if marker not in MANAGERS:
            failures.append(f"CDivisionManager: {reason} missing ({marker})")

    for marker, reason in (
        ("launcher::BackgroundVariant()", "shared background variant"),
        ("std::to_string(m_divisionType)", "launch division type"),
        ("std::to_string(m_divisionIndex)", "launch division index"),
        ("ShellExecuteA", "default-browser URL launch"),
        ("reflinkurl.txt", "link map source"),
        ("OnDivisionClosed", "division close event"),
        ("StartupAndConnect", "gateway handshake"),
        ("BindWindowHandle", "notification window binding"),
        ("BuildGatewayCandidates", "division channel list"),
        ("UILM_MSG_GATEWAY_NOT_IN_SERVICE", "gateway failure message"),
        ("UILM_MSG_FAILED_INIT_NETENGINE", "net engine failure message"),
        ("CreateClientWindows", "persistent child pages"),
        ("ShowPage(2)", "option page switch"),
        ("Silkroad Online Launcher", "native window caption"),
        ("m_articleWindow->SendMessage(WM_MOUSEWHEEL", "article wheel forwarding"),
    ):
        checked += 1
        if marker not in CLIENT:
            failures.append(f"CBSClientDlg: {reason} missing ({marker})")

    findings_path = ROOT / "findings.md"
    if not findings_path.is_file():
        failures.append("findings.md missing")
    else:
        findings = findings_path.read_text(encoding="utf-8")
        for marker, reason in (
            ("CDivisionWindow", "division window record"),
            ("5104", "CBSClientDlg gateway range"),
            ("0x7E8", "division close message"),
            ("reflinkurl.txt", "link URL source"),
            ("LauncherReview.dat", "unresolved asset blocker"),
            ("consumed exactly" if "consumed exactly" in findings else "31 bytes", "divisioninfo format"),
            ("sub_434590", "option page child window"),
            ("sub_434A30", "page switch helper"),
            ("0x46F", "page switch message"),
        ):
            checked += 1
            if marker not in findings:
                failures.append(f"findings.md: {reason} missing ({marker})")

    print(f"checked {checked} dialog/event anchors, {len(failures)} failures")
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
