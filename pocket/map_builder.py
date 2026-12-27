"""Choose and build a Navit Pocket map from a desktop window."""

import argparse
from datetime import date, datetime
import json
import os
import re
from pathlib import Path
from queue import Empty, Queue
from tempfile import NamedTemporaryFile
from threading import Thread
import tkinter as tk
from tkinter import filedialog, font, messagebox, ttk

from build_map import build_map
from install_export import FORMATS, MODES, check_options, estimates, export_install
from map_profiles import (CAR_DETAILS, DETAILS, DISPLAY_DETAILS, PROFILES, ROUTING_SEARCH_DETAILS,
                          profile_details)
from map_sources import SourceInfo, fetch_source, inspect_source, load_catalogue
from map_update import export_update, refresh_map, update_sd


ROOT = Path(__file__).resolve().parents[1]
CACHE_HOME = (Path(os.environ.get("LOCALAPPDATA") or Path.home() / "AppData" / "Local")
              if os.name == "nt" else
              Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache"))
DEFAULT_CACHE = CACHE_HOME / "navit-pocket"
MAPTOOL_NAME = "maptool.exe" if os.name == "nt" else "maptool"
BUNDLED_MAPTOOL = ROOT / "tools" / MAPTOOL_NAME
DEFAULT_MAPTOOL = (BUNDLED_MAPTOOL if BUNDLED_MAPTOOL.is_file() else
                   ROOT / "build" / "host" / "navit" / "maptool" / MAPTOOL_NAME)
BUNDLED_RUNTIME = ROOT / "runtime"
BUNDLED_UPDATER = ROOT / "navit-update.exe"
DEFAULT_UPDATER = BUNDLED_UPDATER if BUNDLED_UPDATER.is_file() else ROOT / "build" / "ce" / "navit-update.exe"


def display_size(size):
    if size is None:
        return "Unknown"
    for unit in ("B", "KiB", "MiB", "GiB"):
        if size < 1024 or unit == "GiB":
            return f"{size:,.0f} B" if unit == "B" else f"{size:,.1f} {unit}"
        size /= 1024


class MapBuilder:
    def __init__(self, window, cache, scratch, maptool):
        self.window = window
        self.cache = cache
        self.scratch = scratch
        self.settings_file = cache / "picker.json"
        settings = self.read_settings()
        self.mode = tk.StringVar(value=settings.get("mode", "remote"))
        self.region_id = settings.get("region", "")
        self.local = tk.StringVar(value=settings.get("local", ""))
        self.source_date = tk.StringVar(value=settings.get("date", ""))
        self.country = tk.StringVar(value=settings.get("country", ""))
        self.output = tk.StringVar(value=settings.get("output", ""))
        saved_tool = Path(settings.get("maptool", "")).expanduser()
        preferred_tool = saved_tool if saved_tool.is_file() else DEFAULT_MAPTOOL
        self.maptool = tk.StringVar(value=str(maptool or preferred_tool))
        profile = settings.get("profile", "car")
        self.profile = tk.StringVar(value=PROFILES.get(profile, PROFILES["car"]))
        choices = settings.get("custom_details")
        self.custom_details = CAR_DETAILS if choices is None else frozenset(choices.split(",")) & DETAILS.keys()
        self.detail_settings = {option: tk.BooleanVar() for option in DETAILS}
        self.query = tk.StringVar()
        self.region_label = tk.StringVar()
        self.download_info = tk.StringVar()
        self.status = tk.StringVar()
        self.estimate_info = tk.StringVar()
        self.install_settings = {key: settings.get(key, default) for key, default in (
            ("runtime", ""), ("install_mode", "sd"), ("install_format", "folder"),
            ("card_mib", "192"), ("internal_mib", ""), ("install_output", ""),
        )}
        saved_runtime = Path(self.install_settings["runtime"]).expanduser()
        if not (saved_runtime / "navit.xml").is_file() and (BUNDLED_RUNTIME / "navit.xml").is_file():
            self.install_settings["runtime"] = str(BUNDLED_RUNTIME)
        self.regions = {}
        self.checked_url = settings.get("checked_url", "")
        self.source_info = self.read_source_info(settings)
        self.busy = False
        self.busy_progress = False
        self.controls = []
        self.messages = Queue()

        window.title("Navit Pocket Map Builder")
        window.protocol("WM_DELETE_WINDOW", self.close)
        self.make_window()
        self.sync_controls()
        window.update_idletasks()
        min_width = max(760, window.winfo_reqwidth())
        min_height = max(580, window.winfo_reqheight())
        window.minsize(min_width, min_height)
        window.geometry(f"{max(900, min_width)}x{max(620, min_height)}")
        self.local.trace_add("write", lambda *_: self.update_estimates())
        self.query.trace_add("write", lambda *_: self.filter_regions())
        self.poll_id = window.after(80, self.poll)
        if self.mode.get() == "remote":
            self.load_regions()

    def read_settings(self):
        try:
            values = json.loads(self.settings_file.read_text(encoding="utf-8"))
            return {k: v for k, v in values.items() if isinstance(v, str)}
        except (OSError, ValueError, AttributeError):
            return {}

    def read_source_info(self, settings):
        checksum = settings.get("checksum", "")
        if not self.region_id or not self.checked_url or not re.fullmatch(r"[0-9a-f]{32}", checksum):
            return None
        try:
            size = int(settings["download_size"]) if settings.get("download_size") else None
            if size is not None and size <= 0:
                return None
            return SourceInfo(size, date.fromisoformat(settings.get("published", "")), checksum,
                              settings.get("snapshot_url") or None)
        except ValueError:
            return None

    def save_settings(self):
        self.cache.mkdir(parents=True, exist_ok=True)
        settings = {
            "mode": self.mode.get(),
            "region": self.region_id,
            "local": self.local.get(),
            "date": self.source_date.get(),
            "country": self.country.get(),
            "output": self.output.get(),
            "maptool": self.maptool.get(),
            "profile": self.profile_key(),
            "custom_details": ",".join(option for option in DETAILS if option in self.custom_details),
        }
        settings.update(self.install_settings)
        if self.source_info:
            info = self.source_info
            settings.update(checked_url=self.checked_url, published=info.date.isoformat(),
                            download_size=str(info.size or ""), checksum=info.checksum,
                            snapshot_url=info.url or "")
        with NamedTemporaryFile(mode="w", encoding="utf-8", dir=self.cache, delete=False) as stream:
            temporary = Path(stream.name)
            try:
                json.dump(settings, stream, indent=2)
                stream.write("\n")
            except BaseException:
                stream.close()
                temporary.unlink(missing_ok=True)
                raise
        try:
            temporary.replace(self.settings_file)
        finally:
            temporary.unlink(missing_ok=True)

    def make_window(self):
        style = ttk.Style(self.window)
        style.theme_use("clam")
        heading = font.nametofont("TkDefaultFont").copy()
        heading.configure(size=18, weight="bold")
        style.configure("Header.TFrame", background="#142936")
        style.configure("Title.TLabel", foreground="#effdfd", background="#142936", font=heading)
        style.configure("Primary.TButton", background="#17605c", foreground="#ffffff", padding=(12, 6))
        style.map("Primary.TButton", background=[("disabled", "#dbe4e4"), ("active", "#124e4b")],
                  foreground=[("disabled", "#4b5959"), ("active", "#ffffff")])
        style.configure("Horizontal.TProgressbar", background="#27847e")
        self.heading_font = heading

        header = ttk.Frame(self.window, style="Header.TFrame", padding=(20, 13))
        header.pack(fill="x")
        ttk.Label(header, text="Navit Pocket Map Builder", style="Title.TLabel").pack(anchor="w")

        content = ttk.Frame(self.window, padding=16)
        content.pack(fill="both", expand=True)
        content.columnconfigure(0, weight=5, minsize=260)
        content.columnconfigure(1, weight=6, minsize=340)
        content.rowconfigure(0, weight=1)

        regions = ttk.LabelFrame(content, text="Geofabrik regions", padding=10)
        self.regions_panel = regions
        regions.grid(row=0, column=0, sticky="nsew", padx=(0, 12))
        regions.columnconfigure(0, weight=1)
        regions.rowconfigure(2, weight=1)
        ttk.Label(regions, text="Search regions").grid(row=0, column=0, sticky="w")
        self.search = ttk.Entry(regions, textvariable=self.query)
        self.search.grid(row=1, column=0, columnspan=2, sticky="ew", pady=(3, 8))
        self.search.bind("<Down>", self.focus_regions)
        self.listing = ttk.Treeview(regions, show="tree", selectmode="browse", height=12)
        self.listing.column("#0", minwidth=100, stretch=True)
        self.listing.grid(row=2, column=0, sticky="nsew")
        scroll = ttk.Scrollbar(regions, orient="vertical", command=self.listing.yview)
        scroll.grid(row=2, column=1, sticky="ns")
        self.listing.configure(yscrollcommand=scroll.set)
        self.listing.bind("<ButtonPress-1>", self.guard_selection)
        self.listing.bind("<KeyPress>", self.guard_selection)
        self.listing.bind("<<TreeviewSelect>>", self.select_region)
        self.listing.bind("<Return>", self.check_source)
        self.refresh_button = ttk.Button(regions, text="Refresh catalogue",
                                         command=lambda: self.load_regions(refresh=True))
        self.refresh_button.grid(row=3, column=0, sticky="w", pady=(8, 0))

        form = ttk.LabelFrame(content, text="Map setup", padding=10)
        self.form_panel = form
        form.grid(row=0, column=1, sticky="nsew")
        form.columnconfigure(1, weight=1)
        modes = ttk.Frame(form)
        modes.grid(row=0, column=0, columnspan=3, sticky="w")
        for label, mode in (("Geofabrik", "remote"), ("Local extract", "local")):
            button = ttk.Radiobutton(modes, text=label, variable=self.mode, value=mode,
                                     command=self.select_mode)
            button.pack(side="left", padx=(0, 12))
            self.controls.append(button)
        self.remote_fields = ttk.Frame(form)
        self.remote_fields.grid(row=1, column=0, columnspan=3, sticky="ew", pady=(8, 5))
        ttk.Label(self.remote_fields, textvariable=self.region_label, wraplength=290).grid(
            row=0, column=0, sticky="w")
        self.check_button = ttk.Button(self.remote_fields, text="Check download", command=self.check_source)
        self.check_button.grid(row=1, column=0, sticky="w", pady=(5, 2))
        ttk.Label(self.remote_fields, textvariable=self.download_info, wraplength=290).grid(
            row=2, column=0, sticky="w")

        self.local_fields = ttk.Frame(form)
        self.local_fields.grid(row=1, column=0, columnspan=3, sticky="ew", pady=(8, 5))
        self.local_fields.columnconfigure(1, weight=1)
        self.local_entry, self.local_button = self.path_row(
            self.local_fields, 0, "Extract", self.local, self.choose_local)
        ttk.Label(self.local_fields, text="Extract date").grid(row=1, column=0, sticky="w")
        self.date_entry = ttk.Entry(self.local_fields, textvariable=self.source_date, width=12)
        self.date_entry.grid(row=1, column=1, sticky="w", pady=4)
        ttk.Label(self.local_fields, text="YYYY-MM-DD").grid(row=1, column=2, sticky="w", padx=(8, 0))
        ttk.Label(form, text="Country fallback").grid(row=6, column=0, sticky="w")
        country_entry = ttk.Entry(form, textvariable=self.country, width=6)
        country_entry.grid(row=6, column=1, sticky="w", pady=4)
        ttk.Label(form, text="Optional ISO code").grid(row=6, column=2, sticky="w", padx=(8, 0))
        ttk.Label(form, text="Profile").grid(row=7, column=0, sticky="w", pady=4)
        profile = ttk.Combobox(form, textvariable=self.profile, values=list(PROFILES.values()), state="readonly",
                               width=23)
        profile.grid(row=7, column=1, columnspan=2, sticky="w")
        profile.bind("<<ComboboxSelected>>", lambda _event: self.sync_controls())
        self.detail_buttons = []
        details = ttk.Frame(form)
        details.grid(row=8, column=0, columnspan=3, sticky="w", pady=(8, 6))
        for heading, options in (("Map detail", DISPLAY_DETAILS), ("Routing and search", ROUTING_SEARCH_DETAILS)):
            ttk.Label(details, text=heading).pack(anchor="w", pady=(3, 0))
            for option, label in options.items():
                button = ttk.Checkbutton(details, text=label, variable=self.detail_settings[option],
                                         command=self.set_custom_details)
                button.pack(anchor="w")
                self.detail_buttons.append(button)

        output, choose_output = self.path_row(form, 9, "New output folder", self.output, self.choose_output)
        tool, choose_tool = self.path_row(form, 10, "Maptool", self.maptool, self.choose_maptool)
        self.controls.extend((country_entry, profile, output, choose_output, tool, choose_tool))
        ttk.Label(form, textvariable=self.estimate_info).grid(
            row=11, column=0, columnspan=3, sticky="w", pady=(5, 0))

        footer = ttk.Frame(content)
        footer.grid(row=1, column=0, columnspan=2, sticky="ew", pady=(12, 0))
        footer.columnconfigure(0, weight=1)
        status = ttk.Label(footer, textvariable=self.status, wraplength=600)
        status.grid(row=0, column=0, sticky="ew")
        export_button = ttk.Button(footer, text="Export install…", command=self.open_export)
        export_button.grid(row=0, column=1, rowspan=2, sticky="e", padx=(12, 0))
        update_button = ttk.Button(footer, text="Map updates…", command=self.open_map_update)
        update_button.grid(row=0, column=2, rowspan=2, sticky="e", padx=(8, 0))
        self.controls.extend((export_button, update_button))
        self.build_button = ttk.Button(footer, text="Build map", command=self.build, style="Primary.TButton")
        self.build_button.grid(row=0, column=3, rowspan=2, sticky="e", padx=(8, 0))
        self.progress = ttk.Progressbar(footer, mode="indeterminate")
        self.progress.grid(row=1, column=0, sticky="ew", pady=(6, 0))
        self.progress.grid_remove()

    @staticmethod
    def path_row(form, row, label, variable, choose):
        ttk.Label(form, text=label).grid(row=row, column=0, sticky="w", padx=(0, 8))
        entry = ttk.Entry(form, textvariable=variable, width=18)
        entry.grid(row=row, column=1, sticky="ew", pady=4)
        button = ttk.Button(form, text="Browse…", command=choose)
        button.grid(row=row, column=2, sticky="ew", padx=(8, 0))
        return entry, button

    def focus_regions(self, _event):
        if self.busy:
            return
        first = self.listing.get_children()
        if first:
            target = self.listing.selection() or (first[0],)
            self.listing.selection_set(target)
            self.listing.focus(target[0])
            self.listing.focus_set()
            return "break"

    def filter_regions(self):
        terms = self.query.get().casefold().split()
        self.listing.delete(*self.listing.get_children())
        for region in self.regions.values():
            searchable = f"{region.label} {region.id}".casefold()
            if all(term in searchable for term in terms):
                self.listing.insert("", "end", iid=region.id, text=region.label)
        if self.region_id and self.listing.exists(self.region_id):
            self.listing.selection_set(self.region_id)
            self.listing.see(self.region_id)

    def guard_selection(self, _event):
        if self.busy or self.mode.get() != "remote":
            return "break"

    def select_region(self, _event):
        selected = self.listing.selection()
        if not self.busy and selected and self.mode.get() == "remote" and selected[0] != self.region_id:
            self.region_id = selected[0]
            self.checked_url = ""
            self.source_info = None
            self.sync_controls()

    def select_mode(self):
        self.sync_controls()
        if self.mode.get() == "remote" and not self.regions:
            self.load_regions()

    def choose_local(self):
        path = filedialog.askopenfilename(parent=self.window, title="Choose an OpenStreetMap extract",
                                          filetypes=(("OpenStreetMap PBF", "*.osm.pbf"), ("All files", "*")))
        if path:
            try:
                modified = Path(path).stat().st_mtime
            except OSError as exc:
                self.status.set(f"Could not read extract. {exc}")
                return
            self.local.set(path)
            self.source_date.set(datetime.fromtimestamp(modified).date().isoformat())

    def choose_output(self):
        path = filedialog.asksaveasfilename(parent=self.window, title="Name a new output folder",
                                            confirmoverwrite=False)
        if path:
            self.output.set(path)

    def choose_maptool(self):
        path = filedialog.askopenfilename(parent=self.window, title="Choose the Navit Pocket maptool executable")
        if path:
            self.maptool.set(path)

    def profile_key(self):
        return next(key for key, label in PROFILES.items() if label == self.profile.get())

    def set_custom_details(self):
        self.custom_details = frozenset(option for option, setting in self.detail_settings.items() if setting.get())

    def sync_controls(self):
        def enable(widgets, enabled):
            for widget in widgets:
                widget.state(["!disabled" if enabled else "disabled"])

        remote = self.mode.get() == "remote"
        region = self.regions.get(self.region_id) if remote else None
        if remote:
            self.regions_panel.grid()
            self.form_panel.grid_configure(column=1, columnspan=1)
            self.local_fields.grid_remove()
            self.remote_fields.grid()
        else:
            self.regions_panel.grid_remove()
            self.form_panel.grid_configure(column=0, columnspan=2)
            self.remote_fields.grid_remove()
            self.local_fields.grid()
        enable(self.controls, not self.busy)
        profile = self.profile_key()
        custom = profile == "custom"
        details = profile_details(profile, self.custom_details if custom else None)
        for option, setting in self.detail_settings.items():
            setting.set(option in details)
        enable(self.detail_buttons, custom and not self.busy)
        enable((self.search, self.listing), remote and not self.busy)
        enable((self.refresh_button,), not self.busy)
        enable((self.check_button,), region is not None and not self.busy)
        enable((self.local_entry, self.local_button, self.date_entry), not remote and not self.busy)
        enable((self.build_button,), (not remote or (region is not None and self.source_info is not None))
               and not self.busy)
        self.region_label.set(region.label if region else ("Select a region" if remote else ""))
        self.download_info.set(f"Published {self.source_info.date.isoformat()}  ·  {display_size(self.source_info.size)}"
                               if region and self.source_info else "")

        self.update_estimates()

    def update_estimates(self):
        size = None
        if self.mode.get() == "remote":
            if self.source_info:
                size = self.source_info.size
        elif self.local.get().strip():
            try:
                size = Path(self.local.get()).expanduser().stat().st_size
            except OSError:
                pass
        if size is None:
            self.estimate_info.set("Map and work space estimates appear once the extract size is known.")
            return
        map_size, work_size = estimates(size, self.profile_key())
        self.estimate_info.set(f"Estimated map {display_size(map_size)}  ·  Work space {display_size(work_size)}")

    def start_job(self, name, status, work, completed):
        if self.busy:
            return
        self.busy = True
        self.sync_controls()
        self.show_progress(status)
        self.progress.grid()

        def progress(message, received=None, total=None):
            self.messages.put(("progress", (message, received, total)))

        def worker():
            try:
                self.messages.put(("done", (completed, work(progress))))
            except Exception as exc:
                self.messages.put(("error", f"{name} failed. {exc}"))

        Thread(target=worker, daemon=True).start()

    def show_progress(self, message, received=None, total=None):
        self.status.set(message)
        mode = str(self.progress.cget("mode"))
        if total and received is not None:
            if mode == "indeterminate":
                self.progress.stop()
            self.progress.configure(mode="determinate", maximum=total, value=received)
        elif mode != "indeterminate" or not self.busy_progress:
            self.progress.configure(mode="indeterminate")
            self.progress.start(12)
        self.busy_progress = True

    def poll(self):
        try:
            while True:
                kind, value = self.messages.get_nowait()
                if kind == "progress":
                    self.show_progress(*value)
                    continue
                self.progress.stop()
                self.progress.grid_remove()
                self.busy_progress = False
                self.busy = False
                if kind == "done":
                    completed, result = value
                    completed(result)
                else:
                    self.status.set(value)
                self.sync_controls()
        except Empty:
            pass
        self.poll_id = self.window.after(80, self.poll)

    def load_regions(self, refresh=False):
        def completed(regions):
            self.regions = {region.id: region for region in regions}
            region = self.regions.get(self.region_id)
            if region is None:
                self.region_id = ""
            if region is None or region.url != self.checked_url:
                self.checked_url = ""
                self.source_info = None
            self.filter_regions()
            self.status.set("")

        self.start_job("Catalogue", "Loading regions…",
                       lambda _: load_catalogue(self.cache, refresh=refresh), completed)

    def check_source(self, _event=None):
        region = self.regions.get(self.region_id)
        if self.mode.get() != "remote" or not region:
            return

        def completed(info):
            self.checked_url = region.url
            self.source_info = info
            self.status.set("")

        self.start_job("Download check", "Checking download…", lambda _: inspect_source(region), completed)

    def build(self):
        region = self.regions.get(self.region_id) if self.mode.get() == "remote" else None
        info = self.source_info if region else None
        profile = self.profile_key()
        details = self.custom_details if profile == "custom" else None
        try:
            if self.mode.get() == "remote" and region is None:
                raise ValueError("Choose a region.")
            if region and not info:
                raise ValueError("Check the download before building.")
            local = Path(self.local.get()).expanduser()
            if not region and (not local.is_file() or not local.name.lower().endswith(".osm.pbf")):
                raise ValueError("Choose a local .osm.pbf extract.")
            source_date = None if region else date.fromisoformat(self.source_date.get().strip())
            country = self.country.get().strip().upper() or None
            if country and (len(country) != 2 or not country.isascii() or not country.isalpha()):
                raise ValueError("Use a two-letter ISO country code.")
            if not self.output.get().strip():
                raise ValueError("Choose a new output folder.")
            output = Path(self.output.get()).expanduser().absolute()
            if os.path.lexists(output):
                raise ValueError("The output folder already exists.")
            if not output.parent.is_dir():
                raise ValueError("The parent of the output folder must exist.")
            maptool = Path(self.maptool.get()).expanduser()
            if not maptool.is_file() or not os.access(maptool, os.X_OK):
                raise ValueError("Choose the Navit Pocket maptool executable.")
            self.save_settings()
        except (ValueError, OSError) as exc:
            self.status.set(str(exc))
            return

        def work(progress):
            self.scratch.mkdir(parents=True, exist_ok=True)
            source = local
            map_date = source_date
            if region and info:
                progress("Preparing extract…")

                def report(received, total):
                    progress(f"Downloading extract  {display_size(received)}", received, total)

                source = fetch_source(region, info, self.cache, report)
                map_date = info.date
            progress(f"Building with the {PROFILES[profile]} profile…")
            return build_map(source, output, maptool, self.scratch, map_date, country, region=region,
                             snapshot_url=info.url if info else None, progress=progress,
                             profile=profile, details=details)

        self.start_job("Map build", "Preparing map…", work,
                       lambda result: self.status.set(f"Built {result}"))

    def open_export(self):
        dialog = tk.Toplevel(self.window)
        dialog.title("Export Navit Pocket install")
        dialog.transient(self.window)
        dialog.resizable(True, False)
        form = ttk.Frame(dialog, padding=16)
        form.pack(fill="both", expand=True)
        form.columnconfigure(1, weight=1)
        settings = self.install_settings
        runtime = tk.StringVar(dialog, settings["runtime"])
        converted = tk.StringVar(dialog, self.output.get())
        destination = tk.StringVar(dialog, settings["install_output"])
        mode = tk.StringVar(dialog, MODES.get(settings["install_mode"], MODES["sd"]))
        format_choice = tk.StringVar(dialog, FORMATS.get(settings["install_format"], FORMATS["folder"]))
        card = tk.StringVar(dialog, settings["card_mib"])
        internal = tk.StringVar(dialog, settings["internal_mib"])
        status = tk.StringVar(dialog)

        def browse_folder(variable):
            chosen = filedialog.askdirectory(parent=dialog)
            if chosen:
                variable.set(chosen)

        def choose_destination():
            image = format_choice.get() == FORMATS["image"]
            chosen = filedialog.asksaveasfilename(
                parent=dialog, title="Name a new image file" if image else "Name a new folder",
                defaultextension=".img" if image else "", confirmoverwrite=False)
            if chosen:
                destination.set(chosen)

        _, button = self.path_row(form, 0, "Pocket runtime", runtime, lambda: browse_folder(runtime))
        self.path_row(form, 1, "Converted map folder", converted, lambda: browse_folder(converted))
        self.path_row(form, 2, "New output", destination, choose_destination)
        for row, label, var, options in ((3, "Install mode", mode, MODES), (4, "Output format", format_choice, FORMATS)):
            ttk.Label(form, text=label).grid(row=row, column=0, sticky="w", pady=5)
            ttk.Combobox(form, textvariable=var, values=list(options.values()), state="readonly", width=24).grid(
                row=row, column=1, sticky="w")
        ttk.Label(form, text="Card size (MiB)").grid(row=5, column=0, sticky="w", pady=5)
        ttk.Entry(form, textvariable=card, width=9).grid(row=5, column=1, sticky="w")
        ttk.Label(form, text="Windows Mobile · MBR FAT16").grid(row=5, column=2, sticky="w")
        internal_label = ttk.Label(form, text="Free space on device (MiB)")
        internal_label.grid(row=6, column=0, sticky="w", pady=5)
        internal_entry = ttk.Entry(form, textvariable=internal, width=9)
        internal_entry.grid(row=6, column=1, sticky="w")
        ttk.Label(form, textvariable=status, wraplength=420).grid(row=7, column=0, columnspan=3, sticky="w")

        def sync_internal(*_):
            if mode.get() == MODES["internal"]:
                internal_label.grid()
                internal_entry.grid()
            else:
                internal_label.grid_remove()
                internal_entry.grid_remove()

        def start():
            selected_mode = next(key for key, label in MODES.items() if label == mode.get())
            selected_format = next(key for key, label in FORMATS.items() if label == format_choice.get())
            try:
                if not all(field.get().strip() for field in (runtime, converted, destination)):
                    raise ValueError("Choose a runtime, a converted map folder and a new output.")
                try:
                    capacity = int(card.get())
                    free = int(internal.get()) if selected_mode == "internal" and internal.get().strip() else None
                except ValueError as exc:
                    raise ValueError("Enter space in whole MiB.") from exc
                check_options(selected_mode, selected_format, capacity, free)
                runtime_path, map_path, output_path = (
                    Path(field.get()).expanduser().absolute() for field in (runtime, converted, destination)
                )
                if os.path.lexists(output_path) or not output_path.parent.is_dir():
                    raise ValueError("Choose a new output in an existing folder.")
                settings.update(runtime=str(runtime_path), install_mode=selected_mode,
                                install_format=selected_format, card_mib=card.get(),
                                internal_mib=internal.get(), install_output=str(output_path))
                self.save_settings()
            except (OSError, ValueError) as exc:
                status.set(str(exc))
                return
            dialog.destroy()

            def work(progress):
                progress("Checking the map and packing the install…")
                return export_install(runtime_path, map_path, output_path, mode=selected_mode,
                                      output_format=selected_format, card_mib=capacity, internal_mib=free)

            self.start_job("Install export", "Preparing install…", work,
                           lambda result: self.status.set(f"Exported {result}"))

        export = ttk.Button(form, text="Export install", command=start, style="Primary.TButton")
        export.grid(row=8, column=2, sticky="e", pady=(10, 0))
        mode.trace_add("write", sync_internal)
        sync_internal()
        dialog.grab_set()
        button.focus_set()

    def open_map_update(self):
        dialog = tk.Toplevel(self.window)
        dialog.title("Navit Pocket map updates")
        dialog.transient(self.window)
        form = ttk.Frame(dialog, padding=16)
        form.pack(fill="both", expand=True)
        form.columnconfigure(1, weight=1)
        options = ("Refresh saved map", "Export update card", "Update Run from SD")
        action = tk.StringVar(dialog, options[0])
        source = tk.StringVar(dialog, self.output.get())
        destination = tk.StringVar(dialog)
        output_format = tk.StringVar(dialog, FORMATS["folder"])
        card = tk.StringVar(dialog, self.install_settings["card_mib"])
        updater = tk.StringVar(dialog, str(DEFAULT_UPDATER))
        status = tk.StringVar(dialog)
        ttk.Label(form, text="Action").grid(row=0, column=0, sticky="w")
        ttk.Combobox(form, textvariable=action, values=options, state="readonly", width=25).grid(
            row=0, column=1, sticky="w")
        ttk.Label(form, text="Close Navit before updating an existing install.").grid(
            row=1, column=0, columnspan=3, sticky="w", pady=(6, 8))

        def folder(variable):
            path = filedialog.askdirectory(parent=dialog)
            if path:
                variable.set(path)

        def choose_destination():
            if action.get() == options[2]:
                folder(destination)
                return
            image = action.get() == options[1] and output_format.get() == FORMATS["image"]
            path = filedialog.asksaveasfilename(parent=dialog, confirmoverwrite=False,
                                                 defaultextension=".img" if image else "")
            if path:
                destination.set(path)

        def choose_updater():
            path = filedialog.askopenfilename(parent=dialog, filetypes=(("Windows Mobile", "*.exe"),))
            if path:
                updater.set(path)

        self.path_row(form, 2, "Map folder", source, lambda: folder(source))
        self.path_row(form, 3, "Destination", destination, choose_destination)
        extra = ttk.Frame(form)
        extra.columnconfigure(1, weight=1)
        extra.grid(row=4, column=0, columnspan=3, sticky="ew")
        self.path_row(extra, 0, "Device updater", updater, choose_updater)
        ttk.Label(extra, text="Output format").grid(row=1, column=0, sticky="w")
        ttk.Combobox(extra, textvariable=output_format, values=list(FORMATS.values()),
                     state="readonly", width=19).grid(row=1, column=1, sticky="w")
        ttk.Label(extra, text="Card size (MiB)").grid(row=2, column=0, sticky="w")
        ttk.Entry(extra, textvariable=card, width=8).grid(row=2, column=1, sticky="w")
        ttk.Label(form, textvariable=status, wraplength=520).grid(row=5, column=0, columnspan=3, sticky="w")

        def select_action(*_):
            if action.get() == options[1]:
                extra.grid()
            else:
                extra.grid_remove()

        def start():
            selection = action.get()
            try:
                if not source.get().strip() or not destination.get().strip():
                    raise ValueError("Choose the map folder and destination.")
                old = Path(source.get()).expanduser()
                new = Path(destination.get()).expanduser()
                if selection != options[2] and (os.path.lexists(new) or not new.parent.is_dir()):
                    raise ValueError("Choose a new destination in an existing folder.")
                if selection == options[0]:
                    tool = Path(self.maptool.get()).expanduser()
                    if not tool.is_file() or not os.access(tool, os.X_OK):
                        raise ValueError("Choose the Navit Pocket maptool executable in Map setup.")
                    work = lambda progress: refresh_map(old, new, self.cache, self.scratch, tool, progress)
                elif selection == options[1]:
                    capacity = int(card.get())
                    update_tool = Path(updater.get()).expanduser()
                    fmt = next(key for key, label in FORMATS.items() if label == output_format.get())
                    work = lambda _: export_update(old, new, output_format=fmt, card_mib=capacity,
                                                   updater=update_tool)
                else:
                    if not messagebox.askokcancel("Update installed map",
                                                  "Replace the map in the selected navit folder?",
                                                  parent=dialog):
                        return
                    work = lambda _: update_sd(old, new)
            except (OSError, ValueError) as exc:
                status.set(str(exc))
                return
            dialog.destroy()

            def completed(result):
                if selection == options[0]:
                    self.output.set(str(result.parent))
                    try:
                        self.save_settings()
                    except OSError as exc:
                        self.status.set(f"Updated {result}. Could not save picker settings. {exc}")
                        return
                self.status.set(f"Updated {result}")

            self.start_job("Map update", "Preparing map update…", work, completed)

        ttk.Button(form, text="Continue", command=start, style="Primary.TButton").grid(
            row=6, column=2, sticky="e", pady=(10, 0))
        action.trace_add("write", select_action)
        select_action()
        dialog.minsize(650, 1)
        dialog.grab_set()

    def close(self):
        if self.busy:
            self.status.set("Wait for the current operation to finish before closing.")
            return
        try:
            self.save_settings()
        except OSError as exc:
            messagebox.showwarning("Map Builder", f"Could not save picker settings. {exc}",
                                   parent=self.window)
        self.window.after_cancel(self.poll_id)
        self.window.destroy()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cache-dir", type=Path, default=DEFAULT_CACHE,
                        help="download cache and picker settings")
    parser.add_argument("--scratch", type=Path, help="temporary conversion folder (defaults to work in cache)")
    parser.add_argument("--maptool", type=Path, help="Navit Pocket maptool executable")
    args = parser.parse_args()
    window = tk.Tk()
    MapBuilder(window, args.cache_dir.expanduser(), (args.scratch or args.cache_dir / "work").expanduser(),
               args.maptool)
    window.mainloop()


if __name__ == "__main__":
    main()
