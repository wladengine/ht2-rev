"""Configure a staged game and start it with its own working directory."""
import os
import hashlib
import json
import re
import stat
import subprocess
import sys
import tempfile
import tkinter as tk
from pathlib import Path
from tkinter import messagebox, ttk


def check_road_regions(folder, descent=False):
    alternate = folder / ("PNV" if descent else "RNV")
    try:
        manifest = json.loads((alternate / "manifest.json").read_text())
        expected = {name for name, info in manifest.items() if info["growth"]}
        if descent and expected != {"ak.b3d"}:
            raise ValueError("descent scene")
        if not expected or expected != {p.name for p in alternate.glob("*.b3d")}:
            raise ValueError("scene set")
        for name in expected:
            if not re.fullmatch(r"[a-z]{2}\.b3d", name):
                raise ValueError("scene name")
            for directory, key in ((folder/("RNV" if descent else "ENV"), "source"), (alternate, "output")):
                if hashlib.sha256((directory/name).read_bytes()).hexdigest() != manifest[name][key]:
                    raise ValueError(name)
            for suffix in (".res", "1.res", "2.res"):
                if not (alternate/(name[:2]+suffix)).is_file():
                    raise ValueError(name)
    except (OSError, ValueError, KeyError, TypeError, AttributeError) as exc:
        raise OSError(f"Проверьте комплект сетки дорог {alternate.name} или отключите его в разделе «Эксп. сетки».") from exc


OPTIONS = (
    ("Грузовые гонки", "GAME", "GradualFreightRivals", "Постепенный набор соперников",
     "У свежего заказа старт свободнее. У давнего часть соперников может быть впереди. Остальные вступают при погрузке до закрытия заказа."),
    ("Грузовые гонки", "GAME", "FreightRivalDrivetrain", "Заезд по дороге и возможностям машины",
     "Соперник едет к складу. Темп в поворотах зависит от дороги, разгон — от двигателя, передач и массы груза."),
    ("Грузовые гонки", "GAME", "FreightRivalManualGears", "Ручная коробка соперников",
     "При включённом расчёте тяги водитель выбирает соседнюю передачу и выжимает сцепление."),
    ("Мир", "GAME", "RefineAmbientTraffic", "Дальний спаун и правый ряд",
     "Одиночная игра. Создавать машины дальше от игрока и возвращать их в свободный правый ряд."),
    ("Эксп. сетки", "GAME", "RoundPriozerskDescent", "Скруглить спуск Приозёрск–Шахты",
     "Спуск 8 м и поворот на 48 секций, если он есть в комплекте. Требует готовую сетку дорог."),
    ("Эксп. сетки", "GAME", "PreparedRoadRegions", "Готовая сетка дорог и обочин",
     "Эксперимент для одиночной игры. Подробная геометрия и разметка. Перезапустите игру для сравнения."),
    ("Мир", "RENDER", "TriplanarShaftRock", "Трипланарные скалы Шахт",
     "Крутые грани mat_mount3 и mat_mount4. Требуется D2GI с RoadDevice."),
    ("Мир", "RENDER", "TriplanarRock", "Трипланарная текстура скал",
     "Алмазный, ter100. Обе сетки. Требуется D2GI с RoadDevice."),
    ("Эксп. сетки", "GAME", "FixedMineRoute", "Неподвижный рельеф до склада",
     "Алмазный. Только отрисовка. Требует готовой сетки."),
    ("Эксп. сетки", "GAME", "RoundMineRide", "Скругление дюны на 4,8 км",
     "Опыт на пути от шахт к складу. Включите «Скала и берег Алмазного»."),
    ("Эксп. сетки", "GAME", "SharedMineCliff", "Скала и берег Алмазного",
     "Общая сетка у скалы и неподвижный северный берег. Требует готовой сетки."),
    ("Эксп. сетки", "GAME", "PreparedMineTiles", "Готовая сетка Алмазного",
     "Нужны подробная сетка, контакты 3,9 м и защита склонов. Общее сглаживание и складки отключите."),
    ("Эксп. сетки", "GAME", "RoundMineToes", "Защита склонов Алмазного",
     "Эксперимент для одиночной игры. Скругление подножий с порогом 10 см. Требует контактов через 3,9 м."),
    ("Эксп. сетки", "GAME", "SoftenMineFolds", "Сглаживать складки в Алмазном",
     "Обрабатывать только резкие впадины. Заменяет сглаживание всего рельефа."),
    ("Эксп. сетки", "GAME", "RefineMineSurface", "Показывать подробную сетку у грузовика",
     "Эксперимент для Алмазного. Требует включённого контакта с дюнами через 3,9 м."),
    ("Эксп. сетки", "GAME", "FineMineContacts", "Контакт с дюнами через 3,9 м",
     "Использовать каждый отсчёт высоты в физике поверхности Алмазного."),
    ("Эксп. сетки", "GAME", "SmoothMineTerrain", "Сглаженный рельеф Алмазного",
     "Сгладить поверхность под колёсами при загрузке. Снимите галочку для исходной геометрии."),
    ("Изображение", "RENDER", "ExtendedSceneryDistance", "Дальние виды",
     "Удвоить дальнюю плоскость сцены и расширить область расстановки деревьев в Алмазном."),
    ("Изображение", "RENDER", "ExperimentalNightLighting", "Экспериментальный ночной свет",
     "Темнее окружающий свет, уже пучок фар, ярче свет у СТО и заправок."),
    ("Изображение", "RENDER", "AdaptiveTownAmbient", "Светлее в населённых пунктах",
     "При экспериментальном свете ночной фон плавно усиливается до 65 % вблизи города."),
    ("Изображение", "RENDER", "ForceHighestWorldLOD", "Высшая детализация мира",
     "Использовать наиболее подробную доступную модель окружения."),
    ("Изображение", "RENDER", "ForceHighestVehicleLOD", "Высшая детализация машин",
     "Использовать наиболее подробную доступную модель машины."),
    ("Интерфейс", "ENV", "SmoothMap", "Сглаживание мини-карты",
     "Сглаживать дороги на мини-карте."),
    ("Интерфейс", "ENV", "EnhancedFonts", "Доработанные шрифты",
     "Использовать дополнительные шрифты в поддерживаемых панелях."),
)


