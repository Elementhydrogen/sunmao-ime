#!/usr/bin/env python3
"""Multi-theme (Google 4-Color / Midnight Purple / Apple) animated floating UI for 榫卯-Linux."""

import fcntl
import json
import math
import os
import signal
import socket
import sys
import time

from PyQt5.QtCore import QRectF, QSocketNotifier, Qt, QTimer
from PyQt5.QtGui import QColor, QCursor, QFont, QFontMetrics, QLinearGradient, QPainter, QPainterPath, QPen
from PyQt5.QtWidgets import QApplication, QWidget

GOOGLE_COLORS = [
    QColor("#4285F4"),  # Google Blue
    QColor("#EA4335"),  # Google Red
    QColor("#FBBC05"),  # Google Yellow
    QColor("#34A853"),  # Google Green
]

GOOGLE_BADGE_COLORS = [
    QColor("#4285F4"),
    QColor("#EA4335"),
    QColor("#D99B00"),
    QColor("#34A853"),
]

PURPLE_PILL = QColor("#7C3AED")
PURPLE_GLOW = QColor("#A855F7")
APPLE_BLUE = QColor("#007AFF")


def ease_out_back(t: float) -> float:
    c1 = 1.70158
    c3 = c1 + 1.0
    u = t - 1.0
    return 1.0 + c3 * (u * u * u) + c1 * (u * u)


def lerp_color(a: QColor, b: QColor, t: float) -> QColor:
    u = max(0.0, min(1.0, t))
    return QColor(
        int(a.red() + (b.red() - a.red()) * u),
        int(a.green() + (b.green() - a.green()) * u),
        int(a.blue() + (b.blue() - a.blue()) * u),
        int(a.alpha() + (b.alpha() - a.alpha()) * u),
    )


