"""Exercise the native Windows package from a clean output directory."""

import os
from pathlib import Path
import subprocess
import sys
import tempfile
import tkinter as tk

kit = Path(sys.argv[1]).resolve()
tools = kit / "tools"
sys.path.insert(0, str(kit / "pocket"))
os.environ["PATH"] = str(tools) + os.pathsep + os.environ["PATH"]

from build_map import build_map
from install_export import export_install
from map_sources import fetch_source, inspect_source, load_catalogue

assert sys.platform == "win32"
window = tk.Tk()
window.destroy()


with tempfile.TemporaryDirectory(prefix="Navit Pocket ") as folder:
    work = Path(folder)
    cache = work / "cache"
    region = next(region for region in load_catalogue(cache) if region.id == "monaco")
    source = inspect_source(region)
    pbf = fetch_source(region, source, cache)
    map_folder = work / "converted"
    map_path = build_map(
        pbf, map_folder, tools / "maptool.exe", work, source.date,
        profile="car-with-more-detail",
    )
    image = export_install(
        kit / "runtime", map_folder, work / "card.img",
        mode="sd", output_format="image", card_mib=192,
    )
    extracted = work / "readback.bin"
    subprocess.run(
        [str(tools / "mcopy.exe"), "-i", f"{image}@@65536",
         "::/navit/maps/map.bin", extracted.name], cwd=work, check=True,
    )
    assert extracted.read_bytes() == map_path.read_bytes()
