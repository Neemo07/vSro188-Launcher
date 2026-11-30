"""Editor for the launcher entries inside Media.pk2.

Three files decide what the launcher shows and where it connects:

    SV.T              client version (Blowfish, key "SILKROAD")
    GATEPORT.TXT      gateway port
    DIVISIONINFO.TXT  service type byte, then divisions and their addresses

This tool edits those three and nothing else.  It writes through the shipped
``GFXFileManager.dll``, so the archive stays in the format the client reads.

Usage:

    python pk2_editor.py                     open the window
    python pk2_editor.py --pk2 <path>        open the window on a given archive
    python pk2_editor.py --dump <path>       print the entries as JSON
    python pk2_editor.py --restore <path>    put back the last backup
"""
from __future__ import annotations

import argparse
import base64
import json
import sys
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, messagebox, ttk

sys.path.insert(0, str(Path(__file__).resolve().parent))

from pk2io import (  # noqa: E402
    Pk2,
    Pk2Error,
    decode_divisioninfo,
    decode_port,
    decode_svt,
    encode_divisioninfo,
    encode_port,
    encode_svt,
)

SVT = "SV.T"
PORT = "GATEPORT.TXT"
DIVISION = "DIVISIONINFO.TXT"
BACKUP_SUFFIX = ".launcher_entries.json"


def parse_division(raw: bytes | None) -> tuple[int, list[tuple[str, list[str]]]]:
    if raw is None:
        return 0, []
    return decode_divisioninfo(raw)


def load_all(archive: Path) -> dict:
    """Reads and decodes everything the window shows."""
    with Pk2(archive) as pk2:
        raw = {name: pk2.read(name) for name in (SVT, PORT, DIVISION)}
    content_id, divisions = parse_division(raw[DIVISION])
    return {
        "version": decode_svt(raw[SVT]) if raw[SVT] is not None else None,
        "port": decode_port(raw[PORT]) if raw[PORT] is not None else None,
        "content_id": content_id if raw[DIVISION] is not None else None,
        "divisions": divisions,
        "present": {name: raw[name] is not None for name in raw},
        "raw": raw,
    }


def backup_entries(archive: Path) -> Path:
    """Saves the three entries beside the archive so --restore can put them back."""
    state = load_all(archive)
    blob = {
        "archive": str(archive),
        "entries": {
            name: (None if data is None else base64.b64encode(data).decode("ascii"))
            for name, data in state["raw"].items()
        },
    }
    target = archive.with_name(archive.name + BACKUP_SUFFIX)
    target.write_text(json.dumps(blob, indent=2), encoding="utf-8")
    return target


def restore_entries(archive: Path) -> None:
    source = archive.with_name(archive.name + BACKUP_SUFFIX)
    if not source.is_file():
        raise Pk2Error(f"no backup beside the archive: {source.name}")
    blob = json.loads(source.read_text(encoding="utf-8"))
    with Pk2(archive) as pk2:
        pk2.reopen(writable=True)
        for name, encoded in blob["entries"].items():
            if encoded is not None:
                pk2.write(name, base64.b64decode(encoded))


def save_all(archive: Path, version: int, port: int, content_id: int,
             divisions: list[tuple[str, list[str]]]) -> None:
    """Backs up, then writes the three entries in one session."""
    backup_entries(archive)
    payload = {
        SVT: encode_svt(version),
        PORT: encode_port(port),
        DIVISION: encode_divisioninfo(content_id, divisions),
    }
    with Pk2(archive) as pk2:
        pk2.reopen(writable=True)
        for name, data in payload.items():
            pk2.write(name, data)
    # Read back through a fresh handle: the file the client will open.
    check = load_all(archive)
    if check["version"] != version or check["port"] != port:
        raise Pk2Error("the archive did not keep the values that were written")
    if (check["content_id"], check["divisions"]) != (content_id, divisions):
        raise Pk2Error("the division list did not survive the write")


