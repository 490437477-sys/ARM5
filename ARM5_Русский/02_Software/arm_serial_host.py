# -*- coding: utf-8 -*-
"""
ARM5 — настольная программа управления манипулятором (Python)
========================================================================
Повторяет и дополняет веб-версию arm_serial_host.html:

  1. Тёмный трёхколоночный интерфейс: схема манипулятора | траектория | приводы
  2. Пять сочленений перетаскиваются мышью (S0 / S1 / S2 / S3 / захват),
     углы пересчитываются и сразу отправляются в плату
  3. Строка привода: ползунок + поле числа + сброс ↺ по одному каналу,
     ползунок максимально длинный для точной настройки
  4. Таблица траектории редактируется покадрово (пять полей на кадр),
     ✕ удаление, клик по строке — переход, подсветка при воспроизведении
  5. Скорость 1000~5000 мс/кадр (по умолчанию 2000), Цикл, Захват,
     сохранение и загрузка JSON
  6. Встроенный пример из 12 кадров — загрузка и воспроизведение одним нажатием
  7. Своя команда + Отправить с предпросмотром (тот же протокол, что в прошивке)
  8. Цветной журнал по уровням (info/ok/warn/err/tx/rx), автопрокрутка,
     копирование, очистка

Зависимость: pyserial
Установка: python -m pip install pyserial
Запуск: python arm_serial_host.py
"""

import json
import math
import sys
import threading
import time
import tkinter as tk
from tkinter import filedialog

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    serial = None
    list_ports = None


# ============================== 配色（Catppuccin Mocha） ==============================
BG = '#1e1e2e'
PANEL = '#313244'
INPUT = '#1e1e2e'
TERM = '#11111b'
ACCENT = '#89b4fa'
GREEN = '#a6e3a1'
RED = '#f38ba8'
YELLOW = '#f9e2af'
MAUVE = '#cba6f7'
TEXT = '#cdd6f4'
SUB = '#a6adc8'
ARM_BLUE = '#4d96ff'

FONT = 'Segoe UI'
MONO = 'Consolas'

# ============================== 常量 ==============================
LIMITS = [180, 180, 180, 180, 90]
NAMES = ['S0 база', 'S1 плечо', 'S2 локоть', 'S3 кисть', 'S4 захват']
COLORS = ['#f38ba8', '#fab387', '#f9e2af', '#a6e3a1', '#89b4fa']
BAUD = 9600

CANVAS_W = 430
CANVAS_H = 420

EXAMPLE_FRAMES = [
    [90, 90, 90, 90, 45],
    [35, 115, 70, 75, 70],
    [90, 90, 90, 90, 45],
    [145, 115, 70, 105, 70],
    [90, 90, 90, 90, 45],
    [25, 125, 60, 70, 80],
    [90, 90, 90, 90, 45],
    [155, 125, 60, 110, 80],
    [40, 65, 115, 95, 25],
    [140, 65, 115, 85, 25],
    [90, 105, 70, 90, 60],
    [90, 90, 90, 90, 45],
]


def clamp(i, a):
    return max(0, min(int(a), LIMITS[i]))


class ScrollArea(tk.Frame):
    '''Прокручиваемый контейнер для списка кадров'''

    def __init__(self, parent, height=196):
        super().__init__(parent, bg=INPUT, highlightthickness=1,
                         highlightbackground=PANEL)
        self.canvas = tk.Canvas(self, bg=INPUT, height=height,
                                highlightthickness=0, bd=0)
        self.canvas.pack(side='left', fill='both', expand=True)
        self.vsb = tk.Scrollbar(self, orient='vertical', command=self.canvas.yview,
                                bg=PANEL, troughcolor=INPUT, bd=0,
                                activebackground=SUB, highlightthickness=0)
        self.vsb.pack(side='right', fill='y')
        self.canvas.configure(yscrollcommand=self.vsb.set)

        self.inner = tk.Frame(self.canvas, bg=INPUT)
        self.win = self.canvas.create_window((0, 0), window=self.inner, anchor='nw')
        self.inner.bind('<Configure>', self._on_inner)
        self.canvas.bind('<Configure>', self._on_canvas)

        self.canvas.bind('<Enter>', lambda e: self.canvas.bind_all('<MouseWheel>', self._wheel))
        self.canvas.bind('<Leave>', lambda e: self.canvas.unbind_all('<MouseWheel>'))

    def _on_inner(self, _):
        self.canvas.configure(scrollregion=self.canvas.bbox('all'))

    def _on_canvas(self, e):
        self.canvas.itemconfigure(self.win, width=e.width)

    def _wheel(self, e):
        self.canvas.yview_scroll(int(-1 * (e.delta / 120)), 'units')

    def clear(self):
        for w in self.inner.winfo_children():
            w.destroy()


class Slider(tk.Canvas):
    '''Тёмный ползунок: дорожка + заполнение + круглый бегунок'''

    def __init__(self, parent, lo, hi, value, command=None, height=26, bg=PANEL):
        super().__init__(parent, bg=bg, height=height, highlightthickness=0, bd=0)
        self.lo = lo
        self.hi = hi
        self.value = max(lo, min(hi, int(value)))
        self.command = command
        self.pad = 10
        self.bind('<Configure>', lambda e: self.redraw())
        self.bind('<ButtonPress-1>', self._press)
        self.bind('<B1-Motion>', self._drag)
        self.bind('<ButtonRelease-1>', self._release)

    def set(self, v):
        v = max(self.lo, min(self.hi, int(round(float(v)))))
        if v == self.value:
            self.redraw()
            return
        self.value = v
        self.redraw()

    def get(self):
        return self.value

    def _val_to_x(self):
        w = self.winfo_width()
        if w <= 2 * self.pad:
            return self.pad
        r = (self.value - self.lo) / float(self.hi - self.lo)
        return self.pad + r * (w - 2 * self.pad)

    def _x_to_val(self, x):
        w = self.winfo_width()
        r = (x - self.pad) / float(max(1, w - 2 * self.pad))
        r = max(0.0, min(1.0, r))
        return self.lo + r * (self.hi - self.lo)

    def redraw(self):
        self.delete('all')
        w = self.winfo_width()
        h = self.winfo_height()
        if w < 4 or h < 4:
            return
        cy = h // 2
        x = self._val_to_x()
        self.create_line(self.pad, cy, w - self.pad, cy, fill=INPUT,
                         width=6, capstyle='round')
        self.create_line(self.pad, cy, max(self.pad, x), cy, fill=ACCENT,
                         width=6, capstyle='round')
        self.create_oval(x - 8, cy - 8, x + 8, cy + 8, fill='#f5f5f5',
                         outline=ACCENT, width=2)

    def _press(self, e):
        self._update(e.x)

    def _drag(self, e):
        self._update(e.x)

    def _release(self, _e):
        if self.command:
            self.command(self.value)

    def _update(self, x):
        v = int(round(self._x_to_val(x)))
        if v == self.value:
            return
        self.value = v
        self.redraw()
        if self.command:
            self.command(v)


