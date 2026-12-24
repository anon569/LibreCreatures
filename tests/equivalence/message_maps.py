#!/usr/bin/env python3
"""Message-map parity: the original's MFC message maps against LC's.

    message_maps.py <CE 10.3 Creatures.exe> [<repository root>]

The original's maps are read from the exe (only read): each is an array of
AFX_MSGMAP_ENTRY {message, code, first id, last id, signature, handler},
24 bytes each, ending in an empty entry.  LC's are read from the
BEGIN_MESSAGE_MAP tables in src/c1.  Both sides become sets of entries:
a window message, a command (or a button click, which is the same
WM_COMMAND), a command update, or a control notification with its code.

Menu commands are routed through the frame, the view, the document and the
application in turn, so those four classes' commands are compared as one
pool.  Everything else is compared class by class.  A difference that is
not in EXPLAINED fails the check: a window message or command the original
handles and LC does not is how L42 (the middle-button drag) and L45 to L48
(the debug console, the favourite places) went unnoticed.

Exit status 1 when a difference is not explained, or when the exe's maps are
not the 14 this table pairs.
"""
import glob
import os
import re
import struct
import sys

# CE 10.3's message maps and the LC class that plays each one's part.
PAIRS = {
    0x004549b0: "C1CaosConsoleDialog",
    0x004550e8: "C1DebugConsoleDialog",
    0x004558fc: "C1EventBar",
    0x00455940: "C1EyeViewWindow",
    0x00456e00: "C1MainFrame",
    0x00457da8: "C1AddFavouritePlaceDialog",
    0x00457f88: "C1RemoveFavouritePlaceDialog",
    0x00459220: "C1WindowsDocument",
    0x0045a798: "C1WindowsView",
    0x0045a99c: "C1ClassifierTipWindow",
    0x0045b0f0: "C1Application",
    0x0045b690: "C1TipDialogWindow",
    0x0045bd70: "C1NativeVolumeDialog",
    0x0045d3f8: "C1WorldStatisticsFrame",
}
COMMAND_POOL = ("C1MainFrame", "C1WindowsDocument", "C1WindowsView", "C1Application")

# Differences with a reason.  ("only original" | "only LC", class or
# "commands", entry).
EXPLAINED = {
    # Commands no menu or accelerator of the original reaches.
    ("only original", "commands", ("CMD", 32772)): "no menu item",
    ("only original", "commands", ("UPD", 32772)): "no menu item",
    ("only original", "commands", ("CMD", 32782)): "no menu item",
    ("only original", "commands", ("CMD", 32784)): "no menu item",
    ("only original", "commands", ("CMD", 57612)): "File > Send (MAPI): no menu item",
    ("only original", "commands", ("UPD", 57612)): "File > Send (MAPI): no menu item",
    # LC's own windows and frame work.
    ("only LC", "C1MainFrame", ("WM_DESTROY",)): "LC tears down its hosts on destroy",
    ("only LC", "C1MainFrame", ("WM_INITMENUPOPUP",)):
        "rebuilds the Creatures menu as it opens; the original's WM_INITMENU handler "
        "only forwards to CFrameWnd",
    ("only original", "C1MainFrame", ("WM_INITMENU",)): "forwards to CFrameWnd::OnInitMenu only",
    ("only LC", "C1MainFrame", ("ON_NOTIFY_EX_RANGE", "TTN_NEEDTEXTA")): "toolbar tooltips (row 67)",
    ("only LC", "C1MainFrame", ("ON_NOTIFY_EX_RANGE", "TTN_NEEDTEXTW")): "toolbar tooltips (row 67)",
    ("only LC", "C1MainFrame", ("WM_SYSCOMMAND",)):
        "View > Keep display awake turns the screen saver down",
    ("only LC", "C1WindowsView", ("WM_DESTROY",)): "LC releases its renderer on destroy",
    ("only LC", "C1WindowsView", ("MSG", "kSdlFrameMessage")): "neorender: SDL frame",
    ("only LC", "C1EyeViewWindow", ("MSG", "kSdlFrameMessage")): "neorender: SDL frame",
    ("only LC", "C1EyeViewWindow", ("WM_DESTROY",)): "LC releases its renderer on destroy",
    ("only LC", "C1EyeViewWindow", ("WM_CLOSE",)): "LC's eye view is its own window",
    # Closing: LC hides the two consoles and re-shows the same window.
    ("only original", "C1CaosConsoleDialog", ("WM_CLOSE",)):
        "the original destroys the console on close; LC hides it and shows it again",
    ("only original", "C1DebugConsoleDialog", ("WM_CLOSE",)):
        "the original destroys the console on close; LC hides it and shows it again",
    ("only LC", "C1DebugConsoleDialog", ("CMD", 1026)): "Close button (the original's 1026 too)",
    ("only original", "C1NativeVolumeDialog", ("WM_CLOSE",)):
        "the original hides the dialog; LC's default close (Cancel) hides it too",
    ("only original", "C1WorldStatisticsFrame", ("WM_CLOSE",)):
        "CFrameWnd's own close destroys the window, as the original's handler does",
    # The event bar: an open question (single click in LC, double click in
    # the original), left as it is until decided.
    ("only original", "C1EventBar", ("WM_LBUTTONDBLCLK",)): "open question: double-click",
    ("only LC", "C1EventBar", ("WM_LBUTTONDOWN",)): "open question: single click",
}

