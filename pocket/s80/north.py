"""Mercator northing at quarter-degree intervals, including the interpolation margin."""
import math

print("static const long north[] = {")
for i in range(343):
    print(round(6371000 * math.asinh(math.tan(math.radians(i / 4)))), end=",\n")
print("};")
