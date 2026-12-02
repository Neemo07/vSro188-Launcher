"""Prove every launcher spec row is implemented or unreachable.

`launcher\\refresources.txt` ships inside Media.pk2 and is the only geometry
table the native launcher reads. `sub_448A00` resolves a row id to four ints; a
row without a call site cannot affect the shipped binary.

Each of the 66 live rows in the fixture gets one disposition:

* ``applied``    - the rebuild uses the row and the source carries its numbers.
* ``superseded`` - the shipped image never resolves the row (no call site), so
                   only the replacement rows in the same fixture can paint.
* ``inert``      - the image resolves the row but the control never becomes
                   visible (hidden at creation, discarded, or clipped away).
* ``retired``    - the image resolves the row, but the rebuild drops it on
                   purpose; the reason is recorded here.

The check re-reads the fixture (so a changed table fails), re-parses the
rebuild's geometry, and re-scans ``Silkroad.exe.c`` for the resolved id set. It
fails on an unclassified row, a stale disposition, a geometry drift, a missing
native anchor, or an ``IEXPLORE`` reference in the rebuild.

Report: evidence/launcher-specs/report.json
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FIXTURE = ROOT / "tools" / "re" / "fixtures" / "refresources.txt"
DUMP = ROOT / "Silkroad.exe.c"
DIALOGS = ROOT / "Silkroad" / "Launcher" / "app" / "Dialogs.cpp"
CLIENT = ROOT / "Silkroad" / "Launcher" / "app" / "BSClientDlg.cpp"
CONTROLS = ROOT / "Silkroad" / "Launcher" / "ui" / "LauncherControls.cpp"
LAUNCHER_DIR = ROOT / "Silkroad" / "Launcher"
REPORT = ROOT / "evidence" / "launcher-specs" / "report.json"

ROW_RE = re.compile(r"^\s*\{\s*(\d+)\s*,\s*([^,]+),([^,]+),([^,]+),([^}]+)\}")
SPEC_RE = re.compile(
    r"constexpr SSpecRect\s+(\w+)\s*\{\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*,\s*(-?\d+)\s*\}"
)
INT_RE = re.compile(r"constexpr (?:int|int32_t)\s+(\w+)\s*=\s*(-?\d+)\s*;")
BUTTON_RE = re.compile(r"case (ID_LAUNCHER_\w+):\s*return CRect\(([^)]*)\);")
HEADER_RE = re.compile(r"CRect\((\d+), (\d+), (\d+) \+ (\d+), (\d+) \+ (\d+)\)")
CALL_RE = re.compile(r"sub_448A00\([^,]+, ?(\d+)\)")

# Native functions that prove how an inert or retired row is handled.
NATIVE_ANCHORS = {
    10: ("//----- (00452770)", "v2 = sub_448A00(v4, 10);"),
    12: ("//----- (00455900)", "v8 = sub_448A00(v26, 12);"),
    1006: ("//----- (0044D200)", "sub_448A00(v3, 1006);"),
    2010: ("//----- (00452C50)", "v47 = sub_448A00(&v73, 2010);"),
}

# Rows the shipped image never resolves. The note names what replaced them.
SUPERSEDED = {
    1007: "resolution spinner -> spec 1100 combo",
    1008: "graphic-quality spinner -> specs 1102/1103/1104/1105",
    1009: "brightness spinner -> spec 1101 combo",
    1010: "sound-on box -> spec 1107",
    1011: "sound-off box -> spec 1108",
    1012: "option confirm -> spec 1109",
    1016: "division select -> spec 9 window",
    1017: "division select OK -> spec 11 row click",
    1018: "language combo -> spec 1106",
    2000: "resolution label -> spec 2100",
    2001: "graphic-quality label -> specs 2102/2103",
    2002: "brightness label -> spec 2101",
    2003: "sound label -> spec 2105",
    2004: "sound-on label -> spec 2106",
    2005: "sound-off label -> spec 2107",
    2014: "selected-division name -> division_select.dat overlay",
    2015: "language label -> spec 2104",
    3000: "resolution group box -> config_box.dat at spec 1100",
    3001: "graphic-quality group box -> config_box.dat at specs 1104/1105",
    3002: "brightness group box -> config_box.dat at spec 1101",
}

INERT = {
    10: "sub_452770 creates the scrollbar at the spec-10 origin, then hides it; "
        "the 121 px list shows five rows and never scrolls.",
    1006: "sub_44D200 resolves the rect, discards it, and calls sub_44CD00, which "
          "creates the article scrollbar at id 1005.",
    2010: "sub_452C50 draws the selected-division line at y=256 in a 121 px window; "
          "the row is clipped away.",
}

RETIRED = {
    12: "CToolBarManager (sub_455900) creates the IE start-page banner here; its "
        "click handler (sub_4554C0) writes the IE Start Page registry. Web links "
        "now go to the system default browser, so the banner is dropped.",
}


def spec_value(text: str) -> int:
    """Evaluate the one arithmetic form the fixture uses (274-22)."""
    match = re.fullmatch(r"\s*(\d+)\s*([-+])\s*(\d+)\s*", text)
    if match:
        left, operator, right = int(match.group(1)), match.group(2), int(match.group(3))
        return left - right if operator == "-" else left + right
    if re.fullmatch(r"\s*\d+\s*", text):
        return int(text)
    raise ValueError(f"unsupported spec value {text!r}")


def load_fixture() -> dict[int, tuple[int, int, int, int]]:
    rows: dict[int, tuple[int, int, int, int]] = {}
    text = FIXTURE.read_bytes().decode("cp949", "replace")
    for line in text.splitlines():
        if line.lstrip().startswith("//"):
            continue
        match = ROW_RE.match(line)
        if match:
            rows[int(match.group(1))] = tuple(
                spec_value(match.group(index)) for index in range(2, 6)
            )
    return rows


def parse_spec_rects() -> dict[str, tuple[int, int, int, int]]:
    text = DIALOGS.read_text(encoding="utf-8")
    return {
        match.group(1): tuple(int(match.group(index)) for index in range(2, 6))
        for match in SPEC_RE.finditer(text)
    }


def parse_ints() -> dict[str, int]:
    ints: dict[str, int] = {}
    for path in (DIALOGS, CLIENT):
        for match in INT_RE.finditer(path.read_text(encoding="utf-8")):
            ints[match.group(1)] = int(match.group(2))
    return ints


def eval_arg(text: str, ints: dict[str, int]) -> int:
    text = text.strip()
    if text in ints:
        return ints[text]
    match = re.fullmatch(r"(-?\d+)\s*([+-])\s*(-?\d+)", text)
    if match:
        left, operator, right = int(match.group(1)), match.group(2), int(match.group(3))
        return left + right if operator == "+" else left - right
    return int(text)


def parse_buttons(ints: dict[str, int]) -> dict[str, tuple[int, int, int, int]]:
    buttons: dict[str, tuple[int, int, int, int]] = {}
    text = CLIENT.read_text(encoding="utf-8")
    for match in BUTTON_RE.finditer(text):
        left, top, right, bottom = (eval_arg(part, ints) for part in match.group(2).split(","))
        buttons[match.group(1)] = (left, top, right - left, bottom - top)
    return buttons


class CheckError(Exception):
    pass


def need(mapping: dict, key, what: str):
    if key not in mapping:
        raise CheckError(f"{what} {key!r} not found")
    return mapping[key]


def rect(name: str):
    return lambda ctx: need(ctx["rects"], name, "rect")


def button(macro: str):
    return lambda ctx: need(ctx["buttons"], macro, "button")


def division_window(ctx):
    text = DIALOGS.read_text(encoding="utf-8")
    match = re.search(
        r"MoveWindow\((\d+), (\d+), kDivisionWindowWidth, kDivisionWindowHeight, TRUE\);", text
    )
    if not match:
        raise CheckError("division window MoveWindow not found")
    return (int(match.group(1)), int(match.group(2)),
            need(ctx["ints"], "kDivisionWindowWidth", "constant"),
            need(ctx["ints"], "kDivisionWindowHeight", "constant"))


def division_list(ctx):
    ints = ctx["ints"]
    return (need(ints, "kDivisionListLeft", "constant"),
            need(ints, "kDivisionListTop", "constant"),
            need(ints, "kDivisionListWidth", "constant"),
            need(ints, "kDivisionRowHeight", "constant"))


def main_window(ctx):
    match = re.search(
        r"MoveWindow\(windowRect\.left, windowRect\.top, (\d+), (\d+), TRUE\);",
        CLIENT.read_text(encoding="utf-8"),
    )
    if not match:
        raise CheckError("main window MoveWindow not found")
    return (0, 0, int(match.group(1)), int(match.group(2)))


def config_window(ctx):
    match = re.search(r"MoveWindow\((\d+), (\d+), (\d+), (\d+), FALSE\);",
                      DIALOGS.read_text(encoding="utf-8"))
    if not match:
        raise CheckError("config window MoveWindow not found")
    return tuple(int(match.group(index)) for index in range(1, 5))


def headline(ctx):
    ints = ctx["ints"]
    return (need(ints, "kHeadlineLeft", "constant"),
            need(ints, "kHeadlineTop", "constant"),
            need(ints, "kHeadlineWidth", "constant"),
            need(ints, "kHeadlineHeight", "constant"))


def division_header(x: int):
    def get(ctx):
        text = DIALOGS.read_text(encoding="utf-8")
        for match in HEADER_RE.finditer(text):
            left, top, right_at, width, bottom_at, height = (int(value) for value in match.groups())
            if left == x and right_at == left and bottom_at == top:
                return (left, top, width, height)
        raise CheckError(f"division header at x={x} not found")
    return get


def division_column(pattern: str, kind: str):
    def get(ctx):
        match = re.search(pattern, ctx["controls"])
        if not match:
            raise CheckError(f"row column {pattern!r} not found")
        if kind == "left":
            return (int(match.group(1)), 0, 0, 0)
        return (int(match.group(1)), 0, int(match.group(2)), 0)
    return get


def patch_overlay(ctx):
    match = re.search(
        r"constexpr RECT kPatchOverlayRect\{(\d+), (\d+), (\d+) \+ (\d+), (\d+) \+ (\d+)\};",
        CLIENT.read_text(encoding="utf-8"),
    )
    if not match:
        raise CheckError("kPatchOverlayRect not found")
    left, top, right_at, width, bottom_at, height = (int(value) for value in match.groups())
    if right_at != left or bottom_at != top:
        raise CheckError("kPatchOverlayRect is not x+w / y+h")
    return (left, top, width, height)


# id -> (getter, compared fixture fields, override, note). With an override the
# getter's tuple replaces the fixture row and the note explains the difference.
APPLIED = {
    1: (main_window, (2, 3), None, "window origin comes from the 0,0 dialog template"),
    2: (rect("kSpecDownloadWindow"), (0, 1, 2, 3), None, ""),
    3: (rect("kSpecArticlePage"), (0, 1, 2, 3), None, ""),
    4: (rect("kSpecArticleScroll"), (0, 1, 2, 3), (313, 23, 18, 194),
        "native keeps the 313,23 origin but takes the extent from scroll_back.dat "
        "via GetObjectA in sub_444600; the spec-4 height 226 is the slot"),
    5: (headline, (0, 1, 2, 3), None, ""),
    6: (config_window, (0, 1, 2, 3), None, ""),
    7: (rect("kSpecGaugePercent"), (0, 1, 2, 3), None, ""),
    8: (rect("kSpecGaugeFile"), (0, 1, 2, 3), None, ""),
    9: (division_window, (0, 1, 2, 3), None, ""),
    11: (division_list, (0, 1, 2, 3), None, ""),
    1000: (button("ID_LAUNCHER_HOME"), (0, 1, 2, 3), None, ""),
    1001: (button("ID_LAUNCHER_OPTION"), (0, 1, 2, 3), None, ""),
    1002: (button("ID_LAUNCHER_GUIDE"), (0, 1, 2, 3), None, ""),
    1003: (button("ID_LAUNCHER_MOVIE"), (0, 1, 2, 3), None, ""),
    1004: (button("ID_LAUNCHER_EXIT"), (0, 1, 2, 3), None, ""),
    1005: (button("ID_LAUNCHER_START"), (0, 1, 2, 3), None, ""),
    1100: (rect("kSpecResolutionCombo"), (0, 1, 2, 3), None, ""),
    1101: (rect("kSpecBrightnessCombo"), (0, 1, 2, 3), None, ""),
    1102: (rect("kSpecGraphic1Check"), (0, 1, 2, 3), None, ""),
    1103: (rect("kSpecGraphic2Check"), (0, 1, 2, 3), None, ""),
    1104: (rect("kSpecGraphic1Combo"), (0, 1, 2, 3), None, ""),
    1105: (rect("kSpecGraphic2Combo"), (0, 1, 2, 3), None, ""),
    1106: (rect("kSpecLanguageCombo"), (0, 1, 2, 3), None, ""),
    1107: (rect("kSpecSoundOn"), (0, 1, 2, 3), None, ""),
    1108: (rect("kSpecSoundOff"), (0, 1, 2, 3), None, ""),
    1109: (rect("kSpecOkButton"), (0, 1, 2, 3), None, ""),
    2007: (division_header(36), (0, 1, 2, 3), None, ""),
    2008: (division_header(157), (0, 1, 2, 3), None, ""),
    2009: (division_header(211), (0, 1, 2, 3), None, ""),
    2011: (division_column(r"CRect nameRect\((\d+), 0,", "left"), (0,), None, ""),
    2012: (division_column(r"CRect pingRect\((\d+), 0, (\d+),", "ping"), (0, 2), None, ""),
    2013: (division_column(r"CRect conditionRect\((\d+), 0,", "left"), (0,), None, ""),
    2100: (rect("kSpecLabelResolution"), (0, 1, 2, 3), None, ""),
    2101: (rect("kSpecLabelBrightness"), (0, 1, 2, 3), None, ""),
    2102: (rect("kSpecLabelGraphic1"), (0, 1, 2, 3), None, ""),
    2103: (rect("kSpecLabelGraphic2"), (0, 1, 2, 3), None, ""),
    2104: (rect("kSpecLabelLanguage"), (0, 1, 2, 3), None, ""),
    2105: (rect("kSpecLabelSound"), (0, 1, 2, 3), None, ""),
    2106: (rect("kSpecLabelTurnOn"), (0, 1, 2, 3), None, ""),
    2107: (rect("kSpecLabelTurnOff"), (0, 1, 2, 3), None, ""),
    3003: (patch_overlay, (0, 1, 2, 3), None, ""),
    3004: (rect("kSpecArticleCaption"), (0, 1, 2, 3), None, ""),
}


def resolved_ids() -> set[int]:
    text = DUMP.read_text(encoding="utf-8", errors="replace")
    return {int(match.group(1)) for match in CALL_RE.finditer(text)}


def check_native_anchor(func_header: str, line: str) -> None:
    text = DUMP.read_text(encoding="utf-8", errors="replace")
    if func_header not in text:
        raise CheckError(f"native function {func_header!r} missing")
    if line not in text:
        raise CheckError(f"native line {line!r} missing")


def iexplore_refs() -> list[str]:
    hits = []
    for path in LAUNCHER_DIR.rglob("*"):
        if path.is_file() and path.suffix.lower() in {".cpp", ".h", ".rc", ".txt"}:
            if "IEXPLORE" in path.read_text(encoding="utf-8", errors="replace").upper():
                hits.append(str(path.relative_to(ROOT)))
    return hits


def main() -> int:
    rows = load_fixture()
    resolved = resolved_ids()
    ctx = {
        "rects": parse_spec_rects(),
        "ints": parse_ints(),
        "buttons": parse_buttons(parse_ints()),
        "controls": CONTROLS.read_text(encoding="utf-8"),
    }

    known = set(APPLIED) | set(SUPERSEDED) | set(INERT) | set(RETIRED)
    failures: list[str] = []
    report: list[dict] = []

    for row_id in sorted(set(rows) - known):
        failures.append(f"{row_id}: fixture row has no disposition")
    for row_id in sorted(known - set(rows)):
        failures.append(f"{row_id}: disposition has no fixture row")

    for row_id, row in sorted(rows.items()):
        detail = ""
        actual = None
        if row_id in APPLIED:
            disposition = "applied"
            getter, indexes, override, note = APPLIED[row_id]
            want_source = override if override is not None else row
            try:
                got = getter(ctx)
                if row_id not in resolved:
                    raise CheckError("row is not resolved by sub_448A00")
                expected = tuple(want_source[index] for index in indexes)
                actual = tuple(got[index] for index in indexes)
                if actual != expected:
                    raise CheckError(f"geometry drift: source {actual} != spec {expected}")
                detail = note or str(got)
            except CheckError as error:
                failures.append(f"{row_id}: applied check failed: {error}")
                detail = str(error)
        elif row_id in SUPERSEDED:
            disposition = "superseded"
            detail = SUPERSEDED[row_id]
            if row_id in resolved:
                failures.append(f"{row_id}: disposed as superseded but sub_448A00 resolves it")
        elif row_id in INERT:
            disposition = "inert"
            detail = INERT[row_id]
            if row_id not in resolved:
                failures.append(f"{row_id}: disposed as inert but nothing resolves it")
            try:
                check_native_anchor(*NATIVE_ANCHORS[row_id])
            except CheckError as error:
                failures.append(f"{row_id}: native anchor missing: {error}")
        else:
            disposition = "retired"
            detail = RETIRED[row_id]
            if row_id not in resolved:
                failures.append(f"{row_id}: disposed as retired but nothing resolves it")
            try:
                check_native_anchor(*NATIVE_ANCHORS[row_id])
            except CheckError as error:
                failures.append(f"{row_id}: native anchor missing: {error}")
        report.append({"id": row_id, "spec": row, "disposition": disposition,
                       "detail": detail, "checked": actual})

    for path in iexplore_refs():
        failures.append(f"IEXPLORE reference left in {path}")

    counts = {name: sum(1 for item in report if item["disposition"] == name)
              for name in ("applied", "superseded", "inert", "retired")}
    REPORT.parent.mkdir(parents=True, exist_ok=True)
    REPORT.write_text(json.dumps({
        "fixture": str(FIXTURE.relative_to(ROOT)),
        "summary": {"rows": len(rows), **counts, "failures": len(failures)},
        "rows": report,
        "failures": failures,
    }, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    print(f"rows={len(rows)} applied={counts['applied']} superseded={counts['superseded']} "
          f"inert={counts['inert']} retired={counts['retired']}")
    for failure in failures:
        print(f"FAIL {failure}")
    if not failures:
        print("launcher spec coverage OK")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
