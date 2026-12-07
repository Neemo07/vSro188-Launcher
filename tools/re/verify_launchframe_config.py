"""Verify the repo launch-frame config and the loose Media\\resinfo fallback.

Checks that can fail:
  * Media\\resinfo\\iflaunchframe.txt exists, decodes as UTF-8, and parses to
    article mode (the shipped default must not silently change the launcher)
  * the file is not already present in Media.pk2, so the deployed client keeps
    its current article behaviour
  * the picture path rule the parser applies is consistent with where the file
    says assets live
"""
from __future__ import annotations

import ctypes
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "pk2"))
import pk2io  # noqa: E402

CONFIG = ROOT / "Media" / "resinfo" / "iflaunchframe.txt"
CLIENT = Path(r"C:\Users\ImPro\Downloads\Client")


class SFindFileData(ctypes.Structure):
    _fields_ = [
        ("creationTime", ctypes.c_uint64), ("lastWriteTime", ctypes.c_uint64),
        ("reserved", ctypes.c_uint64), ("entryPosition", ctypes.c_uint64),
        ("fileSizeLow", ctypes.c_uint32), ("entryType", ctypes.c_uint8),
        ("name", ctypes.c_char * 89), ("win32FindDataRaw", ctypes.c_byte * 320),
    ]


def parse_config(text: str) -> dict[str, str]:
    """Mirror launcher::ParseLaunchFrameConfig's key handling."""
    values: dict[str, str] = {}
    position = 3 if text.startswith("\ufeff") else 0
    while position <= len(text):
        newline = text.find("\n", position)
        line = text[position:newline if newline != -1 else len(text)].strip()
        position = len(text) + 1 if newline == -1 else newline + 1
        if not line or line[0] in "#;":
            continue
        if "=" not in line:
            continue
        key, _, value = line.partition("=")
        key = key.strip().lower()
        value = value.strip()
        if key in ("youtube", "picture"):
            lowered = value.lower()
            if lowered in ("true", "1", "yes", "on"):
                values[key] = "true"
            elif lowered in ("false", "0", "no", "off"):
                values[key] = "false"
            else:
                return {"__error__": f"invalid boolean for {key}: {value!r}"}
        elif key in ("youtube_url", "picture_url", "picture_file"):
            values[key] = value
    return values


def main() -> int:
    failures: list[str] = []

    if not CONFIG.is_file():
        print(f"FAIL: {CONFIG.relative_to(ROOT)} is missing")
        return 1

    raw = CONFIG.read_bytes()
    try:
        text = raw.decode("utf-8")
    except UnicodeDecodeError as error:
        print(f"FAIL: not valid UTF-8: {error}")
        return 1
    print(f"config {len(raw)} bytes, {len(text.splitlines())} lines")

    values = parse_config(text)
    if "__error__" in values:
        failures.append(values["__error__"])

    # The shipped default must stay the article window: a config that enables a
    # mode out of the box would change the launcher for every deployment.
    youtube = values.get("youtube") == "true"
    picture = values.get("picture") == "true"
    if youtube or picture:
        failures.append("shipped config enables a launch-frame mode; default must be article")
    else:
        print("default mode: article (both flags false)")

    # Every documented key must be present and parseable so operators can just
    # flip a flag rather than look the names up.
    for key in ("youtube", "youtube_url", "picture", "picture_url", "picture_file"):
        if key not in values:
            failures.append(f"config is missing the {key} key")
    if "youtube_url" in values and "youtube.com/watch" not in values["youtube_url"]:
        failures.append("youtube_url is not a watch URL, so the example is misleading")
    if "picture_file" in values:
        picture_file = values["picture_file"]
        if Path(picture_file).is_absolute() or ".." in Path(picture_file).parts:
            failures.append(f"picture_file {picture_file!r} is not a resinfo-relative path")
        else:
            # The parser resolves relatives under resinfo\, so the file must be
            # documented as living there, not beside the config itself.
            print(f"picture_file: {picture_file} (resolves under resinfo\\)")

    # The live archive must not already carry the entry, otherwise the deployed
    # client would switch modes without the operator knowing.
    archive = CLIENT / "Media.pk2"
    if archive.is_file():
        pk2io.SFindFileData = SFindFileData
        with pk2io.Pk2(archive) as pk2:
            existing = pk2.read("resinfo\\iflaunchframe.txt")
        if existing is None:
            print("Media.pk2: no resinfo\\iflaunchframe.txt (deployed client stays article)")
        else:
            failures.append(
                f"Media.pk2 already carries resinfo\\iflaunchframe.txt ({len(existing)} bytes); "
                "the shipped config would compete with it")
    else:
        print(f"Media.pk2 not at {archive}; skipped the archive check")

    if failures:
        for failure in failures:
            print(f"FAIL: {failure}")
        print(f"failures={len(failures)}")
        return 1
    print("launch-frame config consistent")
    return 0


if __name__ == "__main__":
    sys.exit(main())