class Editor(tk.Tk):
    """The window: path, divisions, addresses, content id, version, port."""

    def __init__(self, archive: Path | None):
        super().__init__()
        self.title("Silkroad PK2 Editor")
        self.minsize(620, 560)
        self.archive: Path | None = None
        self.state: dict | None = None
        self.division_names: list[str] = []
        self.addresses: dict[str, list[str]] = {}
        self.current: str | None = None

        self._build()
        if archive is not None:
            self.path_var.set(str(archive))
            self.reload()

    # -- layout -----------------------------------------------------------
    def _build(self) -> None:
        pad = {"padx": 8, "pady": 4}
        root = ttk.Frame(self, padding=10)
        root.pack(fill="both", expand=True)

        path_row = ttk.Frame(root)
        path_row.pack(fill="x", **pad)
        ttk.Label(path_row, text="PK2 Path :", width=12).pack(side="left")
        self.path_var = tk.StringVar()
        ttk.Entry(path_row, textvariable=self.path_var).pack(side="left", fill="x", expand=True, padx=(4, 4))
        ttk.Button(path_row, text="...", width=4, command=self.browse).pack(side="left")

        lists = ttk.Frame(root)
        lists.pack(fill="both", expand=True, **pad)

        left = ttk.LabelFrame(lists, text="Division", padding=6)
        left.pack(side="left", fill="both", expand=True, padx=(0, 6))
        self.division_box = tk.Listbox(left, exportselection=False, height=8)
        self.division_box.pack(fill="both", expand=True)
        self.division_box.bind("<<ListboxSelect>>", self._on_division_select)
        division_buttons = ttk.Frame(left)
        division_buttons.pack(fill="x", pady=(6, 0))
        ttk.Button(division_buttons, text="Add", width=7, command=self.add_division).pack(side="left")
        ttk.Button(division_buttons, text="Del", width=7, command=self.del_division).pack(side="right")

        right = ttk.LabelFrame(lists, text="Division URL (gateway address)", padding=6)
        right.pack(side="left", fill="both", expand=True)
        self.address_box = tk.Listbox(right, exportselection=False, height=8)
        self.address_box.pack(fill="both", expand=True)
        address_buttons = ttk.Frame(right)
        address_buttons.pack(fill="x", pady=(6, 0))
        ttk.Button(address_buttons, text="Add", width=7, command=self.add_address).pack(side="left")
        ttk.Button(address_buttons, text="Del", width=7, command=self.del_address).pack(side="right")

        fields = ttk.Frame(root)
        fields.pack(fill="x", **pad)
        ttk.Label(fields, text="Content ID :", width=12).grid(row=0, column=0, sticky="w")
        self.content_var = tk.StringVar()
        ttk.Spinbox(fields, from_=0, to=255, textvariable=self.content_var, width=8).grid(
            row=0, column=1, sticky="w")
        ttk.Label(fields, text="Version :", width=10).grid(row=1, column=0, sticky="w", pady=(6, 0))
        self.version_var = tk.StringVar()
        ttk.Entry(fields, textvariable=self.version_var, width=10).grid(
            row=1, column=1, sticky="w", pady=(6, 0))
        ttk.Label(fields, text="Port :", width=8).grid(row=1, column=2, sticky="e", padx=(24, 4))
        self.port_var = tk.StringVar()
        ttk.Entry(fields, textvariable=self.port_var, width=10).grid(row=1, column=3, sticky="w")

        actions = ttk.Frame(root)
        actions.pack(fill="x", **pad)
        ttk.Button(actions, text="Save", width=12, command=self.save).pack(side="left")
        ttk.Button(actions, text="Reload", width=12, command=self.reload).pack(side="left", padx=6)
        ttk.Button(actions, text="Cancel", width=12, command=self.destroy).pack(side="right")

        self.status_var = tk.StringVar(value="Open an archive to begin.")
        ttk.Label(root, textvariable=self.status_var, anchor="w", relief="sunken", padding=4).pack(
            fill="x", **pad)

    # -- actions ----------------------------------------------------------
    def browse(self) -> None:
        chosen = filedialog.askopenfilename(
            title="Select Media.pk2",
            filetypes=[("PK2 archive", "*.pk2"), ("All files", "*.*")],
            initialdir=str(Path(self.path_var.get()).parent) if self.path_var.get() else None)
        if chosen:
            self.path_var.set(chosen)
            self.reload()

    def reload(self) -> None:
        raw_path = self.path_var.get().strip().strip('"')
        if not raw_path:
            self.status_var.set("Enter the path to Media.pk2.")
            return
        archive = Path(raw_path)
        try:
            state = load_all(archive)
        except (Pk2Error, OSError) as exc:
            self.status_var.set(f"Cannot read the archive: {exc}")
            messagebox.showerror("Silkroad PK2 Editor", str(exc))
            return
        self.archive = archive
        self.state = state
        self.division_names = [name for name, _ in state["divisions"]]
        self.addresses = {name: list(items) for name, items in state["divisions"]}
        self.current = self.division_names[0] if self.division_names else None
        self.content_var.set("" if state["content_id"] is None else str(state["content_id"]))
        self.version_var.set("" if state["version"] is None else str(state["version"]))
        self.port_var.set("" if state["port"] is None else str(state["port"]))
        self._refresh_divisions()
        self._refresh_addresses()
        missing = [name for name, ok in state["present"].items() if not ok]
        note = f"  Missing: {', '.join(missing)}" if missing else ""
        self.status_var.set(
            f"{archive.name}: {len(self.division_names)} division(s), "
            f"version {self.version_var.get() or '?'}, port {self.port_var.get() or '?'}{note}")

    def _refresh_divisions(self) -> None:
        self.division_box.delete(0, "end")
        for name in self.division_names:
            self.division_box.insert("end", name)
        if self.current in self.division_names:
            index = self.division_names.index(self.current)
            self.division_box.selection_set(index)
            self.division_box.see(index)

    def _refresh_addresses(self) -> None:
        self.address_box.delete(0, "end")
        for address in self.addresses.get(self.current or "", []):
            self.address_box.insert("end", address)

    def _on_division_select(self, _event=None) -> None:
        selection = self.division_box.curselection()
        self.current = self.division_names[selection[0]] if selection else None
        self._refresh_addresses()

    def _ask(self, title: str, prompt: str, initial: str = "") -> str | None:
        dialog = tk.Toplevel(self)
        dialog.title(title)
        dialog.transient(self)
        dialog.resizable(False, False)
        ttk.Label(dialog, text=prompt, padding=(10, 10, 10, 4)).pack(anchor="w")
        value = tk.StringVar(value=initial)
        entry = ttk.Entry(dialog, textvariable=value, width=40)
        entry.pack(fill="x", padx=10)
        entry.focus_set()
        entry.select_range(0, "end")
        result: dict[str, str | None] = {"value": None}

        def accept(_event=None) -> None:
            result["value"] = value.get().strip()
            dialog.destroy()

        buttons = ttk.Frame(dialog, padding=10)
        buttons.pack(fill="x")
        ttk.Button(buttons, text="OK", width=8, command=accept).pack(side="right")
        ttk.Button(buttons, text="Cancel", width=8, command=dialog.destroy).pack(side="right", padx=6)
        dialog.bind("<Return>", accept)
        dialog.bind("<Escape>", lambda _e: dialog.destroy())
        dialog.grab_set()
        self.wait_window(dialog)
        return result["value"] or None

    def add_division(self) -> None:
        name = self._ask("Add division", "Division name (for example DIV01):")
        if not name:
            return
        if not name.isascii() or not name.isprintable() or len(name) > 64:
            messagebox.showerror("Silkroad PK2 Editor", "Use plain ASCII, 64 characters at most.")
            return
        if name in self.addresses:
            messagebox.showerror("Silkroad PK2 Editor", f"{name} is already in the list.")
            return
        self.division_names.append(name)
        self.addresses[name] = []
        self.current = name
        self._refresh_divisions()
        self._refresh_addresses()
        self.status_var.set(f"Added {name}. Give it at least one gateway address.")

    def del_division(self) -> None:
        if self.current is None:
            return
        if not messagebox.askyesno("Silkroad PK2 Editor",
                                   f"Remove {self.current} and its addresses?"):
            return
        removed = self.current
        self.division_names.remove(removed)
        self.addresses.pop(removed, None)
        self.current = self.division_names[0] if self.division_names else None
        self._refresh_divisions()
        self._refresh_addresses()
        self.status_var.set(f"Removed {removed}.")

    def add_address(self) -> None:
        if self.current is None:
            messagebox.showinfo("Silkroad PK2 Editor", "Select a division first.")
            return
        address = self._ask("Add gateway address",
                            f"Address for {self.current} (IP or host name):")
        if not address:
            return
        if not address.isascii() or not address.isprintable() or len(address) > 255:
            messagebox.showerror("Silkroad PK2 Editor", "Use plain ASCII, 255 characters at most.")
            return
        self.addresses[self.current].append(address)
        self._refresh_addresses()
        self.status_var.set(f"{self.current}: {len(self.addresses[self.current])} address(es).")

    def del_address(self) -> None:
        selection = self.address_box.curselection()
        if self.current is None or not selection:
            return
        index = selection[0]
        removed = self.addresses[self.current].pop(index)
        self._refresh_addresses()
        self.status_var.set(f"Removed {removed} from {self.current}.")

    def save(self) -> None:
        if self.archive is None:
            messagebox.showinfo("Silkroad PK2 Editor", "Open an archive first.")
            return
        try:
            version = int(self.version_var.get().strip())
            port = int(self.port_var.get().strip())
            content_id = int(self.content_var.get().strip())
        except ValueError:
            messagebox.showerror("Silkroad PK2 Editor",
                                 "Version, port and content id must be whole numbers.")
            return
        if not 0 < version < 4_000_000_000:
            messagebox.showerror("Silkroad PK2 Editor", "Version must be a positive number.")
            return
        if not 0 < port < 65536:
            messagebox.showerror("Silkroad PK2 Editor", "Port must be between 1 and 65535.")
            return
        if not 0 <= content_id <= 255:
            messagebox.showerror("Silkroad PK2 Editor", "Content id must be between 0 and 255.")
            return
        empty = [name for name in self.division_names if not self.addresses.get(name)]
        if empty:
            messagebox.showerror("Silkroad PK2 Editor",
                                 f"These divisions have no address: {', '.join(empty)}")
            return
        if not messagebox.askyesno(
                "Silkroad PK2 Editor",
                "Write version, port and divisions into the archive?\n\n"
                f"Version {version}, port {port}, content id {content_id}, "
                f"{len(self.division_names)} division(s).\n\n"
                "The previous entries are saved beside the archive."):
            return
        divisions = [(name, list(self.addresses[name])) for name in self.division_names]
        try:
            save_all(self.archive, version, port, content_id, divisions)
        except (Pk2Error, OSError) as exc:
            messagebox.showerror("Silkroad PK2 Editor",
                                 f"Save failed: {exc}\n\nClose the launcher and try again.")
            self.status_var.set(f"Save failed: {exc}")
            return
        self.status_var.set(
            f"Saved version {version}, port {port}, {len(divisions)} division(s) to "
            f"{self.archive.name}.")
        messagebox.showinfo("Silkroad PK2 Editor", "Saved.")


def dump(archive: Path) -> int:
    state = load_all(archive)
    report = {
        "archive": str(archive),
        "present": state["present"],
        "version": state["version"],
        "port": state["port"],
        "content_id": state["content_id"],
        "divisions": [{"name": name, "addresses": addresses}
                      for name, addresses in state["divisions"]],
    }
    print(json.dumps(report, indent=2))
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Edit the launcher entries inside Media.pk2.")
    parser.add_argument("--pk2", help="archive to open in the window")
    parser.add_argument("--dump", metavar="ARCHIVE", help="print the entries as JSON")
    parser.add_argument("--restore", metavar="ARCHIVE", help="restore the last backup")
    args = parser.parse_args()

    if args.dump:
        try:
            return dump(Path(args.dump))
        except (Pk2Error, OSError) as exc:
            print(f"FAIL: {exc}")
            return 1
    if args.restore:
        try:
            restore_entries(Path(args.restore))
        except (Pk2Error, OSError) as exc:
            print(f"FAIL: {exc}")
            return 1
        print("restored")
        return 0
    Editor(Path(args.pk2) if args.pk2 else None).mainloop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
