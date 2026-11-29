"""Shared preconditions for the live launcher verifiers.

The page checks need a client that is not inside the patch flow: while a patch
is running the launcher hides its child pages and stages the downloads in a
``TempPath`` directory beside the archives, so "no pages" there means "patching",
not "broken layout".

Run this file directly to check the predicate itself:

    python tools\\re\\verify_support.py
"""
from __future__ import annotations

import shutil
import sys
import tempfile
from pathlib import Path

SKIP_EXIT = 2


def staging_dir(client: Path) -> Path:
    """Where the patcher stages a payload until the server confirms it."""
    return client / "TempPath"


def mid_patch(client: Path, visible_pages: int) -> bool:
    """True when the launcher has staged a patch and hides its pages."""
    return visible_pages == 0 and staging_dir(client).exists()


def skip_if_mid_patch(client: Path, visible_pages: int) -> bool:
    """Prints the skip notice when a patch is in flight; callers exit SKIP_EXIT."""
    if not mid_patch(client, visible_pages):
        return False
    print("SKIP: client is mid-patch (TempPath staging present); "
          "let the launcher finish one patch run and re-run this check")
    return True


def _self_test() -> int:
    root = Path(tempfile.mkdtemp(prefix="sro_guard_"))
    try:
        inside = root / "patching"
        (inside / "TempPath").mkdir(parents=True)
        clean = root / "clean"
        clean.mkdir()

        cases = [
            ("patching client, no pages", mid_patch(inside, 0), True),
            ("patching client, pages visible", mid_patch(inside, 2), False),
            ("clean client, no pages", mid_patch(clean, 0), False),
            ("clean client, pages visible", mid_patch(clean, 2), False),
        ]
        failures = 0
        for label, observed, expected in cases:
            status = "ok" if observed == expected else "FAIL"
            if observed != expected:
                failures += 1
            print(f"{status}: {label} -> {observed}")
        print("guard self-test passed" if failures == 0 else f"guard self-test failures={failures}")
        return 1 if failures else 0
    finally:
        shutil.rmtree(root, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(_self_test())
