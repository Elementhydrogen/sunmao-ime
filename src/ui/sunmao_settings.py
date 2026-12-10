#!/usr/bin/env python3
"""榫卯-Linux Control Center (总控调节面板)."""

import json
import os
import socket
import sys

from PyQt5.QtCore import Qt
from PyQt5.QtGui import QFont, QIcon
from PyQt5.QtWidgets import (
    QApplication,
    QCheckBox,
    QComboBox,
    QFormLayout,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QListWidget,
    QMessageBox,
    QPushButton,
    QSlider,
    QSpinBox,
    QVBoxLayout,
    QWidget,
)

SETTINGS_PATH = os.path.expanduser("~/.config/sunmao-ime/settings.json")
LEARNED_PATH = os.path.expanduser("~/.local/share/sunmao-ime/user_learned.tsv")

THEMES = [
    ("google", "谷歌四色 (Google 4-Color)"),
    ("midnight-purple", "极夜紫 (Midnight Purple)"),
    ("apple", "苹果磨砂 (Apple Frosted)"),
]

SCHEMES = [
    ("full", "全拼 (支持 yv/xve 等 v 别名)"),
    ("zrm", "自然码双拼"),
    ("flypy", "小鹤双拼"),
    ("mspy", "微软双拼"),
    ("sogou", "搜狗双拼"),
]

DEFAULTS = {
    "theme": "google",
    "fontSize": 11,
    "opacity": 0.96,
    "animEnabled": True,
    "animMs": 220,
    "scheme": "full",
    "beamWidth": 16,
    "repick": True,
    "deDisambig": True,
    "autoLearn": True,
}


