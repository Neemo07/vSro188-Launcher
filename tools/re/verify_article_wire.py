"""Parse the captured 0xA104 article list and assert the documented layout.

The fixture is the bare message payload captured from a live GatewayServer:
u8 count, then per entry
  u16 title length + title bytes
  u16 body length  + body bytes
  6 x u16 timestamp (year, month, day, hour, minute, second)
  u32 checksum
"""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
FIXTURE = ROOT / "tools" / "re" / "fixtures" / "a104_article_list.bin"
EXPECTED_TITLES = ["Test 4", "Test 3", "Test 2", "Test 1"]


def parse(payload: bytes) -> list[dict]:
    pos = 0

    def take(count: int) -> bytes:
        nonlocal pos
        if pos + count > len(payload):
            raise ValueError(f"truncated at {pos}")
        value = payload[pos:pos + count]
        pos += count
        return value

    def u16() -> int:
        return int.from_bytes(take(2), "little")

    def u32() -> int:
        return int.from_bytes(take(4), "little")

    def text() -> str:
        length = u16()
        return take(length).decode("cp949", "replace")

    count = take(1)[0]
    entries = []
    for _ in range(count):
        title = text()
        body = text()
        stamp = tuple(u16() for _ in range(6))
        entries.append({
            "title": title,
            "body": body,
            "year": stamp[0], "month": stamp[1], "day": stamp[2],
            "hour": stamp[3], "minute": stamp[4], "second": stamp[5],
            "checksum": u32(),
        })
    return entries, pos


def main() -> int:
    if not FIXTURE.is_file():
        print(f"FAIL: missing {FIXTURE}")
        return 1
    payload = FIXTURE.read_bytes()
    entries, consumed = parse(payload)
    padding = payload[consumed:]
    failures: list[str] = []
    if len(entries) != 4:
        failures.append(f"parsed {len(entries)} entries")
    if any(padding):
        failures.append(f"{len(padding)} non-zero trailing bytes after the last entry")
    titles = [entry["title"] for entry in entries]
    if titles != EXPECTED_TITLES:
        failures.append(f"titles {titles} != {EXPECTED_TITLES}")
    for entry in entries:
        if (entry["year"], entry["month"], entry["day"]) != (2026, 11, 29):
            failures.append(f"date {entry['title']} {entry['year']}-{entry['month']}-{entry['day']}")
        if not entry["body"]:
            failures.append(f"empty body {entry['title']}")
    print(f"payload={len(payload)} count={len(entries)} consumed={consumed} "
          f"padding={len(padding)}")
    for entry in entries:
        print(f"  {entry['month']:02d}.{entry['day']:02d} {entry['title']!r} "
              f"body={len(entry['body'])}B checksum=0x{entry['checksum']:08X}")
    print(f"failures={len(failures)}")
    for failure in failures:
        print("FAIL:", failure)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