class ArmHost:
    def __init__(self, root):
        self.root = root
        self.root.title('ARM5 — управление манипулятором')
        self.root.configure(bg=BG)
        sw = self.root.winfo_screenwidth()
        sh = self.root.winfo_screenheight()
        self.root.geometry('{}x{}'.format(min(1880, int(sw * 0.94)),
                                         min(1000, int(sh * 0.88))))
        self.root.minsize(1180, 740)

        # 状态
        self.target = [90] * 5
        self.actual = [90] * 5
        self.auto_send = True
        self.autoscroll = True
        self.updating = False

        self.trajectory = []
        self.playing = False
        self.play_index = 0
        self.play_speed = 2000
        self.traj_loop = False
        self.play_job = None
        self.play_row_frames = []

        self.joints = []
        self.drag = None
        self.last_snap = 0.0

        # 串口
        self.ser = None
        self.alive = False
        self.send_job = None
        self.pending = {}
        self.warned = False

        self._build_ui()
        self.refresh_ports()
        self.refresh_traj_list()
        self.draw_arm()
        self.update_preview()
        self.update_actual_labels()
        self.set_connected(False)
        self.log('Готово. Выберите порт и нажмите «Подключить»', 'info')

        self.root.protocol('WM_DELETE_WINDOW', self.on_close)

    # ============================== 界面搭建 ==============================
    def _build_ui(self):
        root = self.root
        root.columnconfigure(0, weight=1)
        root.rowconfigure(1, weight=1)

        self._build_header()
        self._build_body()
        self._build_footer()

    def _btn(self, parent, text, cmd, bg=PANEL, fg=TEXT, bold=False, padx=12, pady=6):
        b = tk.Button(parent, text=text, command=cmd, bg=bg, fg=fg,
                      activebackground=SUB, activeforeground=BG,
                      relief='flat', bd=0, highlightthickness=0,
                      padx=padx, pady=pady, cursor='hand2',
                      font=(FONT, 9, 'bold' if bold else 'normal'))
        return b

    def _h3(self, parent, text):
        return tk.Label(parent, text=text, bg=PANEL, fg=SUB,
                        font=(FONT, 9, 'bold'), anchor='w')

    def _panel(self, parent):
        return tk.Frame(parent, bg=PANEL, padx=14, pady=12)

    def _build_header(self):
        hdr = tk.Frame(self.root, bg=PANEL, padx=18, pady=11)
        hdr.grid(row=0, column=0, sticky='ew')

        tk.Label(hdr, text='ARM5 — управление манипулятором', bg=PANEL, fg=TEXT,
                 font=(FONT, 12, 'bold')).pack(side='left')

        self.dot = tk.Canvas(hdr, width=14, height=14, bg=PANEL, highlightthickness=0)
        self.dot.pack(side='left', padx=(18, 5))
        self.dot_id = self.dot.create_oval(2, 2, 12, 12, fill=RED, outline='')

        self.lbl_state = tk.Label(hdr, text='Не подключено', bg=PANEL, fg=SUB,
                                  font=(FONT, 9))
        self.lbl_state.pack(side='left')

        # 串口选择
        self.port_var = tk.StringVar()
        self.port_box = tk.OptionMenu(hdr, self.port_var, '')
        self.port_box.configure(bg=INPUT, fg=TEXT, activebackground=PANEL,
                                activeforeground=TEXT, relief='flat', bd=0,
                                highlightthickness=0, width=12, anchor='w',
                                font=(MONO, 9))
        self.port_box['menu'].configure(bg=PANEL, fg=TEXT,
                                        activebackground=ACCENT, activeforeground=BG,
                                        font=(MONO, 9), bd=0)
        self.port_box.pack(side='left', padx=(14, 4))
        self._btn(hdr, 'Обновить', self.refresh_ports, padx=9, pady=5).pack(side='left')

        self.btn_home = self._btn(hdr, 'Центр 90°', self.home_all, bg=GREEN, fg=BG, bold=True)
        self.btn_home.pack(side='right', padx=(8, 0))

        self.btn_conn = self._btn(hdr, 'Подключить', self.toggle_conn, bg=GREEN, fg=BG, bold=True)
        self.btn_conn.pack(side='right')

    def _build_body(self):
        body = tk.Frame(self.root, bg=BG)
        body.grid(row=1, column=0, sticky='nsew', padx=14, pady=(14, 0))
        body.columnconfigure(0, weight=0, minsize=470)
        body.columnconfigure(1, weight=1)
        body.columnconfigure(2, weight=0, minsize=505)
        body.rowconfigure(0, weight=1)

        self._build_arm_panel(body)
        self._build_traj_panel(body)
        self._build_servo_panel(body)

    # ---------------- 左：示意图 ----------------
    def _build_arm_panel(self, parent):
        p = self._panel(parent)
        p.grid(row=0, column=0, sticky='nsew', padx=(0, 14))
        self._h3(p, 'Схема (перетаскивайте звенья / захват)').pack(fill='x', pady=(0, 8))

        self.arm_canvas = tk.Canvas(p, width=CANVAS_W, height=CANVAS_H,
                                    bg=TERM, highlightthickness=0, bd=0)
        self.arm_canvas.pack()
        self.arm_canvas.bind('<ButtonPress-1>', self.on_press)
        self.arm_canvas.bind('<Motion>', self.on_hover)

        tip = tk.Label(p, text='Тяните кружки на звеньях; пластины захвата — раскрытие',
                       bg=PANEL, fg=SUB, font=(FONT, 8), anchor='w')
        tip.pack(fill='x', pady=(8, 0))

    # ---------------- 中：轨迹 ----------------
    def _build_traj_panel(self, parent):
        p = self._panel(parent)
        p.grid(row=0, column=1, sticky='nsew', padx=(0, 14))
        p.columnconfigure(0, weight=1)
        self._h3(p, 'Траектория').grid(row=0, column=0, sticky='ew', pady=(0, 8))

        r1 = tk.Frame(p, bg=PANEL)
        r1.grid(row=1, column=0, sticky='ew')
        self.btn_play = self._btn(r1, '▶ Пуск', self.toggle_play, bg=ACCENT, fg=BG, bold=True)
        self.btn_play.pack(side='left')
        self._btn(r1, '⏹ Стоп', self.stop_play).pack(side='left', padx=8)
        self._btn(r1, 'Очистить', self.clear_traj).pack(side='left')

        r2 = tk.Frame(p, bg=PANEL)
        r2.grid(row=2, column=0, sticky='ew', pady=(8, 0))
        self._btn(r2, '⊚ Захват', lambda: self.snapshot(True), bg=GREEN, fg=BG, bold=True).pack(side='left')
        self._btn(r2, '⇩ Сохранить…', self.save_traj, bg=GREEN, fg=BG).pack(side='left', padx=8)
        self._btn(r2, '⇧ Загрузить…', self.load_traj, bg=GREEN, fg=BG).pack(side='left')
        self._btn(r2, 'Пример', self.load_example, bg=MAUVE, fg=BG, bold=True).pack(side='left', padx=8)

        r3 = tk.Frame(p, bg=PANEL)
        r3.grid(row=3, column=0, sticky='ew', pady=(12, 0))
        tk.Label(r3, text='Скорость', bg=PANEL, fg=SUB, font=(FONT, 9)).pack(side='left')
        self.speed_scale = Slider(r3, 1000, 5000, 2000,
                                  command=self.on_speed, height=26)
        self.speed_scale.pack(side='left', fill='x', expand=True, padx=8)
        self.lbl_speed = tk.Label(r3, text='2000 мс/кадр', bg=PANEL, fg=SUB,
                                  font=(MONO, 9), width=11, anchor='w')
        self.lbl_speed.pack(side='left')

        self.loop_var = tk.BooleanVar(value=False)
        tk.Checkbutton(p, text=' Цикл', variable=self.loop_var, command=self.on_loop,
                       bg=PANEL, fg=TEXT, activebackground=PANEL, activeforeground=TEXT,
                       selectcolor=INPUT, font=(FONT, 9), bd=0,
                       highlightthickness=0, anchor='w').grid(row=4, column=0, sticky='w', pady=(8, 0))

        self.traj_area = ScrollArea(p, height=186)
        self.traj_area.grid(row=5, column=0, sticky='nsew', pady=(8, 0))
        p.rowconfigure(5, weight=1)

        # Своя команда
        tk.Label(p, text='Своя команда', bg=PANEL, fg=SUB, font=(FONT, 9, 'bold'),
                 anchor='w').grid(row=6, column=0, sticky='ew', pady=(14, 6))
        r5 = tk.Frame(p, bg=PANEL)
        r5.grid(row=7, column=0, sticky='ew')
        self.cmd_var = tk.StringVar()
        self.cmd_var.trace_add('write', lambda *a: self.update_preview())
        e = tk.Entry(r5, textvariable=self.cmd_var, bg=INPUT, fg=TEXT,
                     insertbackground=TEXT, relief='flat', bd=6,
                     font=(MONO, 10))
        e.pack(side='left', fill='x', expand=True)
        e.bind('<Return>', lambda ev: self.send_custom())
        self._btn(r5, 'Отправить', self.send_custom, bg=ACCENT, fg=BG, bold=True).pack(side='left', padx=(8, 0))

        self.lbl_preview = tk.Label(p, text='→ 90 90 90 90 90', bg=PANEL, fg=ACCENT,
                                    font=(MONO, 9), anchor='w')
        self.lbl_preview.grid(row=8, column=0, sticky='ew', pady=(6, 0))

        tk.Label(p, text='Пример: 90 | 0 60 | 0 90 90 90 40\n'
                         'Лимиты: S0–S3 0–180°, S4 захват 0–90°; S2 инвертирован\n'
                         'Порт 9600 8N1, команда завершается переводом строки',
                 bg=PANEL, fg=SUB, font=(FONT, 8), justify='left',
                 anchor='w').grid(row=9, column=0, sticky='ew', pady=(6, 0))

    # ---------------- 右：Сервоприводы ----------------
    def _build_servo_panel(self, parent):
        p = self._panel(parent)
        p.grid(row=0, column=2, sticky='nsew')
        p.columnconfigure(1, weight=1)
        self._h3(p, 'Сервоприводы').grid(row=0, column=0, columnspan=6, sticky='ew', pady=(0, 6))

        self.sliders = []
        self.num_vars = []
        self.act_labels = []
        self.name_labels = []
        name_w = max(8, max(len(n) for n in NAMES) + 1)

        for i in range(5):
            name = tk.Label(p, text=NAMES[i],
                            bg=PANEL, fg=COLORS[i], font=(FONT, 9, 'bold'),
                            width=name_w, anchor='w')
            name.grid(row=i + 1, column=0, sticky='w', pady=12)
            self.name_labels.append(name)

            sc = Slider(p, 0, LIMITS[i], 90,
                        command=lambda v, idx=i: self.on_slider(idx, v), height=28)
            sc.grid(row=i + 1, column=1, sticky='ew', padx=8, pady=12)
            sc.bind('<ButtonRelease-1>', lambda e: self.flush_send())
            self.sliders.append(sc)

            self._btn(p, '\u221210', lambda idx=i: self.step_servo(idx, -10),
                      bg='#585b70', fg='#e6e9f5', bold=True, padx=6, pady=4).grid(row=i + 1, column=2, padx=(0, 4))
            self._btn(p, '+10', lambda idx=i: self.step_servo(idx, 10),
                      bg=ACCENT, fg=BG, bold=True, padx=6, pady=4).grid(row=i + 1, column=3, padx=(0, 6))

            var = tk.StringVar(value='90')
            ent = tk.Entry(p, textvariable=var, width=4, justify='center',
                           bg=INPUT, fg=TEXT, insertbackground=TEXT,
                           relief='flat', bd=5, font=(MONO, 10))
            ent.grid(row=i + 1, column=4, padx=(0, 6))
            ent.bind('<Return>', lambda e, idx=i: self.on_entry(idx))
            ent.bind('<FocusOut>', lambda e, idx=i: self.on_entry(idx))
            self.num_vars.append(var)

            self._btn(p, '↺', lambda idx=i: self.reset_servo(idx), padx=7, pady=4).grid(
                row=i + 1, column=5)

        opt = tk.Frame(p, bg=PANEL)
        opt.grid(row=6, column=0, columnspan=6, sticky='w', pady=(14, 0))
        self.auto_var = tk.BooleanVar(value=True)
        tk.Checkbutton(opt, text='Отправка при движении', variable=self.auto_var,
                       command=self.on_auto, bg=PANEL, fg=TEXT,
                       activebackground=PANEL, activeforeground=TEXT,
                       selectcolor=INPUT, font=(FONT, 9), bd=0,
                       highlightthickness=0).pack(side='left')
        self._btn(opt, 'Отправить позу', lambda: self.send_all(self.target)).pack(side='left', padx=10)

    # ---------------- 底部：日志 ----------------
    def _build_footer(self):
        f = tk.Frame(self.root, bg=BG, padx=14, pady=12)
        f.grid(row=2, column=0, sticky='ew')
        f.columnconfigure(0, weight=1)

        bar = tk.Frame(f, bg=BG)
        bar.grid(row=0, column=0, sticky='ew', pady=(0, 6))
        tk.Label(bar, text='Serial Log', bg=BG, fg=SUB,
                 font=(FONT, 9, 'bold')).pack(side='left')

        self._btn(bar, 'Очистить', self.clear_log, padx=9, pady=4).pack(side='right')
        self._btn(bar, 'Копировать', self.copy_log, padx=9, pady=4).pack(side='right', padx=8)
        self.scroll_var = tk.BooleanVar(value=True)
        tk.Checkbutton(bar, text='Автопрокрутка', variable=self.scroll_var,
                       bg=BG, fg=TEXT, activebackground=BG, activeforeground=TEXT,
                       selectcolor=INPUT, font=(FONT, 9), bd=0,
                       highlightthickness=0).pack(side='right', padx=(0, 14))

        wrap = tk.Frame(f, bg=TERM)
        wrap.grid(row=1, column=0, sticky='ew')
        wrap.columnconfigure(0, weight=1)

        self.log_text = tk.Text(wrap, height=9, bg=TERM, fg=TEXT, bd=0,
                                relief='flat', font=(MONO, 9), wrap='word',
                                insertbackground=TERM, padx=10, pady=8)
        self.log_text.grid(row=0, column=0, sticky='ew')
        sb = tk.Scrollbar(wrap, orient='vertical', command=self.log_text.yview,
                          bg=PANEL, troughcolor=TERM, bd=0, highlightthickness=0)
        sb.grid(row=0, column=1, sticky='ns')
        self.log_text.configure(yscrollcommand=sb.set, state='disabled')

        for tag, color in (('info', SUB), ('ok', GREEN), ('warn', YELLOW),
                           ('err', RED), ('tx', ACCENT), ('rx', MAUVE)):
            self.log_text.tag_configure(tag, foreground=color)

    # ============================== 日志 ==============================
    def log(self, msg, level='info'):
        ts = time.strftime('%H:%M:%S')
        self.log_text.configure(state='normal')
        self.log_text.insert('end', '[{}] {}\n'.format(ts, msg), level)
        lines = int(self.log_text.index('end-1c').split('.')[0])
        if lines > 200:
            self.log_text.delete('1.0', '{}'.format(lines - 200) + '.0')
        self.log_text.configure(state='disabled')
        if self.scroll_var.get():
            self.log_text.see('end')

    def clear_log(self):
        self.log_text.configure(state='normal')
        self.log_text.delete('1.0', 'end')
        self.log_text.configure(state='disabled')

    def copy_log(self):
        txt = self.log_text.get('1.0', 'end-1c')
        self.root.clipboard_clear()
        self.root.clipboard_append(txt)
        self.log('Журнал скопирован в буфер обмена', 'info')

    # ============================== 串口 ==============================
    def refresh_ports(self):
        if list_ports is None:
            return
        ports = [p.device for p in list_ports.comports()]
        menu = self.port_box['menu']
        menu.delete(0, 'end')
        for pt in ports:
            menu.add_command(label=pt, command=lambda v=pt: self.port_var.set(v))
        if ports:
            if self.port_var.get() not in ports:
                self.port_var.set(ports[0])
        else:
            self.port_var.set('')
            self.log('Порты не найдены. Проверьте USB-кабель и нажмите «Обновить»', 'warn')

    def set_connected(self, ok):
        self.dot.itemconfigure(self.dot_id, fill=GREEN if ok else RED)
        self.lbl_state.configure(text=('Подключено @{}'.format(BAUD)) if ok else 'Не подключено')
        self.btn_conn.configure(text=('✕ Отключить' if ok else 'Подключить'),
                                bg=(PANEL if ok else GREEN),
                                fg=(TEXT if ok else BG))

    def toggle_conn(self):
        if self.ser is not None:
            self.disconnect()
        else:
            self.connect()

    def connect(self):
        if serial is None:
            self.log('pyserial не установлен. Выполните: python -m pip install pyserial', 'err')
            return
        port = self.port_var.get().strip()
        if not port:
            self.log('Сначала выберите порт', 'warn')
            return
        try:
            self.ser = serial.Serial(port, BAUD, timeout=0.15)
        except Exception as exc:
            self.ser = None
            self.log('Ошибка подключения: {} (порт занят монитором порта)'.format(exc), 'err')
            self.set_connected(False)
            return
        self.alive = True
        self.warned = False
        threading.Thread(target=self._read_loop, daemon=True).start()
        self.set_connected(True)
        self.log('Порт подключён @{} — {}'.format(BAUD, port), 'ok')
        self.root.after(250, lambda: self.send_raw('s', echo=False))

    def disconnect(self):
        self.alive = False
        try:
            if self.ser is not None:
                self.ser.close()
        except Exception:
            pass
        self.ser = None
        self.set_connected(False)
        self.log('Порт отключён', 'info')

    def _read_loop(self):
        buf = ''
        while self.alive and self.ser is not None:
            try:
                chunk = self.ser.read(64)
            except Exception:
                break
            if not chunk:
                continue
            buf += chunk.decode('utf-8', 'replace')
            while '\n' in buf or '\r' in buf:
                idx_n = buf.find('\n')
                idx_r = buf.find('\r')
                if idx_n < 0:
                    idx = idx_r
                elif idx_r < 0:
                    idx = idx_n
                else:
                    idx = min(idx_n, idx_r)
                line = buf[:idx].strip()
                buf = buf[idx + 1:]
                if line:
                    self.root.after(0, self.handle_rx, line)

    def handle_rx(self, line):
        self.log('← ' + line, 'rx')
        import re
        m = re.search(r'(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)\s*,\s*(\d+)', line)
        if m:
            self.actual = [int(m.group(k)) for k in range(1, 6)]
            self.update_actual_labels()

    # ---- Отправить ----
    def write_line(self, text):
        if self.ser is None:
            return False
        try:
            self.ser.write((text + '\n').encode('utf-8'))
            return True
        except Exception as exc:
            self.log('Ошибка записи: {}'.format(exc), 'err')
            return False

    def send_set(self, sid, angle):
        if self.write_line('{} {}'.format(sid, angle)):
            self.log('→ {} {}'.format(sid, angle), 'tx')
        else:
            self.warn_once()

    def send_all(self, arr):
        line = ' '.join(str(int(a)) for a in arr)
        if self.write_line(line):
            self.log('→ ' + line, 'tx')
        else:
            self.warn_once()

    def send_raw(self, cmd, echo=True):
        if self.write_line(cmd):
            if echo:
                self.log('→ ' + cmd, 'tx')
            return True
        self.warn_once()
        return False

    def warn_once(self):
        if not self.warned:
            self.warned = True
            self.log('Порт не подключён, команда не отправлена', 'warn')

    def _schedule_flush(self):
        if self.send_job is not None:
            return
        self.send_job = self.root.after(50, self.flush_send)

    def flush_send(self):
        if self.send_job is not None:
            try:
                self.root.after_cancel(self.send_job)
            except Exception:
                pass
            self.send_job = None
        if not self.pending:
            return
        for sid in sorted(self.pending):
            if self.write_line('{} {}'.format(sid, self.pending[sid])):
                self.log('→ {} {}'.format(sid, self.pending[sid]), 'tx')
        self.pending.clear()

    # ============================== Сервоприводы ==============================
    def on_slider(self, idx, value):
        if self.updating:
            return
        a = clamp(idx, round(float(value)))
        if a == self.target[idx]:
            return
        self.target[idx] = a
        self.num_vars[idx].set(str(a))
        self.after_target_change()
        if self.auto_var.get():
            self.pending[idx] = a
            self._schedule_flush()

    def on_entry(self, idx):
        try:
            v = int(float(self.num_vars[idx].get()))
        except ValueError:
            self.num_vars[idx].set(str(self.target[idx]))
            return
        v = clamp(idx, v)
        self.target[idx] = v
        self.num_vars[idx].set(str(v))
        self.updating = True
        self.sliders[idx].set(v)
        self.updating = False
        self.after_target_change()
        self.send_set(idx, v)

    def reset_servo(self, idx):
        self.target[idx] = 90
        self.num_vars[idx].set('90')
        self.updating = True
        self.sliders[idx].set(90)
        self.updating = False
        self.after_target_change()
        self.send_set(idx, 90)

    def step_servo(self, idx, delta):
        v = clamp(idx, self.target[idx] + delta)
        if v == self.target[idx]:
            return
        self.target[idx] = v
        self.num_vars[idx].set(str(v))
        self.updating = True
        self.sliders[idx].set(v)
        self.updating = False
        self.after_target_change()
        self.send_set(idx, v)

    def home_all(self):
        for i in range(5):
            self.target[i] = 90
            self.num_vars[i].set('90')
            self.updating = True
            self.sliders[i].set(90)
            self.updating = False
        self.after_target_change()
        self.send_all(self.target)

    def on_auto(self):
        self.auto_send = self.auto_var.get()

    def after_target_change(self):
        if self.ser is None:
            # Не подключено时没有真实回读，实际值跟随目标，避免全屏黄色“正在移动”
            self.actual = list(self.target)
        self.update_actual_labels()
        self.draw_arm()
        self.update_preview()

    def update_actual_labels(self):
        if not self.act_labels:
            return
        for i in range(5):
            same = self.actual[i] == self.target[i]
            self.act_labels[i].configure(
                text='{} {}°'.format('✓' if same else '→', self.actual[i]),
                fg=GREEN if same else YELLOW)

    def sync_inputs_from_target(self):
        self.updating = True
        for i in range(5):
            self.sliders[i].set(self.target[i])
            self.num_vars[i].set(str(self.target[i]))
        self.updating = False

    # ============================== Своя команда ==============================
    def update_preview(self):
        custom = self.cmd_var.get().strip()
        text = custom if custom else ' '.join(str(a) for a in self.target)
        self.lbl_preview.configure(text='→ ' + text)

    def send_custom(self):
        cmd = self.cmd_var.get().strip()
        if not cmd:
            return
        self.sync_from_command(cmd)
        self.send_raw(cmd)
        self.cmd_var.set('')
        self.update_preview()

    def sync_from_command(self, cmd):
        parts = cmd.split()
        if not parts:
            return
        if parts[0].lower() in ('h', 'help', 's', 'status'):
            return
        nums = []
        for p in parts:
            try:
                nums.append(int(p))
            except ValueError:
                return
        if len(nums) == 5:
            for i in range(5):
                self.target[i] = clamp(i, nums[i])
        elif len(nums) == 1:
            for j in range(5):
                self.target[j] = clamp(j, nums[0])
        elif len(nums) == 2:
            sid = nums[0]
            if 0 <= sid < 5:
                self.target[sid] = clamp(sid, nums[1])
        self.sync_inputs_from_target()
        self.after_target_change()

    # ============================== 示意图 ==============================
    def draw_arm(self):
        c = self.arm_canvas
        c.delete('all')
        w, h = CANVAS_W, CANVAS_H
        s = min(w / 280.0, h / 420.0)
        cx = w / 2.0
        cy_base = h - 60 * s
        L1 = 137 * (2 / 3) * s
        L2 = 83 * (2 / 3) * s
        L3 = 42 * s
        a = self.target

        # 地面虚线
        c.create_line(0, cy_base + 18 * s, w, cy_base + 18 * s,
                      fill=SUB, dash=(2, 4), width=1)

        # 底座块
        mw, mh_top, mh_bot = 52 * s, 13 * s, 26 * s
        c.create_rectangle(cx - mw, cy_base - mh_top, cx + mw, cy_base + mh_bot,
                           fill=ARM_BLUE, outline='')

        sx, sy = cx, cy_base - mh_top
        s1r = math.radians(a[1])
        ex = sx + L1 * math.cos(s1r)
        ey = sy - L1 * math.sin(s1r)
        fdir = math.radians(a[1] + (a[2] - 90))
        fx = ex + L2 * math.cos(fdir)
        fy = ey - L2 * math.sin(fdir)
        wdir = fdir + math.radians(a[3] - 90)
        wx = fx + L3 * math.cos(wdir)
        wy = fy - L3 * math.sin(wdir)

        # 臂杆
        for x1, y1, x2, y2, lw in ((sx, sy, ex, ey, 20), (ex, ey, fx, fy, 17),
                                   (fx, fy, wx, wy, 12)):
            c.create_line(x1, y1, x2, y2, fill=ARM_BLUE,
                          width=max(2, lw * s), capstyle='round')

        # 关节空心环
        for jx, jy, r in ((sx, sy, max(3, 13 * s)), (ex, ey, max(3, 12 * s)),
                          (fx, fy, max(3, 8 * s)), (wx, wy, max(3, 7 * s))):
            c.create_oval(jx - r, jy - r, jx + r, jy + r,
                          fill=TERM, outline='#ffffff', width=3)

        # 夹爪
        ratio = max(0.0, min(1.0, a[4] / 90.0))
        half = math.radians(45) * ratio
        glen = 31 * s
        for ang in (wdir - half, wdir + half):
            c.create_line(wx, wy, wx + glen * math.cos(ang), wy - glen * math.sin(ang),
                          fill=RED, width=3, capstyle='round')

        # 回放当前帧标记
        if self.playing and 0 <= self.play_index < len(self.trajectory):
            c.create_oval(wx - 6, wy - 6, wx + 6, wy + 6, outline=MAUVE, width=2)

        # S0 指针
        s0r = math.radians(a[0])
        ind = 75 * (2 / 3) * s
        c.create_line(cx, sy, cx + ind * math.cos(s0r), sy - ind * math.sin(s0r),
                      fill='#ffffff', width=max(2, 3 * s), capstyle='round')

        # 顶部角度标签
        lx = 10
        for i in range(5):
            c.create_text(lx, 8, text='S{}'.format(i), fill=COLORS[i], anchor='nw',
                          font=(MONO, 9, 'bold'))
            c.create_text(lx + 22 * s, 8, text='{}°'.format(a[i]), fill=TEXT,
                          anchor='nw', font=(MONO, 9, 'bold'))
            lx += 60 * s

        # 缓存关节命中区
        self.joints = [
            {'jx': cx + ind * math.cos(s0r), 'jy': sy - ind * math.sin(s0r),
             'id': 0, 'kind': 'polar', 'ax': sx, 'ay': sy, 'r': max(22, 28 * s),
             'fx': 0.0, 'fy': 0.0},
            {'jx': ex, 'jy': ey, 'id': 1, 'kind': 'polar', 'ax': sx, 'ay': sy,
             'r': max(18, 22 * s), 'fx': 0.0, 'fy': 0.0},
            {'jx': fx, 'jy': fy, 'id': 2, 'kind': 'polar', 'ax': ex, 'ay': ey,
             'r': max(14, 18 * s), 'fx': 0.0, 'fy': 0.0},
            {'jx': wx, 'jy': wy, 'id': 3, 'kind': 'polar', 'ax': fx, 'ay': fy,
             'r': max(12, 16 * s), 'fx': 0.0, 'fy': 0.0},
            {'jx': wx, 'jy': wy, 'id': 4, 'kind': 'perp', 'ax': wx, 'ay': wy,
             'r': max(34, 46 * s), 'fx': math.cos(wdir), 'fy': -math.sin(wdir)},
        ]

    # ---- 拖拽 ----
    def joint_under(self, x, y):
        for i, j in enumerate(self.joints):
            dx = j['jx'] - x
            dy = j['jy'] - y
            if dx * dx + dy * dy <= j['r'] * j['r']:
                return i
        return -1

    def on_press(self, e):
        idx = self.joint_under(e.x, e.y)
        if idx < 0:
            return
        self.drag = idx
        self.arm_canvas.configure(cursor='fleur')
        self.root.bind('<B1-Motion>', self.on_drag)
        self.root.bind('<ButtonRelease-1>', self.on_release)

    def on_drag(self, e):
        if self.drag is None:
            return
        x = e.x_root - self.arm_canvas.winfo_rootx()
        y = e.y_root - self.arm_canvas.winfo_rooty()
        j = self.joints[self.drag]
        sid = j['id']

        if j['kind'] == 'perp':
            dx = x - j['jx']
            dy = y - j['jy']
            perp = dx * (-j['fy']) + dy * j['fx']
            max_perp = 31 * math.sin(math.radians(45))
            if max_perp < 1:
                max_perp = 1
            new_a = abs(perp) / max_perp * 90
        else:
            new_a = math.degrees(math.atan2(j['ay'] - y, x - j['ax']))
            if sid == 2:
                new_a = 90 + new_a - self.target[1]
            elif sid == 3:
                new_a = 180 + new_a - self.target[1] - self.target[2]

        if j['kind'] != 'perp':
            new_a = ((new_a % 360) + 360) % 360
            if new_a > 180:
                new_a -= 360
        new_a = clamp(sid, round(new_a))
        if self.target[sid] == new_a:
            return

        self.target[sid] = new_a
        self.updating = True
        self.sliders[sid].set(new_a)
        self.updating = False
        self.num_vars[sid].set(str(new_a))
        self.after_target_change()
        if self.auto_var.get():
            self.pending[sid] = new_a
            self._schedule_flush()

    def on_release(self, _e):
        self.drag = None
        self.arm_canvas.configure(cursor='')
        self.root.unbind('<B1-Motion>')
        self.root.unbind('<ButtonRelease-1>')
        self.flush_send()

    def on_hover(self, e):
        if self.drag is not None:
            return
        self.arm_canvas.configure(cursor='fleur' if self.joint_under(e.x, e.y) >= 0 else '')

    # ============================== 轨迹 ==============================
    def refresh_traj_list(self):
        self.traj_area.clear()
        self.play_row_frames = []
        if not self.trajectory:
            tk.Label(self.traj_area.inner,
                     text='Нет кадров — нажмите «Захват» или «Загрузить»',
                     bg=INPUT, fg=SUB, font=(FONT, 9), anchor='w').pack(
                fill='x', padx=8, pady=10)
            return

        for idx, frame in enumerate(self.trajectory):
            row = tk.Frame(self.traj_area.inner, bg=INPUT, padx=4, pady=3)
            row.pack(fill='x', padx=2, pady=1)

            lab = tk.Label(row, text='#{}'.format(idx + 1), bg=INPUT, fg=SUB,
                           font=(MONO, 9), width=4, anchor='w')
            lab.pack(side='left')
            lab.bind('<Button-1>', lambda e, i=idx: self.jump_to_frame(i))

            cells = []
            for s in range(5):
                var = tk.StringVar(value=str(frame[s]))
                ent = tk.Entry(row, textvariable=var, width=4, justify='center',
                               bg=PANEL, fg=TEXT, insertbackground=TEXT,
                               relief='flat', bd=4, font=(MONO, 9))
                ent.pack(side='left', padx=2)
                ent.bind('<Return>', lambda e, i=idx: self.commit_frame(i))
                ent.bind('<FocusOut>', lambda e, i=idx: self.commit_frame(i))
                cells.append((var, ent))

            delb = tk.Button(row, text='✕', command=lambda i=idx: self.delete_frame(i),
                             bg=PANEL, fg=SUB, activebackground=RED, activeforeground=BG,
                             relief='flat', bd=0, highlightthickness=0,
                             font=(FONT, 9), padx=6, pady=1, cursor='hand2')
            delb.pack(side='right')

            self.play_row_frames.append({'row': row, 'cells': cells})
            row.bind('<Button-1>', lambda e, i=idx: self.jump_to_frame(i))

    def commit_frame(self, idx):
        if idx >= len(self.trajectory):
            return
        row = []
        for s in range(5):
            var = self.play_row_frames[idx]['cells'][s][0]
            try:
                v = int(float(var.get()))
            except ValueError:
                v = self.trajectory[idx][s]
            v = clamp(s, v)
            var.set(str(v))
            row.append(v)
        if row == self.trajectory[idx]:
            return
        self.trajectory[idx] = row
        if not self.playing:
            self.target = list(row)
            self.sync_inputs_from_target()
            self.after_target_change()
        self.log('Кадр {} изменён на {}'.format(idx + 1, ' '.join(map(str, row))), 'info')

    def delete_frame(self, idx):
        if self.playing:
            self.log('Нельзя удалять кадры при воспроизведении', 'warn')
            return
        if idx >= len(self.trajectory):
            return
        del self.trajectory[idx]
        self.play_index = 0
        self.refresh_traj_list()
        self.log('Кадр {} удалён'.format(idx + 1), 'info')

    def jump_to_frame(self, idx):
        if self.playing or idx < 0 or idx >= len(self.trajectory):
            return
        frame = list(self.trajectory[idx])
        self.target = frame
        self.sync_inputs_from_target()
        self.after_target_change()
        self.send_all(frame)
        self.log('Переход к кадру {}/{}: {}'.format(idx + 1, len(self.trajectory),
                                            ' '.join(map(str, frame))), 'info')

    def highlight_row(self, idx):
        for k, item in enumerate(self.play_row_frames):
            item['row'].configure(highlightthickness=1 if k == idx else 0,
                                  highlightbackground=ACCENT,
                                  highlightcolor=ACCENT)

    def snapshot(self, force=False):
        now = time.time()
        if not force and now - self.last_snap < 0.06:
            return
        self.last_snap = now
        ang = list(self.target)
        if self.trajectory and self.trajectory[-1] == ang:
            return
        self.trajectory.append(ang)
        self.refresh_traj_list()
        self.log('Захват кадра {}: {}'.format(len(self.trajectory),
                                          ' '.join(map(str, ang))), 'info')

    def toggle_play(self):
        if self.playing:
            self.stop_play()
            return
        if not self.trajectory:
            self.log('Нечего воспроизводить — сначала захват или загрузка', 'warn')
            return
        if self.ser is None:
            self.log('Порт не подключён — только предпросмотр анимации', 'warn')
        self.playing = True
        self.play_index = 0
        self.btn_play.configure(text='⏸ Пауза')
        self.log('Воспроизведение — кадров: {}, {} мс/кадр'.format(len(self.trajectory), self.play_speed), 'ok')
        self.play_tick()

    def play_tick(self):
        if not self.playing:
            return
        if not self.trajectory:
            self.stop_play()
            return
        if self.play_index >= len(self.trajectory):
            if self.traj_loop:
                self.play_index = 0
            else:
                self.stop_play()
                return
        frame = list(self.trajectory[self.play_index])
        self.target = frame
        self.sync_inputs_from_target()
        self.after_target_change()
        self.send_all(frame)
        self.highlight_row(self.play_index)
        self.play_index += 1
        self.play_job = self.root.after(self.play_speed, self.play_tick)

    def stop_play(self):
        if self.play_job is not None:
            try:
                self.root.after_cancel(self.play_job)
            except Exception:
                pass
            self.play_job = None
        if self.playing:
            self.log('Воспроизведение остановлено', 'info')
        self.playing = False
        self.btn_play.configure(text='▶ Пуск')
        self.highlight_row(-1)

    def clear_traj(self):
        if self.playing:
            self.stop_play()
        self.trajectory = []
        self.play_index = 0
        self.refresh_traj_list()
        self.log('Траектория очищена', 'info')

    def on_speed(self, value):
        self.play_speed = int(float(value))
        if getattr(self, 'lbl_speed', None) is not None:
            self.lbl_speed.configure(text='{} мс/кадр'.format(self.play_speed))

    def on_loop(self):
        self.traj_loop = self.loop_var.get()

    def save_traj(self):
        if not self.trajectory:
            self.log('Нечего сохранять — траектория пуста', 'warn')
            return
        path = filedialog.asksaveasfilename(
            title='Сохранить', defaultextension='.json',
            initialfile='arm_trajectory.json',
            filetypes=[('Файл траектории', '*.json'), ('Все файлы', '*.*')])
        if not path:
            return
        payload = {'format': 'servo_control.trajectory.v1',
                   'frame_count': len(self.trajectory),
                   'speed': self.play_speed,
                   'frames': self.trajectory}
        try:
            with open(path, 'w', encoding='utf-8') as fp:
                json.dump(payload, fp, ensure_ascii=False, indent=2)
            self.log('Сохранено кадров: {} → {}'.format(len(self.trajectory), path), 'ok')
        except Exception as exc:
            self.log('Ошибка сохранения: {}'.format(exc), 'err')

    def load_traj(self):
        path = filedialog.askopenfilename(
            title='Загрузить',
            filetypes=[('Файл траектории', '*.json'), ('Все файлы', '*.*')])
        if not path:
            return
        try:
            with open(path, 'r', encoding='utf-8') as fp:
                payload = json.load(fp)
            frames = payload.get('frames') if isinstance(payload, dict) else payload
            if not isinstance(frames, list):
                self.log('Файл не является траекторией (нет массива frames)', 'err')
                return
            clean = []
            for f in frames:
                if not isinstance(f, list) or len(f) != 5:
                    continue
                try:
                    clean.append([clamp(i, int(float(f[i]))) for i in range(5)])
                except (TypeError, ValueError):
                    continue
            if not clean:
                self.log('В файле нет корректных кадров', 'err')
                return
            self.trajectory = clean
            self.play_index = 0
            speed = payload.get('speed', 2000) if isinstance(payload, dict) else 2000
            if isinstance(speed, (int, float)) and 1000 <= speed <= 5000:
                self.speed_scale.set(int(speed))
                self.on_speed(int(speed))
            self.refresh_traj_list()
            self.log('Загружено кадров: {} ← {}'.format(len(clean), path), 'ok')
        except Exception as exc:
            self.log('Ошибка загрузки: {}'.format(exc), 'err')

    def load_example(self):
        if self.playing:
            self.stop_play()
        self.trajectory = [list(f) for f in EXAMPLE_FRAMES]
        self.play_index = 0
        self.refresh_traj_list()
        self.log('Пример загружен — кадров: {}'.format(len(self.trajectory)), 'ok')
        self.toggle_play()

    # ============================== 收尾 ==============================
    def on_close(self):
        self.stop_play()
        self.disconnect()
        self.root.destroy()


def main():
    try:
        import ctypes
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
    except Exception:
        pass

    root = tk.Tk()
    app = ArmHost(root)
    if '--shot' in sys.argv:
        root.attributes('-topmost', True)
        root.lift()
        root.after(9000, root.destroy)
    if '--check' in sys.argv:
        root.update_idletasks()
        root.update()
        print('REQ', root.winfo_reqwidth(), root.winfo_reqheight())
        print('WIN', root.winfo_width(), root.winfo_height())
        root.after(600, root.destroy)
    root.mainloop()


if __name__ == '__main__':
    main()