class SunmaoControlCenter(QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("榫卯输入法 · 总控调节")
        for icon_path in (
            os.path.expanduser("~/.local/share/icons/hicolor/512x512/apps/sunmao.png"),
            os.path.join(os.path.dirname(__file__), "..", "..", "assets", "logo.png"),
        ):
            if os.path.exists(icon_path):
                self.setWindowIcon(QIcon(icon_path))
                break
        self.setMinimumWidth(480)
        self.cfg = dict(DEFAULTS)
        self._load_cfg()
        self._init_ui()
        self._refresh_learned()

    def _load_cfg(self):
        if os.path.exists(SETTINGS_PATH):
            try:
                with open(SETTINGS_PATH, "r", encoding="utf-8") as f:
                    self.cfg.update(json.load(f))
            except Exception:
                pass

    def _init_ui(self):
        self.setStyleSheet(
            """
            QWidget { background-color: #13111C; color: #F3E8FF; font-family: "Noto Sans CJK SC"; font-size: 13px; }
            QGroupBox { border: 1px solid #4C1D95; border-radius: 10px; margin-top: 12px; padding: 12px; font-weight: bold; color: #C084FC; }
            QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 6px; }
            QComboBox, QSpinBox, QListWidget { background-color: #1E1B2E; border: 1px solid #5B21B6; border-radius: 6px; padding: 4px 8px; color: #F3E8FF; }
            QPushButton { background-color: #7C3AED; border: none; border-radius: 7px; padding: 7px 14px; color: white; font-weight: bold; }
            QPushButton:hover { background-color: #8B5CF6; }
            QPushButton#danger { background-color: #991B1B; }
            QPushButton#danger:hover { background-color: #DC2626; }
            QSlider::groove:horizontal { height: 6px; background: #2E1065; border-radius: 3px; }
            QSlider::handle:horizontal { background: #A855F7; width: 16px; margin: -5px 0; border-radius: 8px; }
            """
        )

        root = QVBoxLayout(self)

        title = QLabel("榫卯输入法 · 总控中心")
        title.setFont(QFont("Noto Sans CJK SC", 15, QFont.Bold))
        root.addWidget(title)

        # 1. Appearance & Animation
        g_ui = QGroupBox("外观与动画")
        f_ui = QFormLayout(g_ui)

        self.theme_cb = QComboBox()
        for k, label in THEMES:
            self.theme_cb.addItem(label, k)
        idx = max(0, self.theme_cb.findData(self.cfg.get("theme", "google")))
        self.theme_cb.setCurrentIndex(idx)
        f_ui.addRow("界面主题：", self.theme_cb)

        self.font_spin = QSpinBox()
        self.font_spin.setRange(9, 18)
        self.font_spin.setValue(int(self.cfg.get("fontSize", 11)))
        f_ui.addRow("字体大小：", self.font_spin)

        op_row = QHBoxLayout()
        self.op_slider = QSlider(Qt.Horizontal)
        self.op_slider.setRange(70, 100)
        self.op_slider.setValue(int(round(float(self.cfg.get("opacity", 0.96)) * 100)))
        self.op_lbl = QLabel(f"{self.op_slider.value()}%")
        self.op_slider.valueChanged.connect(lambda v: self.op_lbl.setText(f"{v}%"))
        op_row.addWidget(self.op_slider)
        op_row.addWidget(self.op_lbl)
        f_ui.addRow("面板透明度：", op_row)

        self.anim_chk = QCheckBox("开启非线性弹性选词动画")
        self.anim_chk.setChecked(bool(self.cfg.get("animEnabled", True)))
        f_ui.addRow(self.anim_chk)

        anim_row = QHBoxLayout()
        self.anim_slider = QSlider(Qt.Horizontal)
        self.anim_slider.setRange(80, 400)
        self.anim_slider.setValue(int(self.cfg.get("animMs", 220)))
        self.anim_lbl = QLabel(f"{self.anim_slider.value()} ms")
        self.anim_slider.valueChanged.connect(lambda v: self.anim_lbl.setText(f"{v} ms"))
        anim_row.addWidget(self.anim_slider)
        anim_row.addWidget(self.anim_lbl)
        f_ui.addRow("动画时长：", anim_row)
        root.addWidget(g_ui)

        # 2. Input & AI Engine
        g_ai = QGroupBox("输入方案与 AI 引擎")
        f_ai = QFormLayout(g_ai)

        self.scheme_cb = QComboBox()
        for k, label in SCHEMES:
            self.scheme_cb.addItem(label, k)
        sidx = max(0, self.scheme_cb.findData(self.cfg.get("scheme", "full")))
        self.scheme_cb.setCurrentIndex(sidx)
        f_ai.addRow("拼音方案：", self.scheme_cb)

        self.beam_spin = QSpinBox()
        self.beam_spin.setRange(4, 32)
        self.beam_spin.setValue(int(self.cfg.get("beamWidth", 16)))
        f_ai.addRow("GPT-2 Beam 宽度：", self.beam_spin)

        self.repick_chk = QCheckBox("允许 GPT-2 自动改写低置信度首选 (repick)")
        self.repick_chk.setChecked(bool(self.cfg.get("repick", True)))
        f_ai.addRow(self.repick_chk)

        self.de_chk = QCheckBox("自动分辨「的 / 地 / 得」")
        self.de_chk.setChecked(bool(self.cfg.get("deDisambig", True)))
        f_ai.addRow(self.de_chk)
        root.addWidget(g_ai)

        # 3. Auto-Learning Dictionary
        g_learn = QGroupBox("自动学习高频词 / 短语 / 句子")
        v_learn = QVBoxLayout(g_learn)

        self.learn_chk = QCheckBox("开启模型自动学习（2秒内删除不学，学习上下文搭配与高频拼写）")
        self.learn_chk.setChecked(bool(self.cfg.get("autoLearn", True)))
        v_learn.addWidget(self.learn_chk)

        self.learn_stat = QLabel("已学习词条：0")
        v_learn.addWidget(self.learn_stat)

        self.learn_list = QListWidget()
        self.learn_list.setMaximumHeight(110)
        v_learn.addWidget(self.learn_list)

        l_btns = QHBoxLayout()
        ref_btn = QPushButton("刷新词库")
        ref_btn.clicked.connect(self._refresh_learned)
        clr_btn = QPushButton("清空学习记录")
        clr_btn.setObjectName("danger")
        clr_btn.clicked.connect(self._clear_learned)
        l_btns.addWidget(ref_btn)
        l_btns.addWidget(clr_btn)
        v_learn.addLayout(l_btns)
        root.addWidget(g_learn)

        # Bottom Save / Apply
        bot = QHBoxLayout()
        apply_btn = QPushButton("保存并立即生效")
        apply_btn.clicked.connect(self._save_and_apply)
        close_btn = QPushButton("关闭")
        close_btn.clicked.connect(self.close)
        bot.addStretch()
        bot.addWidget(apply_btn)
        bot.addWidget(close_btn)
        root.addLayout(bot)

    def _refresh_learned(self):
        self.learn_list.clear()
        items = []
        if os.path.exists(LEARNED_PATH):
            try:
                with open(LEARNED_PATH, "r", encoding="utf-8") as f:
                    for line in f:
                        parts = line.rstrip("\n").split("\t")
                        if len(parts) >= 5 and parts[0] == "S":
                            items.append((int(parts[3]), f"[拼写] {parts[1]} → {parts[2]}"))
                        elif len(parts) >= 6 and parts[0] == "C":
                            items.append((int(parts[4]), f"[搭配] {parts[1]} + {parts[2]} → {parts[3]}"))
                        elif len(parts) >= 3 and parts[0] not in ("S", "C"):
                            items.append((int(parts[2]), f"[拼写] {parts[0]} → {parts[1]}"))
            except Exception:
                pass
        items.sort(reverse=True)
        self.learn_stat.setText(f"已学习词条：{len(items)} 条（已接入 GPT-2 联合打分）")
        for cnt, desc in items[:30]:
            self.learn_list.addItem(f"[{cnt}次]  {desc}")

    def _clear_learned(self):
        if os.path.exists(LEARNED_PATH):
            with open(LEARNED_PATH, "w", encoding="utf-8") as f:
                f.write("")
        self._refresh_learned()
        QMessageBox.information(self, "已清空", "自动学习词库已清空（下次重启输入法后内存同步清零）。")

    def _save_and_apply(self):
        cfg = {
            "theme": self.theme_cb.currentData(),
            "fontSize": self.font_spin.value(),
            "opacity": round(self.op_slider.value() / 100.0, 2),
            "animEnabled": self.anim_chk.isChecked(),
            "animMs": self.anim_slider.value(),
            "scheme": self.scheme_cb.currentData(),
            "beamWidth": self.beam_spin.value(),
            "repick": self.repick_chk.isChecked(),
            "deDisambig": self.de_chk.isChecked(),
            "autoLearn": self.learn_chk.isChecked(),
        }
        os.makedirs(os.path.dirname(SETTINGS_PATH), exist_ok=True)
        with open(SETTINGS_PATH, "w", encoding="utf-8") as f:
            json.dump(cfg, f, ensure_ascii=False, indent=2)

        # Notify sunmao-ui immediately
        xdg = os.environ.get("XDG_RUNTIME_DIR") or f"/run/user/{os.getuid()}"
        sock_path = os.path.join(xdg, "sunmao-ui.sock")
        if hasattr(socket, "AF_UNIX") and os.path.exists(sock_path):
            try:
                s = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
                s.sendto(json.dumps({"reloadSettings": True}).encode("utf-8"), sock_path)
                s.close()
            except Exception:
                pass

        QMessageBox.information(self, "已生效", "设置已保存并实时应用到输入法与浮窗！")


def main():
    app = QApplication(sys.argv)
    w = SunmaoControlCenter()
    w.show()
    sys.exit(app.exec_())


if __name__ == "__main__":
    main()
