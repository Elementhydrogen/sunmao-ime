#!/usr/bin/env python3
"""榫卯输入法 (Sunmao IME) Windows Desktop Host.

Uses Win32 WH_KEYBOARD_LL + SendInput Unicode injection and drives sunmao-engine.dll
together with the animated PyQt5 floating candidate UI and Control Center.
"""

import ctypes
import ctypes.wintypes as wt
import json
import os
import queue
import subprocess
import sys
import threading

from PyQt5.QtCore import QTimer
from PyQt5.QtGui import QIcon
from PyQt5.QtWidgets import QAction, QApplication, QMenu, QSystemTrayIcon

ROOT_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
sys.path.insert(0, os.path.join(ROOT_DIR, "src", "ui"))
from sunmao_ui import SunmaoFloatingUI  # noqa: E402

user32 = ctypes.WinDLL("user32", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

WH_KEYBOARD_LL = 13
WM_KEYDOWN = 0x0100
WM_KEYUP = 0x0101
WM_SYSKEYDOWN = 0x0104
WM_SYSKEYUP = 0x0105
LLKHF_INJECTED = 0x10

VK_BACK = 0x08
VK_TAB = 0x09
VK_RETURN = 0x0D
VK_SHIFT = 0x10
VK_CONTROL = 0x11
VK_MENU = 0x12
VK_CAPITAL = 0x14
VK_ESCAPE = 0x1B
VK_SPACE = 0x20
VK_PRIOR = 0x21
VK_NEXT = 0x22
VK_LEFT = 0x25
VK_UP = 0x26
VK_RIGHT = 0x27
VK_DOWN = 0x28
VK_LSHIFT = 0xA0
VK_RSHIFT = 0xA1
VK_LCONTROL = 0xA2
VK_RCONTROL = 0xA3
VK_LMENU = 0xA4
VK_RMENU = 0xA5
VK_LWIN = 0x5B
VK_RWIN = 0x5C

INPUT_KEYBOARD = 1
KEYEVENTF_UNICODE = 0x0004
KEYEVENTF_KEYUP = 0x0002

ZH_PUNCT = {
    ",": "，",
    ".": "。",
    "?": "？",
    "!": "！",
    ":": "：",
    ";": "；",
    "(": "（",
    ")": "）",
    "<": "《",
    ">": "》",
    "\\": "、",
    "/": "、",
}


class KBDLLHOOKSTRUCT(ctypes.Structure):
    _fields_ = [
        ("vkCode", wt.DWORD),
        ("scanCode", wt.DWORD),
        ("flags", wt.DWORD),
        ("time", wt.DWORD),
        ("dwExtraInfo", ctypes.POINTER(ctypes.c_ulong)),
    ]


class KEYBDINPUT(ctypes.Structure):
    _fields_ = [
        ("wVk", wt.WORD),
        ("wScan", wt.WORD),
        ("dwFlags", wt.DWORD),
        ("time", wt.DWORD),
        ("dwExtraInfo", ctypes.POINTER(ctypes.c_ulong)),
    ]


class _INPUT_UNION(ctypes.Union):
    _fields_ = [("ki", KEYBDINPUT)]


class INPUT(ctypes.Structure):
    _fields_ = [("type", wt.DWORD), ("u", _INPUT_UNION)]


class GUITHREADINFO(ctypes.Structure):
    _fields_ = [
        ("cbSize", wt.DWORD),
        ("flags", wt.DWORD),
        ("hwndActive", wt.HWND),
        ("hwndFocus", wt.HWND),
        ("hwndCapture", wt.HWND),
        ("hwndMenuOwner", wt.HWND),
        ("hwndMoveSize", wt.HWND),
        ("hwndCaret", wt.HWND),
        ("rcCaret", wt.RECT),
    ]


def send_unicode_text(text: str):
    if not text:
        return
    inputs = []
    for ch in text:
        code = ord(ch)
        if code <= 0xFFFF:
            units = [code]
        else:
            code -= 0x10000
            units = [0xD800 + (code >> 10), 0xDC00 + (code & 0x3FF)]
        for u in units:
            inputs.append(INPUT(type=INPUT_KEYBOARD, u=_INPUT_UNION(ki=KEYBDINPUT(0, u, KEYEVENTF_UNICODE, 0, None))))
            inputs.append(
                INPUT(type=INPUT_KEYBOARD, u=_INPUT_UNION(ki=KEYBDINPUT(0, u, KEYEVENTF_UNICODE | KEYEVENTF_KEYUP, 0, None)))
            )
    arr = (INPUT * len(inputs))(*inputs)
    user32.SendInput(len(inputs), arr, ctypes.sizeof(INPUT))


def get_caret_screen_pos():
    fg = user32.GetForegroundWindow()
    if fg:
        tid = user32.GetWindowThreadProcessId(fg, None)
        info = GUITHREADINFO()
        info.cbSize = ctypes.sizeof(GUITHREADINFO)
        if user32.GetGUIThreadInfo(tid, ctypes.byref(info)) and info.hwndCaret:
            pt = wt.POINT(info.rcCaret.left, info.rcCaret.bottom)
            user32.ClientToScreen(info.hwndCaret, ctypes.byref(pt))
            return pt.x, pt.y
    pt = wt.POINT()
    user32.GetCursorPos(ctypes.byref(pt))
    return pt.x, pt.y + 20


def load_engine_dll():
    candidates = [
        os.path.join(os.path.dirname(__file__), "sunmao-engine.dll"),
        os.path.join(ROOT_DIR, "build-win", "Release", "sunmao-engine.dll"),
        os.path.join(ROOT_DIR, "build-win", "sunmao-engine.dll"),
        os.path.join(ROOT_DIR, "build", "Release", "sunmao-engine.dll"),
        os.path.join(ROOT_DIR, "build", "sunmao-engine.dll"),
    ]
    for p in candidates:
        if os.path.exists(p):
            dll = ctypes.CDLL(p)
            break
    else:
        raise FileNotFoundError("Cannot find sunmao-engine.dll. Build Windows target first.")

    dll.sunmao_create.restype = ctypes.c_void_p
    dll.sunmao_destroy.argtypes = [ctypes.c_void_p]
    dll.sunmao_init.argtypes = [
        ctypes.c_void_p,
        ctypes.c_char_p,
        ctypes.c_char_p,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_int,
    ]
    dll.sunmao_init.restype = ctypes.c_int
    dll.sunmao_handle_char.argtypes = [ctypes.c_void_p, ctypes.c_char]
    dll.sunmao_handle_char.restype = ctypes.c_int
    dll.sunmao_handle_backspace.argtypes = [ctypes.c_void_p]
    dll.sunmao_handle_backspace.restype = ctypes.c_int
    dll.sunmao_handle_tab.argtypes = [ctypes.c_void_p, ctypes.c_int]
    dll.sunmao_handle_tab.restype = ctypes.c_int
    dll.sunmao_handle_space.argtypes = [ctypes.c_void_p]
    dll.sunmao_handle_space.restype = ctypes.c_void_p
    dll.sunmao_handle_enter.argtypes = [ctypes.c_void_p]
    dll.sunmao_handle_enter.restype = ctypes.c_void_p
    dll.sunmao_pick_candidate.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
    dll.sunmao_pick_candidate.restype = ctypes.c_void_p
    dll.sunmao_handle_english_punct.argtypes = [ctypes.c_void_p, ctypes.c_char]
    dll.sunmao_handle_english_punct.restype = ctypes.c_void_p
    dll.sunmao_reset.argtypes = [ctypes.c_void_p]
    dll.sunmao_toggle_mode.argtypes = [ctypes.c_void_p]
    dll.sunmao_get_mode.argtypes = [ctypes.c_void_p]
    dll.sunmao_get_mode.restype = ctypes.c_int
    dll.sunmao_set_config.argtypes = [
        ctypes.c_void_p,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_int,
        ctypes.c_int,
    ]
    dll.sunmao_notify_idle_backspace.argtypes = [ctypes.c_void_p]
    dll.sunmao_get_state_json.argtypes = [ctypes.c_void_p]
    dll.sunmao_get_state_json.restype = ctypes.c_void_p
    dll.sunmao_free_string.argtypes = [ctypes.c_void_p]
    return dll


class SunmaoWindowsController:
    def __init__(self, ui: SunmaoFloatingUI):
        self.ui = ui
        self.dll = load_engine_dll()
        self.handle = self.dll.sunmao_create()

        model_dir = os.path.join(ROOT_DIR, "models")
        if not os.path.exists(os.path.join(model_dir, "gpt2.gguf")):
            model_dir = os.path.expanduser("~/.local/share/sunmao-ime")
        user_dict = os.path.expanduser("~/.local/share/sunmao-ime/user_learned.tsv")
        os.makedirs(os.path.dirname(user_dict), exist_ok=True)

        self.settings_path = os.path.expanduser("~/.config/sunmao-ime/settings.json")
        self.cfg = self._read_settings()

        ok = self.dll.sunmao_init(
            self.handle,
            model_dir.encode("utf-8"),
            user_dict.encode("utf-8"),
            self._scheme_id(self.cfg.get("scheme", "FullPinyin")),
            int(self.cfg.get("beamWidth", 16)),
            4,
            1 if self.cfg.get("repick", True) else 0,
            1 if self.cfg.get("deDisambig", True) else 0,
            1 if self.cfg.get("autoLearn", True) else 0,
        )
        if not ok:
            raise RuntimeError(f"Failed to initialize sunmao-engine.dll with models at {model_dir}")

        self.active = True
        self.expanded = False
        self.page = 0
        self.selected = 0
        self.shift_alone = False
        self.ev_queue = queue.Queue()

        self.timer = QTimer()
        self.timer.timeout.connect(self._drain_events)
        self.timer.start(8)

    def _scheme_id(self, name: str) -> int:
        return {"FullPinyin": 0, "Ziranma": 1, "Flypy": 2, "MSPY": 3, "Sogou": 4}.get(name, 0)

    def _read_settings(self) -> dict:
        if os.path.exists(self.settings_path):
            try:
                with open(self.settings_path, "r", encoding="utf-8") as f:
                    return json.load(f)
            except Exception:
                pass
        return {}

    def _take_cstr(self, ptr: int) -> str:
        if not ptr:
            return ""
        val = ctypes.cast(ptr, ctypes.c_char_p).value.decode("utf-8", errors="replace")
        self.dll.sunmao_free_string(ptr)
        return val

    def _get_state(self) -> dict:
        raw = self._take_cstr(self.dll.sunmao_get_state_json(self.handle))
        return json.loads(raw) if raw else {}

    def _sync_ui(self):
        st = self._get_state()
        raw = st.get("raw", "")
        if not raw:
            self.expanded = False
            self.page = 0
            self.selected = 0
            self.ui.apply_payload({"visible": False})
            return

        cands = st.get("candidates", [])
        per_page = 25 if self.expanded else 5
        total_pages = max(1, (len(cands) + per_page - 1) // per_page)
        self.page = max(0, min(self.page, total_pages - 1))
        start = self.page * per_page
        page_cands = cands[start : start + per_page]
        if page_cands:
            self.selected = max(0, min(self.selected, len(page_cands) - 1))
        else:
            self.selected = 0

        cx, cy = get_caret_screen_pos()
        self.ui.apply_payload(
            {
                "visible": True,
                "x": cx,
                "y": cy,
                "mode": st.get("mode", "zh"),
                "preedit": raw,
                "sentence": st.get("sentence", ""),
                "candidates": page_cands,
                "selected": self.selected,
                "expanded": self.expanded,
                "page": self.page + 1,
                "totalPages": total_pages,
            }
        )

    def _vk_to_ascii(self, vk: int, shift: bool, caps: bool):
        if 0x41 <= vk <= 0x5A:
            upper = shift ^ caps
            ch = chr(vk if upper else vk + 32)
            return ch
        if 0x30 <= vk <= 0x39 and not shift:
            return chr(vk)
        if 0x60 <= vk <= 0x69:
            return chr(ord("0") + (vk - 0x60))
        punct_map = {
            0xBC: ("<", ","),
            0xBE: (">", "."),
            0xBF: ("?", "/"),
            0xBA: (":", ";"),
            0xDE: ('"', "'"),
            0xDB: ("{", "["),
            0xDD: ("}", "]"),
            0xDC: ("|", "\\"),
            0xBD: ("_", "-"),
            0xBB: ("+", "="),
        }
        if vk in punct_map:
            return punct_map[vk][0 if shift else 1]
        return None

    def on_hook_key(self, is_down: bool, vk: int) -> bool:
        if not self.active:
            return False

        if vk in (VK_SHIFT, VK_LSHIFT, VK_RSHIFT):
            if is_down:
                self.shift_alone = True
            elif self.shift_alone:
                self.shift_alone = False
                self.ev_queue.put(("toggle_mode", None))
            return False

        if is_down:
            self.shift_alone = False
        else:
            return False

        ctrl = bool(user32.GetAsyncKeyState(VK_CONTROL) & 0x8000)
        alt = bool(user32.GetAsyncKeyState(VK_MENU) & 0x8000)
        win = bool((user32.GetAsyncKeyState(VK_LWIN) | user32.GetAsyncKeyState(VK_RWIN)) & 0x8000)
        if ctrl or alt or win:
            return False

        shift = bool(user32.GetAsyncKeyState(VK_SHIFT) & 0x8000)
        caps = bool(user32.GetKeyState(VK_CAPITAL) & 1)

        st = self._get_state()
        has_preedit = bool(st.get("raw", ""))

        if not has_preedit:
            if vk == VK_BACK:
                self.ev_queue.put(("idle_bs", None))
                return False
            if self.dll.sunmao_get_mode(self.handle) == 0 and not caps:
                if 0x41 <= vk <= 0x5A and not shift:
                    self.ev_queue.put(("char", chr(vk + 32)))
                    return True
                ch = self._vk_to_ascii(vk, shift, caps)
                if ch in ZH_PUNCT:
                    self.ev_queue.put(("commit_raw", ZH_PUNCT[ch]))
                    return True
            else:
                if 0x41 <= vk <= 0x5A and not caps:
                    self.ev_queue.put(("char", chr(vk if shift else vk + 32)))
                    return True
            return False

        # Preedit active
        if vk == VK_ESCAPE:
            self.ev_queue.put(("reset", None))
            return True
        if vk == VK_BACK:
            self.ev_queue.put(("bs", None))
            return True
        if vk == VK_TAB:
            self.ev_queue.put(("tab", shift))
            return True
        if vk == VK_SPACE:
            self.ev_queue.put(("space", None))
            return True
        if vk == VK_RETURN:
            self.ev_queue.put(("enter", None))
            return True
        if vk in (VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_PRIOR, VK_NEXT):
            self.ev_queue.put(("nav", vk))
            return True

        ch = self._vk_to_ascii(vk, shift, caps)
        if ch:
            self.ev_queue.put(("key_char", ch))
            return True
        return False

    def _drain_events(self):
        changed = False
        while not self.ev_queue.empty():
            kind, arg = self.ev_queue.get()
            changed = True
            if kind == "toggle_mode":
                self.dll.sunmao_toggle_mode(self.handle)
            elif kind == "idle_bs":
                self.dll.sunmao_notify_idle_backspace(self.handle)
            elif kind == "commit_raw":
                send_unicode_text(arg)
            elif kind == "char":
                self.dll.sunmao_handle_char(self.handle, arg.encode("ascii"))
                self.page = 0
                self.selected = 0
            elif kind == "reset":
                self.dll.sunmao_reset(self.handle)
            elif kind == "bs":
                self.dll.sunmao_handle_backspace(self.handle)
                self.page = 0
                self.selected = 0
            elif kind == "tab":
                self.dll.sunmao_handle_tab(self.handle, 1 if arg else 0)
            elif kind == "space":
                st = self._get_state()
                per_page = 25 if self.expanded else 5
                global_idx = self.page * per_page + self.selected
                if st.get("candidates") and global_idx < len(st["candidates"]):
                    txt = self._take_cstr(self.dll.sunmao_pick_candidate(self.handle, global_idx))
                else:
                    txt = self._take_cstr(self.dll.sunmao_handle_space(self.handle))
                send_unicode_text(txt)
            elif kind == "enter":
                txt = self._take_cstr(self.dll.sunmao_handle_enter(self.handle))
                send_unicode_text(txt)
            elif kind == "nav":
                per_page = 25 if self.expanded else 5
                if arg == VK_LEFT:
                    self.selected = max(0, self.selected - 1)
                elif arg == VK_RIGHT:
                    self.selected += 1
                elif arg == VK_DOWN:
                    if not self.expanded:
                        self.expanded = True
                        self.page = 0
                        self.selected = min(5, self.selected + 5)
                    else:
                        self.selected += 5
                elif arg == VK_UP:
                    if self.expanded and self.selected < 5:
                        self.expanded = False
                        self.page = 0
                    else:
                        self.selected = max(0, self.selected - 5)
                elif arg == VK_PRIOR:
                    self.page = max(0, self.page - 1)
                    self.selected = 0
                elif arg == VK_NEXT:
                    self.page += 1
                    self.selected = 0
            elif kind == "key_char":
                if arg in "12345":
                    row_base = (self.selected // 5) * 5 if self.expanded else 0
                    per_page = 25 if self.expanded else 5
                    idx = self.page * per_page + row_base + (int(arg) - 1)
                    txt = self._take_cstr(self.dll.sunmao_pick_candidate(self.handle, idx))
                    send_unicode_text(txt)
                elif arg in ("-", "="):
                    if arg == "-":
                        self.page = max(0, self.page - 1)
                    else:
                        self.page += 1
                    self.selected = 0
                elif arg in ZH_PUNCT and self.dll.sunmao_get_mode(self.handle) == 0:
                    txt = self._take_cstr(self.dll.sunmao_handle_space(self.handle))
                    send_unicode_text(txt + ZH_PUNCT[arg])
                elif self.dll.sunmao_get_mode(self.handle) == 1 and arg in ",.?!:;":
                    txt = self._take_cstr(self.dll.sunmao_handle_english_punct(self.handle, arg.encode("ascii")))
                    send_unicode_text(txt)
                else:
                    self.dll.sunmao_handle_char(self.handle, arg.encode("ascii"))
                    self.page = 0
                    self.selected = 0
        if changed:
            self._sync_ui()


def main():
    if os.name != "nt":
        print("sunmao_win_ime.py is intended for Windows 10/11.", file=sys.stderr)
        sys.exit(1)

    app = QApplication(sys.argv)
    ui = SunmaoFloatingUI("")
    ctrl = SunmaoWindowsController(ui)

    icon_path = os.path.join(ROOT_DIR, "assets", "logo.png")
    tray = QSystemTrayIcon(QIcon(icon_path) if os.path.exists(icon_path) else QIcon(), app)
    tray.setToolTip("榫卯输入法 (Sunmao IME)")
    menu = QMenu()
    act_toggle = QAction("切换中/英模式", menu)
    act_toggle.triggered.connect(lambda: ctrl.dll.sunmao_toggle_mode(ctrl.handle))
    act_settings = QAction("打开榫卯总控台", menu)
    act_settings.triggered.connect(
        lambda: subprocess.Popen([sys.executable, os.path.join(ROOT_DIR, "src", "ui", "sunmao_settings.py")])
    )
    act_quit = QAction("退出榫卯输入法", menu)
    act_quit.triggered.connect(app.quit)
    menu.addAction(act_toggle)
    menu.addAction(act_settings)
    menu.addSeparator()
    menu.addAction(act_quit)
    tray.setContextMenu(menu)
    tray.show()

    HOOKPROC = ctypes.WINFUNCTYPE(ctypes.c_ssize_t, ctypes.c_int, wt.WPARAM, wt.LPARAM)

    def hook_cb(nCode, wParam, lParam):
        if nCode >= 0:
            kb = ctypes.cast(lParam, ctypes.POINTER(KBDLLHOOKSTRUCT)).contents
            if not (kb.flags & LLKHF_INJECTED):
                is_down = wParam in (WM_KEYDOWN, WM_SYSKEYDOWN)
                if is_down or wParam in (WM_KEYUP, WM_SYSKEYUP):
                    if ctrl.on_hook_key(is_down, kb.vkCode):
                        return 1
        return user32.CallNextHookEx(None, nCode, wParam, lParam)

    cb = HOOKPROC(hook_cb)
    hook = user32.SetWindowsHookExW(WH_KEYBOARD_LL, cb, kernel32.GetModuleHandleW(None), 0)
    if not hook:
        raise ctypes.WinError(ctypes.get_last_error())

    try:
        sys.exit(app.exec_())
    finally:
        user32.UnhookWindowsHookEx(hook)
        ctrl.dll.sunmao_destroy(ctrl.handle)


if __name__ == "__main__":
    main()