MESSAGES = {
    0x1: "WM_CREATE", 0x2: "WM_DESTROY", 0x5: "WM_SIZE", 0x6: "WM_ACTIVATE", 0x7: "WM_SETFOCUS",
    0x8: "WM_KILLFOCUS", 0xF: "WM_PAINT", 0x10: "WM_CLOSE", 0x14: "WM_ERASEBKGND", 0x19: "WM_CTLCOLOR",
    0x20: "WM_SETCURSOR", 0x24: "WM_GETMINMAXINFO", 0x2B: "WM_DRAWITEM", 0x100: "WM_KEYDOWN",
    0x101: "WM_KEYUP", 0x102: "WM_CHAR", 0x111: "WM_COMMAND", 0x113: "WM_TIMER", 0x114: "WM_HSCROLL",
    0x115: "WM_VSCROLL", 0x116: "WM_INITMENU", 0x117: "WM_INITMENUPOPUP", 0x200: "WM_MOUSEMOVE",
    0x201: "WM_LBUTTONDOWN", 0x202: "WM_LBUTTONUP", 0x203: "WM_LBUTTONDBLCLK",
    0x204: "WM_RBUTTONDOWN", 0x205: "WM_RBUTTONUP", 0x207: "WM_MBUTTONDOWN", 0x208: "WM_MBUTTONUP",
    0x30F: "WM_QUERYNEWPALETTE", 0x311: "WM_PALETTECHANGED",
}
NOTIFY_CODES = {"EN_CHANGE": 0x300, "EN_KILLFOCUS": 0x200, "EN_SETFOCUS": 0x100, "LBN_SELCHANGE": 1,
                "LBN_DBLCLK": 2, "CBN_SELCHANGE": 1}
MFC_IDS = {"ID_APP_ABOUT": 57664, "ID_APP_EXIT": 57665, "ID_HELP_FINDER": 57667, "ID_HELP": 57670,
           "ID_CONTEXT_HELP": 57669, "ID_DEFAULT_HELP": 57671, "ID_FILE_NEW": 57600,
           "ID_FILE_OPEN": 57601, "ID_FILE_SAVE": 57603, "ID_FILE_SAVE_AS": 57604,
           "ID_VIEW_TOOLBAR": 59392, "ID_VIEW_STATUS_BAR": 59393, "IDOK": 1, "IDCANCEL": 2}


def native_maps(path):
    exe = open(path, "rb").read()
    pe = struct.unpack_from("<I", exe, 0x3C)[0]
    count = struct.unpack_from("<H", exe, pe + 6)[0]
    optional = struct.unpack_from("<H", exe, pe + 20)[0]
    base = struct.unpack_from("<I", exe, pe + 24 + 28)[0]
    sections = []
    for i in range(count):
        o = pe + 24 + optional + 40 * i
        vsize, va, rsize, raw = struct.unpack_from("<IIII", exe, o + 8)
        flags = struct.unpack_from("<I", exe, o + 36)[0]
        sections.append((va + base, max(vsize, rsize), raw, rsize, flags))
    code = [(va, size) for va, size, _, _, flags in sections if flags & 0x20000000]

    def in_code(address):
        return any(va <= address < va + size for va, size in code)

    found = {}
    for va, _, raw, rsize, flags in sections:
        if flags & 0x20000000:
            continue
        data = exe[raw:raw + rsize]
        i = 0
        while i + 24 <= len(data):
            j, entries = i, []
            while j + 24 <= len(data):
                entry = struct.unpack_from("<IIIIII", data, j)
                if entry == (0, 0, 0, 0, 0, 0):
                    break
                message, code_, first, last, signature, handler = entry
                if not ((message < 0x10000 or message >= 0xC000) and signature < 120 and in_code(handler)
                        and 0 <= last - first < 0x1000):
                    break
                entries.append(entry)
                j += 24
            if entries and data[j:j + 24] == b"\0" * 24:
                found[va + i] = entries
                i = j + 24
            else:
                i += 4
    return found


