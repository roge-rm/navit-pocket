"""Rasterise the shared icons into Palm RGB565 tiles."""
import io
from pathlib import Path
import struct
import subprocess

from PIL import Image

root = Path(__file__).resolve().parents[2] / "upstream/navit/icons"
tiles = ["search", "nearby", "bookmark", "formerdests", "satellite", "settings", "zoom_route", "main"]
turns = ["straight", "left_2", "right_2", "turnaround_left"]
with open("npUI03e8.bin", "wb") as out:
    for i, icon in enumerate(tiles + turns):
        src = root / ("pocket/gui_" + icon + ".svg" if i < 8 else "nav_" + icon + "_wh.svg")
        data = subprocess.check_output(["rsvg-convert", "-w", "28", "-h", "28", src])
        glyph = Image.open(io.BytesIO(data)).convert("RGBA")
        for colour in ("#006e73" if i in (6, 7) else "#102d46", "#146c80"):
            tile = Image.new("RGB", glyph.size, colour)
            tile.paste(glyph, mask=glyph.getchannel("A"))
            for r, g, b in tile.getdata():
                out.write(struct.pack(">H", (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)))

# The launcher uses a large icon in the grid and a small one in list view.
with Image.open(root.parent / "gui/win32/resources/navit-pocket.ico") as source:
    with open("launcher.rcp", "w") as resources:
        for kind, size in (("ICONFAMILY", 22), ("SMALLICONFAMILY", 9)):
            icon = source.convert("RGBA").resize((size, size), Image.Resampling.LANCZOS)
            rgb = Image.new("RGB", (15, 9) if size == 9 else icon.size, "white")
            rgb.paste(icon, ((rgb.width - size) // 2, 0), mask=icon.getchannel("A"))
            rgb.save(f"icon{size}.bmp")
            rgb.convert("L").point(lambda v: 255 if v > 162 else 0, "1").save(f"mono{size}.bmp")
            print(f'{kind} "mono{size}.bmp" "" "" "icon{size}.bmp"', file=resources)
        print('VERSION ID 1 "0.15.0"', file=resources)
Path("tAIN03e8.bin").write_bytes(b"Navit\0")
