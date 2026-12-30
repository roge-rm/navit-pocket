"""Turn the shared artwork into transparent runs for the command bar."""
import io
from pathlib import Path
import subprocess
from PIL import Image

root = Path(__file__).resolve().parents[2] / "upstream/navit/icons"
names = ("search nearby bookmark formerdests satellite settings zoom_route main "
         "straight left_2 right_2 turnaround_left map travel zoom_route quit nearby "
         "driving cycling walking stop main description maps position display fullscreen arrow_left map").split()
offsets = []
runs = []
for index, name in enumerate(names):
    offsets.append(len(runs))
    src = root / (f"nav_{name}_wh.svg" if 8 <= index <= 11 else f"pocket/gui_{name}.svg")
    png = subprocess.check_output(["rsvg-convert", "-w", "20", "-h", "20", src])
    image = Image.open(io.BytesIO(png)).convert("RGBA")
    for y in range(20):
        start = 0
        previous = None
        for x in range(21):
            r, g, b, a = image.getpixel((min(x, 19), y))
            colour = None if a < 80 or x == 20 else int(g - r > 50)
            if previous != colour:
                if previous is not None:
                    runs.append((start, y, x-start, previous))
                start, previous = x, colour
offsets.append(len(runs))
print("static const unsigned short offsets[] = {", ",".join(map(str, offsets)), "};")
print("static const unsigned char runs[][4] = {")
for run in runs:
    print("{%d,%d,%d,%d}," % run)
print("};")