DISPLAY_MODES = {"windowed": "Оконный", "borderless": "Полноэкранный (без рамки)"}
DISPLAY_SIZES = ((800, 600), (1024, 768), (1600, 1200), (1920, 1080),
                 (1920, 1200), (2560, 1440), (2560, 1600), (3840, 2160))
LEGACY_VIDEO = {600: 290, 768: 306}


class GameConfig:
    """Edit numeric keys without decoding comments or rewriting legacy text."""
    def __init__(self, data):
        self.lines = data.splitlines(keepends=True)
        self.newline = b"\r\n" if b"\r\n" in data else b"\n"

    def locate(self, section, key):
        section = section.encode().lower()
        key = key.encode().lower()
        start = None
        for i, line in enumerate(self.lines):
            header = re.match(rb"^\s*\[([^]]+)\]", line)
            if header:
                if start is not None:
                    return None, i
                if header[1].strip().lower() == section:
                    start = i
            elif start is not None:
                match = re.match(rb"^(\s*([^;#=\s]+)\s*=\s*)([^;\r\n]*?)([ \t]*(?:;[^\r\n]*)?)(\r?\n)?$", line)
                if match and match[2].lower() == key:
                    return (i, match), None
        return None, len(self.lines) if start is not None else None

    def text(self, section, key, default=""):
        item, _ = self.locate(section, key)
        return item[1][3].decode("ascii", "replace").strip() if item else default

    def number(self, section, key, default=0):
        try:
            return int(self.text(section, key))
        except ValueError:
            return default

    def value(self, section, key):
        value = self.number(section, key)
        return value == 1 if section == "ENV" else value != 0

    def change(self, section, key, setting):
        value = (setting if isinstance(setting, str) else str(int(setting))).encode("ascii")
        item, end = self.locate(section, key)
        if item:
            i, m = item
            self.lines[i] = m[1] + value + m[4] + (m[5] or b"")
        else:
            if self.lines and not self.lines[-1].endswith(b"\n") and end in (None, len(self.lines)):
                self.lines[-1] += self.newline
            if end is None:
                self.lines.append(b"[" + section.encode() + b"]" + self.newline)
                end = len(self.lines)
            self.lines.insert(end, key.encode() + b"=" + value + self.newline)


def write_changes(path, changes):
    if not changes:
        return
    original = path.read_bytes()
    cfg = GameConfig(original)
    for section, key, value in changes:
        cfg.change(section, key, value)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        temp = Path(f.name)
    try:
        temp.write_bytes(b"".join(cfg.lines))
        os.chmod(temp, stat.S_IMODE(path.stat().st_mode))
        if path.read_bytes() != original:
            raise OSError("Настройки обновились во время записи. Откройте лаунчер заново.")
        os.replace(temp, path)
    finally:
        temp.unlink(missing_ok=True)


