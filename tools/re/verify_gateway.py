"""Check the reconstructed gateway handshake against the native anchors.

Verifies the SV.T/GATEPORT.TXT decode, the sub_438CA0/sub_439000 startup path
and the 0x13F0..0x13FB client notifications without touching the network.
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MAPS = json.loads((ROOT / "native_map" / "message_maps.json").read_text(encoding="utf-8"))
CLIENT = (ROOT / "Silkroad" / "Launcher" / "app" / "BSClientDlg.cpp").read_text(encoding="utf-8")
MANAGERS = (ROOT / "Silkroad" / "Launcher" / "app" / "Managers.cpp").read_text(encoding="utf-8")
FINDINGS = (ROOT / "findings.md").read_text(encoding="utf-8")

NATIVE_BODIES = {
    0x13F0: "sub_421B50",
    0x13F1: "sub_438540",
    0x13F4: "sub_434AD0",
    0x13F5: "sub_4344D0",
    0x13F6: "sub_4335F0",
    0x13F7: "sub_4335D0",
    0x13F8: "sub_4388A0",
    0x13F9: "sub_437B30",
    0x13FA: "sub_437990",
    0x13FB: "sub_4379B0",
    0x7E8: "sub_439640",
}

# Handlers deliberately not registered because the native UI they drive is not
# reconstructed yet; each one must be explained in findings.md.
UNMAPPED: dict[int, str] = {}

GATEWAY_KEYS = (
    "UILM_MSG_GATEWAY_NOT_IN_SERVICE",
    "UILM_MSG_FAILED_INIT_NETENGINE",
    "UILM_MSG_DETECTED_ABNORMAL_DIRECTX",
    "UILM_MSG_DETECTED_ABNORMAL_MODULE",
    "UILM_MSG_DETECTED_PATCH_DIABLE",
    "UILM_MSG_SERVICE_GATEWAY_CONNECT",
    "UILM_MSG_SERVICE_GATEWAY_SELECT",
    "UILM_MSG_FAILED_PATCH",
)


def main() -> int:
    failures: list[str] = []
    checked = 0

    native = {entry["msg"] for entry in MAPS[".?AVCBSClientDlg@@"]["entries"]}
    for msg, body in NATIVE_BODIES.items():
        checked += 1
        if msg not in native:
            failures.append(f"native map lost message 0x{msg:X} ({body})")
        marker = f"ON_MESSAGE(0x{msg:03X}"
        if msg in UNMAPPED:
            if marker in CLIENT:
                failures.append(f"0x{msg:X} mapped without a UI target")
            if body not in FINDINGS:
                failures.append(f"findings.md does not document the 0x{msg:X} gap ({body})")
        elif marker not in CLIENT:
            failures.append(f"CBSClientDlg: 0x{msg:X} handler missing ({marker})")

    for key in GATEWAY_KEYS:
        checked += 1
        if key not in CLIENT:
            failures.append(f"gateway message key unused: {key}")

    for marker, reason in (
        ('"SR_Client"', "native service name"),
        ("StartupAndConnect", "CClientNet handshake"),
        ("BindWindowHandle", "notification window binding"),
        ("GetConnectingFlag", "0x7E8 connect guard"),
        ("RequestCharacterList", "sub_437C00 live-session branch"),
        ("BuildGatewayCandidates", "sub_438330 channel list"),
        ("SetCurrentDirectoryA(m_clientRoot.c_str())", "sub_438CA0 working directory"),
    ):
        checked += 1
        if marker not in CLIENT:
            failures.append(f"CBSClientDlg: {reason} missing ({marker})")

    for marker, reason in (
        ('cipher.Initialize(reinterpret_cast<const uint8_t*>("SILKROAD"), 8)', "SV.T Blowfish key"),
        ("CBlowFish cipher", "SV.T Blowfish instance"),
        ('"GATEPORT.TXT"', "gateway port file"),
        ('"SV.T"', "client version file"),
        ("std::strtoul", "ASCII port and version parse"),
    ):
        checked += 1
        if marker not in MANAGERS:
            failures.append(f"Managers: {reason} missing ({marker})")

    for marker, reason in (
        ("sub_438CA0", "handshake body"),
        ("sub_439000", "result interpretation"),
        ("192.168.1.120:15779", "live gateway session"),
    ):
        checked += 1
        if marker not in FINDINGS:
            failures.append(f"findings.md: {reason} missing ({marker})")

    print(f"checked {checked} gateway anchors, {len(failures)} failures")
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
