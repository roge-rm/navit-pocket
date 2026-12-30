"""Rasterise the shared icons into Palm RGB565 tiles."""
import io
from pathlib import Path
import struct
import subprocess

from PIL import Image

root = Path(__file__).resolve().parents[2] / "upstream/navit/icons"
tiles = ["search", "nearby", "bookmark", "formerdests", "satellite", "settings", "zoom_route", "main"]
turns = ["straight", "left_2", "right_2", "turnaround_left"]
toolbar = ["map", "travel", "zoom_route", "quit", "nearby"]
panels = ["driving", "cycling", "walking", "stop", "main", "description", "maps",
          "position", "display", "fullscreen", "arrow_left", "map"]
icons = tiles + turns + toolbar + panels
sheet = Image.new("RGB", (40, 40*len(icons)))
for i, icon in enumerate(icons):
    src = root / ("nav_" + icon + "_wh.svg" if icon in turns else "pocket/gui_" + icon + ".svg")
    size = 22 if i == 16 else 34 if 12 <= i <= 15 or i in (6, 7, 27, 28) else 40
    data = subprocess.check_output(["rsvg-convert", "-w", str(size), "-h", str(size), src])
    glyph = Image.open(io.BytesIO(data)).convert("RGBA")
    tile = Image.new("RGB", (40, 40), "#006e73" if i in (6, 7, 27, 28) else "#102d46")
    tile.paste(glyph, ((40-size)//2,)*2, glyph.getchannel("A"))
    sheet.paste(tile, (0, i*40))

# Keep the whole set in one Palm resource with a shared RGB565 palette.
indexed = sheet.quantize(256)
with open("npUI03e8.bin", "wb") as out:
    palette = iter(indexed.getpalette())
    for r, g, b in zip(palette, palette, palette):
        out.write(struct.pack(">H", (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)))
    out.write(indexed.tobytes())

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
        print('VERSION ID 1 "0.17.0"', file=resources)
Path("tAIN03e8.bin").write_bytes(b"Navit\0")