def native_entries(entries):
    out = set()
    for message, code, first, last, _, _ in entries:
        ids = range(first, last + 1)
        if message == 0x111:
            for i in ids:
                if code == 0:
                    out.add(("CMD", i))
                elif code == 0xFFFFFFFF:
                    out.add(("UPD", i))
                else:
                    out.add(("NOTIFY", code, i))
        elif message >= 0x400:
            out.add(("MSG", message))
        else:
            out.add((MESSAGES.get(message, hex(message)),))
    return out


def lc_maps(root):
    text = "".join(open(f, encoding="utf-8", errors="replace").read()
                   for f in glob.glob(os.path.join(root, "src/c1/**/*.[ch]pp"), recursive=True))
    constants = dict(MFC_IDS)
    for m in re.finditer(r"\b(k\w+)\s*=\s*(0x[0-9a-fA-F]+|\d+)\b", text):
        constants.setdefault(m.group(1), int(m.group(2), 0))

    def value(x):
        x = x.strip().split("::")[-1]
        try:
            return int(x, 0)
        except ValueError:
            pass
        m = re.match(r"^(\w+)\s*([+-])\s*(\d+)$", x)
        if m and m.group(1) in constants:
            return constants[m.group(1)] + (1 if m.group(2) == "+" else -1) * int(m.group(3))
        return constants.get(x, x)

    maps = {}
    for m in re.finditer(r"BEGIN_MESSAGE_MAP\((\w+),\s*\w+\)(.*?)END_MESSAGE_MAP", text, re.S):
        body = re.sub(r"//[^\n]*", "", m.group(2))
        out = set()
        for e in re.finditer(r"(ON_\w+)\s*\(([^()]*(?:\([^()]*\)[^()]*)*)\)", body):
            macro, args = e.group(1), [a.strip() for a in e.group(2).split(",")]
            if macro.startswith("ON_WM_"):
                out.add(("WM_" + macro[6:],))
            elif macro in ("ON_COMMAND", "ON_BN_CLICKED"):
                out.add(("CMD", value(args[0])))
            elif macro == "ON_UPDATE_COMMAND_UI":
                out.add(("UPD", value(args[0])))
            elif macro in ("ON_COMMAND_RANGE", "ON_UPDATE_COMMAND_UI_RANGE", "ON_CONTROL_RANGE"):
                kind = "UPD" if "UPDATE" in macro else "CMD"
                first, last = (value(args[0]), value(args[1])) if macro != "ON_CONTROL_RANGE" else \
                    (value(args[1]), value(args[2]))
                if isinstance(first, int) and isinstance(last, int):
                    for i in range(first, last + 1):
                        out.add((kind, i))
                else:
                    out.add((kind, f"{first}-{last}"))
            elif macro in ("ON_MESSAGE", "ON_REGISTERED_MESSAGE"):
                out.add(("MSG", value(args[0])))
            elif macro[3:] in NOTIFY_CODES:
                out.add(("NOTIFY", NOTIFY_CODES[macro[3:]], value(args[0])))
            else:
                out.add((macro, args[0]))
        maps[m.group(1)] = out
    return maps


def main():
    exe = sys.argv[1]
    root = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), "..", "..")
    native = native_maps(exe)
    lc = lc_maps(root)
    failures = 0
    if set(native) != set(PAIRS):
        print("the exe's message maps are not the ones this check pairs:",
              sorted(hex(a) for a in set(native) ^ set(PAIRS)))
        return 1

    def report(scope, only_native, only_lc):
        nonlocal failures
        for side, entries in (("only original", only_native), ("only LC", only_lc)):
            for entry in sorted(entries, key=str):
                reason = EXPLAINED.get((side, scope, entry))
                if reason is None:
                    failures += 1
                    print(f"  {scope}: {side}: {entry}  <- not explained")

    pooled_native, pooled_lc = set(), set()
    for address, cls in PAIRS.items():
        n = native_entries(native[address])
        l = lc.get(cls, set())
        if cls in COMMAND_POOL:
            pooled_native |= {e for e in n if e[0] in ("CMD", "UPD")}
            pooled_lc |= {e for e in l if e[0] in ("CMD", "UPD")}
            n = {e for e in n if e[0] not in ("CMD", "UPD")}
            l = {e for e in l if e[0] not in ("CMD", "UPD")}
        report(cls, n - l, l - n)
    # LC's own menu commands (toolbar size, LibreFixes, debug and trace
    # menus) are additions: a command only LC handles is not a lost one.
    report("commands", pooled_native - pooled_lc, set())
    print(f"message maps: {len(PAIRS)} compared, {failures} unexplained difference(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