def display_changes(wrapper, game, mode, size):
    if mode not in DISPLAY_MODES or size not in DISPLAY_SIZES:
        raise ValueError("Unsupported display selection")
    width, height = size
    video = LEGACY_VIDEO.get(height, 322)
    native = height if video == 322 and height != 1200 else 0
    output_settings = [("VIDEO", "WindowMode", mode), ("VIDEO", "Width", width), ("VIDEO", "Height", height)]
    game_settings = [("EFFECTS", "video", video), ("ENV", "NativePlayfieldHeight", native)]
    return (
        [(s, k, v) for s, k, v in output_settings if wrapper.text(s, k).lower() != str(v)],
        [(s, k, v) for s, k, v in game_settings if game.number(s, k, 0) != v],
    )


def main(folder):
    root = tk.Tk()
    root.title("Hard Truck 2 · настройки плейтеста")
    root.resizable(True, False)
    ini = folder / "TRUCK.INI"
    wrapper_ini = folder / "d2gi.ini"
    exe = folder / "king.exe"
    try:
        cfg = GameConfig(ini.read_bytes())
        if not exe.is_file():
            raise FileNotFoundError(exe)
    except OSError as exc:
        messagebox.showerror("Каталог игры", str(exc), parent=root)
        root.destroy()
        return
    frame = ttk.Frame(root, padding=16)
    frame.pack(fill="both", expand=True)
    tabs = ttk.Notebook(frame)
    tabs.pack(fill="both", expand=True)
    wrapper = GameConfig(wrapper_ini.read_bytes()) if wrapper_ini.is_file() else None
    initial_display = None
    if wrapper is not None:
        display = ttk.Frame(tabs, padding=(12, 8))
        tabs.add(display, text="Экран")
        mode_keys = {title: key for key, title in DISPLAY_MODES.items()}
        mode = wrapper.text("VIDEO", "WindowMode").lower()
        mode_name = tk.StringVar(value=DISPLAY_MODES["borderless" if mode == "fullscreen" else mode]
                                 if mode in (*DISPLAY_MODES, "fullscreen") else DISPLAY_MODES["windowed"])
        size_labels = {f"{w} × {h}": (w, h) for w, h in DISPLAY_SIZES}
        width = wrapper.number("VIDEO", "Width", 1600)
        height = wrapper.number("VIDEO", "Height", 1200)
        size_name = tk.StringVar(value=f"{width} × {height}" if (width, height) in DISPLAY_SIZES else "1600 × 1200")
        initial_display = mode_name.get(), size_name.get()
        ttk.Label(display, text="Режим экрана").pack(anchor="w")
        ttk.Combobox(display, textvariable=mode_name, values=list(mode_keys), state="readonly",
                     width=30).pack(anchor="w", pady=(2, 9))
        ttk.Label(display, text="Разрешение отрисовки").pack(anchor="w")
        ttk.Combobox(display, textvariable=size_name, values=list(size_labels), state="readonly",
                     width=18).pack(anchor="w", pady=(2, 9))
        ttk.Label(display, wraplength=470, text="В полноэкранном режиме поле 4:3 вписывается в экран. "
                  "Разрешение рабочего стола не переключается.").pack(anchor="w")
    pages, fields = {}, {}
    for group, section, key, title, hint in OPTIONS:
        if group not in pages:
            pages[group] = ttk.Frame(tabs, padding=(12, 8))
            tabs.add(pages[group], text=group)
        v = tk.BooleanVar(value=cfg.value(section, key))
        fields[section, key] = v
        ttk.Checkbutton(pages[group], text=title, variable=v).pack(anchor="w", pady=(8, 1))
        ttk.Label(pages[group], text=hint, wraplength=470).pack(anchor="w", padx=(24, 0), pady=(0, 6))
    def stock_mesh():
        for group, section, key, *_ in OPTIONS:
            if group == "Эксп. сетки":
                fields[section, key].set(False)

    ttk.Button(pages["Эксп. сетки"], text="Вернуть штатную сетку (свет и текстуры сохранятся)",
               command=stock_mesh).pack(anchor="w", pady=4)
    optics_names = ("Галоген", "Ксенон")
    optics = tk.StringVar(value=optics_names[int(cfg.number("RENDER", "HeadlampOptics") == 1)])
    ttk.Label(pages["Изображение"], text="Оптика экспериментального света").pack(anchor="w")
    ttk.Combobox(pages["Изображение"], textvariable=optics, values=optics_names, state="readonly").pack(anchor="w")
    combined = tk.BooleanVar(value=cfg.value("RENDER", "CombinedPlayerMainBeam"))
    ttk.Checkbutton(pages["Изображение"], text="Дальний + полный ближний у игрока", variable=combined).pack(anchor="w")
    gains = ("100 %", "135 %", "165 %")
    gain_id = cfg.number("RENDER", "PlayerDippedHalogenBoost")
    gain = tk.StringVar(value=gains[gain_id if 0 <= gain_id < len(gains) else 0])
    ttk.Label(pages["Изображение"], text="Ближний галоген игрока").pack(anchor="w")
    ttk.Combobox(pages["Изображение"], textvariable=gain, values=gains, state="readonly").pack(anchor="w")
    ambient_id = cfg.number("RENDER", "NightAmbientPercent", 72)
    if not 0 <= ambient_id <= 100:
        ambient_id = 72
    levels = {100: "100 % · оригинал", 72: "72 % · прежний эксперимент", 50: "50 %",
              25: "25 %", 0: "0 · минимальный фон"}
    levels.setdefault(ambient_id, f"{ambient_id} %")
    ambient = tk.StringVar(value=levels[ambient_id])
    ttk.Label(pages["Изображение"], text="Фоновый свет ночью · эксперимент").pack(anchor="w")
    ttk.Combobox(pages["Изображение"], textvariable=ambient, values=list(levels.values()),
                 width=30, state="readonly").pack(anchor="w")
    station_value = cfg.number("RENDER", "StationLightPercent", 65)
    station_value = station_value if 0 <= station_value <= 100 else 65
    station = tk.IntVar(value=station_value)
    ttk.Label(pages["Изображение"], text="Свет под потолком СТО и АЗС · %").pack(anchor="w")
    ttk.Combobox(pages["Изображение"], textvariable=station, state="readonly",
                 values=sorted({0, 25, 50, 65, 80, 100, station_value}), width=8).pack(anchor="w")
    families = ("Ubuntu", "Classic Console Neue — классический", "JetBrains Mono", "Terminus Bold — новый", "Iosevka")
    available = [families[0]]
    for name, subdir in zip(families[1:], ("Classic","JetBrains","Terminus","Iosevka")):
        if all((folder/"lcd"/subdir/p).is_file() for p in ("panel.alpha","matrix.tga","matrix1.tga","matrix2.tga")):
            available.append(name)
    family_id = cfg.number("ENV","PanelTypeface",3)
    current = families[family_id] if 0 <= family_id < len(families) else families[0]
    face = tk.StringVar(value=current if current in available else families[0])
    ttk.Label(pages["Интерфейс"], text="Гарнитура доработанных шрифтов").pack(anchor="w")
    ttk.Combobox(pages["Интерфейс"], textvariable=face, values=available, state="readonly").pack(anchor="w")
    ranking_options = ("150 %", "130 %")
    ranking = tk.StringVar(value=ranking_options[int(cfg.number("ENV", "RankingScalePercent", 150) == 130)])
    ttk.Label(pages["Интерфейс"], text="Масштаб F2 при 1600×1200 с доработанными шрифтами").pack(anchor="w")
    ttk.Combobox(pages["Интерфейс"], textvariable=ranking, values=ranking_options, state="readonly").pack(anchor="w")
    recording = tk.BooleanVar(value=cfg.value("PLAYTEST", "RecordSession"))
    capture = ttk.Frame(tabs, padding=(12, 8))
    tabs.add(capture, text="Запись")
    ttk.Checkbutton(capture, text="Записывать видео и телеметрию", variable=recording).pack(anchor="w")
    ttk.Label(capture, text="Видео окна без звука, телеметрия и ввод водителя (руль, газ, тормоз). Каждый запуск создаёт отдельную папку в sessions.", wraplength=470).pack(anchor="w", pady=8)
    status = tk.StringVar(value=str(folder))
    ttk.Label(frame, textvariable=status, wraplength=510).pack(anchor="w", pady=(12, 6))
    buttons = ttk.Frame(frame)
    buttons.pack(anchor="e")

    def save(launch):
        nonlocal cfg, initial_display
        try:
            changes = [(s, k, v.get()) for (s, k), v in fields.items() if v.get() != cfg.value(s, k)]
            if combined.get() != cfg.value("RENDER", "CombinedPlayerMainBeam"):
                changes.append(("RENDER", "CombinedPlayerMainBeam", int(combined.get())))
            if gains.index(gain.get()) != cfg.number("RENDER", "PlayerDippedHalogenBoost"):
                changes.append(("RENDER", "PlayerDippedHalogenBoost", gains.index(gain.get())))
            if station.get() != cfg.number("RENDER", "StationLightPercent", 65):
                changes.append(("RENDER", "StationLightPercent", station.get()))
            selected_ambient = next(key for key, label in levels.items() if label == ambient.get())
            if selected_ambient != cfg.number("RENDER", "NightAmbientPercent", 72):
                changes.append(("RENDER", "NightAmbientPercent", selected_ambient))
            optics_id = optics_names.index(optics.get())
            if optics_id != cfg.number("RENDER", "HeadlampOptics"):
                changes.append(("RENDER", "HeadlampOptics", optics_id))
            ranking_percent = 130 if ranking.get() == "130 %" else 150
            if ranking_percent != (130 if cfg.number("ENV", "RankingScalePercent", 150) == 130 else 150):
                changes.append(("ENV", "RankingScalePercent", ranking_percent))
            if families.index(face.get()) != cfg.number("ENV","PanelTypeface",3):
                changes.append(("ENV","PanelTypeface",families.index(face.get())))
            if recording.get() != cfg.value("PLAYTEST", "RecordSession"):
                changes.append(("PLAYTEST", "RecordSession", recording.get()))
            if launch and fields["GAME", "PreparedRoadRegions"].get():
                check_road_regions(folder)
            if launch and fields["GAME", "RoundPriozerskDescent"].get():
                if not fields["GAME", "PreparedRoadRegions"].get():
                    raise OSError("Включите готовую сетку дорог или отключите скругление спуска.")
                check_road_regions(folder, descent=True)
            if launch and fields["GAME", "FixedMineRoute"].get() and not fields["GAME", "PreparedMineTiles"].get():
                raise OSError("Включите готовую сетку Алмазного.")
            if launch and fields["GAME", "RoundMineRide"].get() and not fields["GAME", "SharedMineCliff"].get():
                raise OSError("Включите «Скала и берег Алмазного».")
            if launch and fields["GAME", "SharedMineCliff"].get() and not fields["GAME", "PreparedMineTiles"].get():
                raise OSError("Включите готовую сетку Алмазного.")
            if launch and fields["GAME", "PreparedMineTiles"].get():
                required = ("RefineMineSurface", "FineMineContacts", "RoundMineToes")
                disabled = ("SmoothMineTerrain", "SoftenMineFolds")
                if (not all(fields["GAME", key].get() for key in required)
                        or any(fields["GAME", key].get() for key in disabled)):
                    raise OSError("Для готовой сетки включите подробную сетку, контакты 3,9 м и защиту склонов. Отключите общее сглаживание и сглаживание складок.")
                if not (folder / "mine-tiles" / "checks.bin").is_file():
                    raise OSError("Готовая сетка Алмазного отсутствует. Отключите её в разделе «Эксп. сетки».")
            if launch and not (folder / "mess.txt").is_file():
                raise OSError(f"В каталоге игры отсутствует файл текстов меню: {folder / 'mess.txt'}")
            if launch and recording.get():
                from playtest_record import encoder
                encoder(folder)
            if wrapper is not None and (mode_name.get(), size_name.get()) != initial_display:
                current_wrapper = GameConfig(wrapper_ini.read_bytes())
                display_settings, render_settings = display_changes(current_wrapper, cfg,
                    mode_keys[mode_name.get()], size_labels[size_name.get()])
                write_changes(wrapper_ini, display_settings)
                changes.extend(render_settings)
            write_changes(ini, changes)
            cfg = GameConfig(ini.read_bytes())
            if wrapper is not None:
                initial_display = mode_name.get(), size_name.get()
            for (s, k), v in fields.items():
                v.set(cfg.value(s, k))
            if launch:
                if recording.get():
                    recorder = Path(__file__).with_name("playtest_record.py")
                    subprocess.Popen([sys.executable, str(recorder), str(folder)], cwd=folder)
                else:
                    subprocess.Popen([str(exe)], cwd=folder)
                root.destroy()
            else:
                status.set("Настройки сохранены. Изменения действуют при следующем запуске.")
        except OSError as exc:
            messagebox.showerror("Настройки игры", str(exc), parent=root)

    ttk.Button(buttons, text="Сохранить", command=lambda: save(False)).pack(side="left", padx=6)
    ttk.Button(buttons, text="Запустить игру", command=lambda: save(True)).pack(side="left")
    root.mainloop()


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(__file__).resolve().parent)