class SunmaoFloatingUI(QWidget):
    def __init__(self, sock_path: str):
        super().__init__()
        self.sock_path = sock_path
        if os.path.exists(sock_path):
            os.unlink(sock_path)

        self.sock = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
        self.sock.bind(sock_path)
        self.sock.setblocking(False)

        self.notifier = QSocketNotifier(self.sock.fileno(), QSocketNotifier.Read, self)
        self.notifier.activated.connect(self._on_socket)

        self.setWindowFlags(
            Qt.FramelessWindowHint
            | Qt.WindowStaysOnTopHint
            | Qt.Tool
            | Qt.WindowDoesNotAcceptFocus
            | Qt.X11BypassWindowManagerHint
        )
        self.setAttribute(Qt.WA_TranslucentBackground, True)
        self.setAttribute(Qt.WA_ShowWithoutActivating, True)

        self.settings_path = os.path.expanduser("~/.config/sunmao-ime/settings.json")
        self.theme = "google"
        self.font_size = 11
        self.opacity = 0.96
        self.anim_enabled = True
        self.anim_dur = 0.22
        self._load_settings()

        self.state = {
            "visible": False,
            "candidates": [],
            "selected": 0,
            "raw": "",
            "toast": "",
            "expanded": False,
            "cols": 5,
            "page": 1,
            "totalPages": 1,
            "totalCands": 0,
        }
        self.cand_rects = []

        self.pill_cur = QRectF()
        self.pill_start = QRectF()
        self.pill_target = QRectF()
        self.pill_color_cur = QColor(GOOGLE_COLORS[0])
        self.pill_color_start = QColor(GOOGLE_COLORS[0])
        self.pill_color_target = QColor(GOOGLE_COLORS[0])
        self.anim_t0 = 0.0
        self.anim_scale = 1.0
        self.anim_active = False

        self.anim_timer = QTimer(self)
        self.anim_timer.setInterval(16)
        self.anim_timer.timeout.connect(self._tick_anim)

        self.toast_timer = QTimer(self)
        self.toast_timer.setSingleShot(True)
        self.toast_timer.timeout.connect(self._hide_toast)

    def _load_settings(self):
        if os.path.exists(self.settings_path):
            try:
                with open(self.settings_path, "r", encoding="utf-8") as f:
                    cfg = json.load(f)
                self.theme = cfg.get("theme", "google")
                self.font_size = max(9, min(18, int(cfg.get("fontSize", 11))))
                self.opacity = max(0.70, min(1.0, float(cfg.get("opacity", 0.96))))
                self.anim_enabled = bool(cfg.get("animEnabled", True))
                self.anim_dur = max(0.08, min(0.45, float(cfg.get("animMs", 220)) / 1000.0))
            except Exception:
                pass
        self.font_raw = QFont("Noto Sans CJK SC", max(9, self.font_size - 1), QFont.Medium)
        self.font_hint = QFont("Noto Sans CJK SC", max(8, self.font_size - 2))
        self.font_cand = QFont("Noto Sans CJK SC", self.font_size)
        self.font_num = QFont("Noto Sans CJK SC", max(8, self.font_size - 2), QFont.Bold)
        self.font_toast = QFont("Noto Sans CJK SC", self.font_size, QFont.DemiBold)

    def _target_pill_color(self, sel: int) -> QColor:
        if self.theme == "midnight-purple":
            return PURPLE_PILL
        if self.theme == "apple":
            return APPLE_BLUE
        return GOOGLE_COLORS[sel % 4]

    def _hide_toast(self):
        if not self.state.get("raw") and self.state.get("toast"):
            self.state["visible"] = False
            self.state["toast"] = ""
            self.hide()

    def _on_socket(self):
        latest = None
        reload_req = False
        while True:
            try:
                data = self.sock.recv(32768)
                if data:
                    try:
                        obj = json.loads(data.decode("utf-8"))
                        if obj.get("reloadSettings"):
                            reload_req = True
                        else:
                            latest = obj
                    except Exception:
                        pass
            except BlockingIOError:
                break
            except Exception:
                break
        if reload_req:
            self._load_settings()
            if self.isVisible():
                self._apply_state(self.state)
        if latest is not None:
            self._apply_state(latest)

    def _apply_state(self, st: dict):
        prev_sel = self.state.get("selected", 0)
        prev_raw = self.state.get("raw", "")
        prev_exp = self.state.get("expanded", False)
        prev_page = self.state.get("page", 1)
        self.state = st

        if not st.get("visible", False):
            self.anim_timer.stop()
            self.anim_active = False
            self.pill_cur = QRectF()
            self.hide()
            return

        toast = st.get("toast", "")
        raw = st.get("raw", "")
        if toast and not raw:
            self.toast_timer.start(900)
        else:
            self.toast_timer.stop()

        w, h = self._layout_geometry()
        self.resize(w, h)
        self._move_to_cursor(st.get("x", 0), st.get("y", 0), st.get("h", 0), w, h)

        sel = st.get("selected", 0)
        exp = st.get("expanded", False)
        page = st.get("page", 1)
        if 0 <= sel < len(self.cand_rects):
            target = self.cand_rects[sel]
            target_col = self._target_pill_color(sel)
            if not self.anim_enabled or self.pill_cur.isNull() or raw != prev_raw or page != prev_page:
                self.pill_cur = QRectF(target)
                self.pill_start = QRectF(target)
                self.pill_target = QRectF(target)
                self.pill_color_cur = QColor(target_col)
                self.pill_color_start = QColor(target_col)
                self.pill_color_target = QColor(target_col)
                self.anim_scale = 1.0
                self.anim_active = False
                self.anim_timer.stop()
            elif sel != prev_sel or exp != prev_exp or target != self.pill_target:
                self.pill_start = QRectF(self.pill_cur)
                self.pill_target = QRectF(target)
                self.pill_color_start = QColor(self.pill_color_cur)
                self.pill_color_target = QColor(target_col)
                self.anim_t0 = time.monotonic()
                self.anim_active = True
                if not self.anim_timer.isActive():
                    self.anim_timer.start()
        else:
            self.pill_cur = QRectF()
            self.anim_active = False
            self.anim_timer.stop()

        if not self.isVisible():
            self.show()
        self.update()

    def _tick_anim(self):
        if not self.anim_active:
            self.anim_timer.stop()
            return
        elapsed = time.monotonic() - self.anim_t0
        t = min(1.0, max(0.0, elapsed / self.anim_dur))
        e = ease_out_back(t)

        x = self.pill_start.x() + (self.pill_target.x() - self.pill_start.x()) * e
        y = self.pill_start.y() + (self.pill_target.y() - self.pill_start.y()) * e
        w = self.pill_start.width() + (self.pill_target.width() - self.pill_start.width()) * e
        h = self.pill_start.height() + (self.pill_target.height() - self.pill_start.height()) * e
        self.pill_cur = QRectF(x, y, w, h)
        self.pill_color_cur = lerp_color(self.pill_color_start, self.pill_color_target, t)

        # Non-linear pop-out then contract curve
        self.anim_scale = 1.0 + 0.16 * math.sin(math.pi * (t ** 0.65)) * math.exp(-2.0 * t)

        if t >= 1.0:
            self.pill_cur = QRectF(self.pill_target)
            self.pill_color_cur = QColor(self.pill_color_target)
            self.anim_scale = 1.0
            self.anim_active = False
            self.anim_timer.stop()
        self.update()

    def _hint_text(self) -> str:
        expanded = self.state.get("expanded", False)
        page = self.state.get("page", 1)
        total_pages = self.state.get("totalPages", 1)
        total_cands = self.state.get("totalCands", 0)
        if expanded:
            return f"↑ 收起  {page}/{total_pages}  (1-5选当前行)"
        if total_cands > len(self.state.get("candidates", [])):
            return f"↓ 展开 ({total_cands})"
        return ""

    def _cand_label_and_text(self, idx: int, c: dict):
        txt = c.get("text", "")
        cmt = c.get("comment", "")
        full = txt if not cmt else f"{txt} · {cmt}"
        expanded = self.state.get("expanded", False)
        if not expanded:
            label = f"{idx + 1}" if idx < 9 else ""
        else:
            cols = max(1, self.state.get("cols", 5))
            sel = self.state.get("selected", 0)
            active_row = sel // cols
            row = idx // cols
            col = idx % cols
            label = f"{col + 1}" if row == active_row else ""
        return label, full

    def _layout_geometry(self):
        shadow = 10
        pad_x = 12
        pad_y = 10
        toast = self.state.get("toast", "")
        raw = self.state.get("raw", "")
        cands = self.state.get("candidates", [])
        expanded = self.state.get("expanded", False)
        cols = max(1, self.state.get("cols", 5))

        self.cand_rects = []
        if toast and not raw:
            fm = QFontMetrics(self.font_toast)
            tw = fm.horizontalAdvance(toast)
            th = fm.height()
            dots_w = 34 if self.theme == "google" else 14
            return int(tw + dots_w + pad_x * 2 + shadow * 2 + 10), int(th + pad_y * 2 + shadow * 2)

        fm_raw = QFontMetrics(self.font_raw)
        fm_hint = QFontMetrics(self.font_hint)
        fm_cand = QFontMetrics(self.font_cand)
        fm_num = QFontMetrics(self.font_num)

        dots_w = 34 if (raw and self.theme == "google") else 0
        raw_txt = raw + ("  · Tab改词" if self.state.get("focusBlock", -1) >= 0 else "")
        hint_txt = self._hint_text()
        top_w = dots_w + (fm_raw.horizontalAdvance(raw_txt) if raw_txt else 0) + (
            (fm_hint.horizontalAdvance(hint_txt) + 22) if hint_txt else 0
        )
        raw_h = fm_raw.height() if (raw_txt or hint_txt) else 0
        cand_y0 = shadow + pad_y + (raw_h + 7 if raw_h > 0 else 0)
        cand_h = max(fm_cand.height(), fm_num.height()) + 10

        if not expanded:
            cur_x = shadow + pad_x
            for idx, c in enumerate(cands):
                label, full = self._cand_label_and_text(idx, c)
                num_w = (fm_num.horizontalAdvance(label) + 5) if label else 0
                item_w = 10 + num_w + fm_cand.horizontalAdvance(full) + 10
                self.cand_rects.append(QRectF(cur_x, cand_y0, item_w, cand_h))
                cur_x += item_w + 4

            content_w = max(top_w + pad_x * 2, (cur_x - 4 - shadow) + pad_x, 150)
            total_w = int(content_w + shadow * 2)
            total_h = int((cand_y0 + cand_h + pad_y + shadow) if cands else (shadow + pad_y * 2 + raw_h + shadow))
            return total_w, total_h

        # Expanded multi-row grid layout (always reserve space for 1-digit badge on any row)
        badge_reserve = fm_num.horizontalAdvance("5") + 5
        col_widths = [68] * cols
        for idx, c in enumerate(cands):
            col = idx % cols
            _, full = self._cand_label_and_text(idx, c)
            item_w = 10 + badge_reserve + fm_cand.horizontalAdvance(full) + 10
            if item_w > col_widths[col]:
                col_widths[col] = item_w

        gap_x = 6
        gap_y = 4
        grid_w = sum(col_widths) + gap_x * (cols - 1)
        content_w = max(top_w + pad_x * 2, grid_w + pad_x * 2, 260)
        extra = (content_w - pad_x * 2) - grid_w
        if extra > 0:
            per = extra / cols
            col_widths = [w + per for w in col_widths]

        col_x = []
        cx = shadow + pad_x
        for cw in col_widths:
            col_x.append(cx)
            cx += cw + gap_x

        rows = (len(cands) + cols - 1) // cols if cands else 0
        for idx in range(len(cands)):
            r = idx // cols
            col = idx % cols
            ry = cand_y0 + r * (cand_h + gap_y)
            self.cand_rects.append(QRectF(col_x[col], ry, col_widths[col], cand_h))

        total_w = int(content_w + shadow * 2)
        total_h = int(cand_y0 + rows * cand_h + max(0, rows - 1) * gap_y + pad_y + shadow)
        return total_w, total_h

    def _move_to_cursor(self, cx: int, cy: int, ch: int, w: int, h: int):
        if cx == 0 and cy == 0:
            pt = QCursor.pos()
            cx, cy, ch = pt.x(), pt.y(), 20
        screen = QApplication.screenAt(QCursor.pos()) or QApplication.primaryScreen()
        geo = screen.availableGeometry()
        px = cx - 8
        py = cy + max(ch, 18) + 4
        if px + w > geo.right():
            px = geo.right() - w
        if px < geo.left():
            px = geo.left()
        if py + h > geo.bottom():
            py = max(geo.top(), cy - h - 4)
        self.move(int(px), int(py))

    def _draw_google_dots(self, p: QPainter, x0: float, cy: float):
        for i, col in enumerate(GOOGLE_COLORS):
            p.setPen(Qt.NoPen)
            p.setBrush(col)
            p.drawEllipse(QRectF(x0 + i * 8.0, cy - 2.6, 5.2, 5.2))

    def paintEvent(self, event):
        p = QPainter(self)
        p.setRenderHint(QPainter.Antialiasing, True)
        p.setRenderHint(QPainter.TextAntialiasing, True)

        shadow = 10
        card = QRectF(shadow, shadow, self.width() - shadow * 2, self.height() - shadow * 2)
        alpha_i = int(255 * self.opacity)
        is_purple = (self.theme == "midnight-purple")
        is_google = (self.theme == "google")

        # Soft drop shadow
        for i in range(5, 0, -1):
            r = card.adjusted(-i * 1.2, -i * 0.6 + 2.0, i * 1.2, i * 1.6 + 2.0)
            path = QPainterPath()
            path.addRoundedRect(r, 14 + i, 14 + i)
            base_a = 18 if is_purple else 10
            p.fillPath(path, QColor(0, 0, 0, int(base_a * (6 - i) / 5)))

        card_path = QPainterPath()
        card_path.addRoundedRect(card, 14, 14)

        if is_purple:
            bg = QLinearGradient(card.topLeft(), card.bottomRight())
            bg.setColorAt(0.0, QColor(18, 12, 34, alpha_i))
            bg.setColorAt(1.0, QColor(30, 17, 56, alpha_i))
            p.fillPath(card_path, bg)

            p.save()
            p.setClipPath(card_path)
            top_bar = QLinearGradient(card.left(), card.top(), card.right(), card.top())
            top_bar.setColorAt(0.0, QColor("#6D28D9"))
            top_bar.setColorAt(0.5, QColor("#C084FC"))
            top_bar.setColorAt(1.0, QColor("#7C3AED"))
            p.fillRect(QRectF(card.left(), card.top(), card.width(), 3.0), top_bar)
            p.restore()

            border = QLinearGradient(card.topLeft(), card.bottomRight())
            border.setColorAt(0.0, QColor(124, 58, 237, 210))
            border.setColorAt(0.5, QColor(192, 132, 252, 210))
            border.setColorAt(1.0, QColor(91, 33, 182, 210))
            p.setPen(QPen(border, 1.4))
            p.setBrush(Qt.NoBrush)
            p.drawPath(card_path)
        elif is_google:
            p.fillPath(card_path, QColor(252, 252, 254, alpha_i))
            p.save()
            p.setClipPath(card_path)
            seg_w = card.width() / 4.0
            for i, col in enumerate(GOOGLE_COLORS):
                p.fillRect(QRectF(card.left() + i * seg_w, card.top(), seg_w + 1.0, 3.5), col)
            p.restore()

            grad = QLinearGradient(card.left(), card.top(), card.right(), card.bottom())
            grad.setColorAt(0.00, QColor(66, 133, 244, 185))
            grad.setColorAt(0.33, QColor(234, 67, 53, 185))
            grad.setColorAt(0.66, QColor(251, 188, 5, 185))
            grad.setColorAt(1.00, QColor(52, 168, 83, 185))
            p.setPen(QPen(grad, 1.4))
            p.setBrush(Qt.NoBrush)
            p.drawPath(card_path)
        else:
            p.fillPath(card_path, QColor(251, 251, 253, alpha_i))
            p.setPen(QPen(QColor(0, 0, 0, 28), 1.0))
            p.setBrush(Qt.NoBrush)
            p.drawPath(card_path)

        toast = self.state.get("toast", "")
        raw = self.state.get("raw", "")
        if toast and not raw:
            fm = QFontMetrics(self.font_toast)
            tw = fm.horizontalAdvance(toast)
            dots_w = 34 if is_google else 0
            start_x = card.center().x() - (dots_w + tw) * 0.5
            if is_google:
                self._draw_google_dots(p, start_x, card.center().y() + 1.0)
            p.setFont(self.font_toast)
            p.setPen(QColor("#F3E8FF") if is_purple else QColor(32, 33, 36))
            p.drawText(QRectF(start_x + dots_w, card.top(), tw + 4, card.height()), Qt.AlignVCenter, toast)
            return

        pad_x = 12
        pad_y = 10
        fm_raw = QFontMetrics(self.font_raw)
        if raw:
            dots_x = shadow + pad_x + 2
            if is_google:
                self._draw_google_dots(p, dots_x, shadow + pad_y + fm_raw.ascent() - fm_raw.height() * 0.32)
            raw_txt = raw + ("  · Tab改词" if self.state.get("focusBlock", -1) >= 0 else "")
            p.setFont(self.font_raw)
            p.setPen(QColor("#D8B4FE") if is_purple else QColor(60, 64, 67))
            p.drawText(int(dots_x + (34 if is_google else 0)), int(shadow + pad_y + fm_raw.ascent()), raw_txt)

        hint_txt = self._hint_text()
        if hint_txt:
            fm_hint = QFontMetrics(self.font_hint)
            hw = fm_hint.horizontalAdvance(hint_txt)
            hx = self.width() - shadow - pad_x - hw
            pill_h = fm_hint.height() + 4
            hint_rect = QRectF(hx - 7, shadow + pad_y - 1, hw + 14, pill_h)
            hint_path = QPainterPath()
            hint_path.addRoundedRect(hint_rect, pill_h * 0.5, pill_h * 0.5)
            if is_purple:
                p.fillPath(hint_path, QColor(168, 85, 247, 45))
                p.setPen(QColor("#E9D5FF"))
            else:
                p.fillPath(hint_path, QColor(66, 133, 244, 22))
                p.setPen(QColor("#1A73E8"))
            p.setFont(self.font_hint)
            p.drawText(int(hx), int(shadow + pad_y + fm_hint.ascent() + 1), hint_txt)

        # Subtle active-row band when expanded so user knows 1-5 targets that row
        expanded = self.state.get("expanded", False)
        cols = max(1, self.state.get("cols", 5))
        sel = self.state.get("selected", 0)
        if expanded and self.cand_rects:
            active_row = sel // cols
            row_start = active_row * cols
            row_end = min(len(self.cand_rects) - 1, row_start + cols - 1)
            if row_start <= row_end:
                r0 = self.cand_rects[row_start]
                r1 = self.cand_rects[row_end]
                row_band = QRectF(
                    card.left() + 6,
                    r0.top() - 2,
                    card.width() - 12,
                    r0.height() + 4,
                )
                band_path = QPainterPath()
                band_path.addRoundedRect(row_band, 9.0, 9.0)
                if is_purple:
                    p.fillPath(band_path, QColor(139, 92, 246, 35))
                else:
                    p.fillPath(band_path, QColor(66, 133, 244, 18))

        # Animated spring highlight pill
        if not self.pill_cur.isNull():
            cx = self.pill_cur.center().x()
            cy = self.pill_cur.center().y()
            sw = self.pill_cur.width() * self.anim_scale
            sh = self.pill_cur.height() * (1.0 + (self.anim_scale - 1.0) * 0.65)
            anim_rect = QRectF(cx - sw * 0.5, cy - sh * 0.5, sw, sh)

            glow_col = QColor(PURPLE_GLOW if is_purple else self.pill_color_cur)
            glow_col.setAlpha(85 if is_purple else 65)
            glow_path = QPainterPath()
            glow_path.addRoundedRect(anim_rect.adjusted(-2.5, -2.5, 2.5, 2.5), 10.0, 10.0)
            p.fillPath(glow_path, glow_col)

            pill_path = QPainterPath()
            pill_path.addRoundedRect(anim_rect, 8.0, 8.0)
            if is_purple:
                pg = QLinearGradient(anim_rect.topLeft(), anim_rect.bottomRight())
                pg.setColorAt(0.0, QColor("#7C3AED"))
                pg.setColorAt(1.0, QColor("#9333EA"))
                p.fillPath(pill_path, pg)
            else:
                p.fillPath(pill_path, self.pill_color_cur)

        # Candidates
        cands = self.state.get("candidates", [])
        fm_cand = QFontMetrics(self.font_cand)
        fm_num = QFontMetrics(self.font_num)
        for idx, rect in enumerate(self.cand_rects):
            if idx >= len(cands):
                break
            label, full = self._cand_label_and_text(idx, cands[idx])
            is_sel = (idx == sel)
            is_yellow_sel = (self.theme == "google") and is_sel and (sel % 4 == 2)

            base_y = rect.center().y() + (fm_cand.ascent() - fm_cand.descent()) * 0.5
            x = rect.x() + 10

            if label:
                p.setFont(self.font_num)
                if is_sel:
                    p.setPen(QColor(32, 33, 36, 220) if is_yellow_sel else QColor(255, 255, 255, 235))
                elif is_purple:
                    p.setPen(QColor("#A78BFA"))
                elif is_google:
                    p.setPen(GOOGLE_BADGE_COLORS[idx % 4])
                else:
                    p.setPen(QColor("#8E8E93"))
                p.drawText(int(x), int(base_y), label)
                x += fm_num.horizontalAdvance(label) + 5

            p.setFont(self.font_cand)
            if is_sel:
                p.setPen(QColor(32, 33, 36) if is_yellow_sel else QColor(255, 255, 255))
            elif is_purple:
                p.setPen(QColor("#F3E8FF"))
            else:
                p.setPen(QColor(32, 33, 36))
            p.drawText(int(x), int(base_y), full)


def main():
    signal.signal(signal.SIGINT, signal.SIG_DFL)
    xdg = os.environ.get("XDG_RUNTIME_DIR") or f"/run/user/{os.getuid()}"
    lock_path = os.path.join(xdg, "sunmao-ui.lock")
    lock_fp = open(lock_path, "w")
    try:
        fcntl.flock(lock_fp.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
    except BlockingIOError:
        sys.exit(0)

    app = QApplication(sys.argv)
    app.setQuitOnLastWindowClosed(False)
    sock_path = os.path.join(xdg, "sunmao-ui.sock")
    w = SunmaoFloatingUI(sock_path)
    sys.exit(app.exec_())


if __name__ == "__main__":
    main()
