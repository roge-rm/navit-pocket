"""Stage Navit Pocket's Windows Mobile runtime for the desktop Map Builder."""
import argparse
import os
from pathlib import Path
import re
import struct
from shutil import copy2, copytree
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET

import hud
import layout
import location
import menu

UPSTREAM = Path(__file__).resolve().parents[1] / "upstream"
LAYOUTS = ("navit_layout_car.xml", "navit_layout_car_dark.xml")


def replace_once(source: bytes, original: bytes, replacement: bytes) -> bytes:
    if source.count(original) != 1:
        raise ValueError(f"Unexpected WinCE config near {original.decode()}")
    return source.replace(original, replacement, 1)


def configure(source: bytes, port: int, language: str) -> bytes:
    source = replace_once(source, b'<config xmlns:xi="http://www.w3.org/2001/XInclude">',
                          f'<config xmlns:xi="http://www.w3.org/2001/XInclude" language="{language}" '
                          f'cache_size="4194304">'.encode())
    source = replace_once(source, b'zoom="256"', b'zoom="128"')
    source = replace_once(source, b'center="11.5666 48.1333"',
                          f'center="{location.LON} {location.LAT}"'.encode())
    source = replace_once(source, b'source="wince:COM2:" baudrate="4800"',
                          f'source="wince:COM{port}:" follow="1"'.encode())
    source = replace_once(source, b'$NAVIT_SHAREDIR/maps/osm_bbox_11.3,47.9,11.7,48.2.bin',
                          b'$NAVIT_SHAREDIR/maps/map.bin')
    source = replace_once(source, b'<gui type="internal" enabled="yes">',
                          b'<gui type="internal" enabled="yes" fullscreen="1" font_size="240" '
                          b'icon_xs="16" icon_s="32" icon_l="32" spacing="2">')
    source = replace_once(source, b'route_depth="4:25%,8:40000,18:10000"',
                          b'route_depth="4:10%,8:20000,12:6000,18:2000"')
    source, count = re.subn(rb'^[ \t]*<speech type="cmdline" data="PowerShell[^\r\n]*\r?\n',
                            b'', source, flags=re.MULTILINE)
    if count != 1:
        raise ValueError("Expected the Windows speech configuration")
    source = re.sub(rb'^[ \t]*<osd [^\r\n]*?/>\r?\n', b'', source, flags=re.MULTILINE)
    source = replace_once(source, b'\t\t<!-- Traffic -->',
                          b'\t\t<osd type="text"/>\n'
                          b'\t\t<speech type="espeak" cps="15"/>\n\t\t<!-- Traffic -->')
    source = replace_once(source, b'default_layout="Car"', b'default_layout="Car" osd_configuration="1"')
    for profile, speed, distance, depth in (("bike", 3, 8, 3500), ("pedestrian", 2, 5, 1500)):
        start = source.index(f'<vehicleprofile name="{profile}"'.encode())
        end = source.index(b"</vehicleprofile>", start)
        block = source[start:end]
        # Only load street-level detail along the trip and around the endpoints.
        block = re.sub(rb'route_depth="[^"]+"', f'route_depth="18:25%,18:{depth}"'.encode(), block)
        block = re.sub(rb'static_speed="\d+" static_distance="\d+"',
                       f'static_speed="{speed}" static_distance="{distance}"'.encode(), block)
        if profile == "bike":
            block = block.replace(b'path,track_ground', b'path,track_ground,track_unpaved,track_grass')
            for road, cost_speed in (("street_2_city", 18), ("street_3_city", 16),
                                     ("street_4_land", 14), ("street_n_lanes", 13)):
                block = re.sub(rb'(<roadprofile item_types="' + road.encode() + rb'[^"]*" speed=")20',
                               lambda m: m[1] + str(cost_speed).encode(), block)
        source = source[:start] + block + source[end:]
    source = menu.transform(hud.transform(source))
    ET.fromstring(source)
    return source


# Names and sizes of the icons the first map and the menus ask for, besides the first screen's own.
MORE_ICONS = (("gui_home", 32), ("gui_arrow_right", 16), ("gui_arrow_left", 16), ("gui_active", 16),
              ("gui_position", 16), ("gui_stop", 16), ("pocket_zoom_in", 44), ("pocket_zoom_out", 44),
              ("status_no_route_wh", 32), ("status_position_wait_wh", 32), ("status_calculating_wh", 32),
              ("status_recalculating_wh", 32))
SIZES = (8, 12, 16, 22, 24, 32, 36, 48, 64, 72, 96, 128, 192, 256)


def icon_files(icons: Path, name: str, size: int, scale: int) -> list[str]:
    """The files image_new_helper in graphics.c asks for, up to the first that is there."""
    larger = next(i for i, other in enumerate(SIZES) if other > size)
    tried = ([size * scale] if scale > 1 else []) + [size, *SIZES[larger + 1:]]
    files = [f"{name}_{pixels}_{pixels}.png" for pixels in tried]
    found = next(i for i, file in enumerate(files) if (icons / file).is_file())
    return files[:found + 1]


def pack_menu(icons: Path) -> None:
    """Read the usual icons in one pass on a slow card. An empty one is a file that isn't there."""
    tiles = re.findall(r"<img src='([^']+)'", menu.MAIN.split(b"<a name='Travel'", 1)[0].decode("ascii"))
    turns = sorted(icon.name[:-len("_40_40.png")] for icon in icons.glob("nav_*_wh_40_40.png"))
    for scale in (1, 2):
        buttons = ("gui_map", "gui_travel", "gui_compass", "gui_quit", "gui_zoom_route", "gui_main")
        entries = [(icon, 24) for icon in buttons] + [("gui_map", 32)]
        entries.extend((tile, size) for size in (32, 40) for tile in tiles)
        entries.extend(MORE_ICONS)
        if scale == 1:  # the VGA ones don't fit
            entries.extend((turn, 40) for turn in turns)
        data = bytearray()
        for name in dict.fromkeys(file for icon, size in entries for file in icon_files(icons, icon, size, scale)):
            png = (icons / name).read_bytes() if (icons / name).is_file() else b""
            if png and not png.startswith(b"\x89PNG\r\n\x1a\n") or len(png) > 65535 or len(name) > 255:
                raise ValueError(f"Invalid menu icon {name!r}")
            data.extend(struct.pack("<BH", len(name), len(png)))
            data.extend(name.encode("ascii"))
            data.extend(png)
        if len(data) > 65535:
            raise ValueError("Menu icons exceed 64 KiB")
        (icons / f"menu{scale}.dat").write_bytes(struct.pack("<H", len(data)) + data)


def stage_runtime(build: Path, locales: Path, output: Path, *, port: int = 7,
                  language: str = "en_CA") -> None:
    if not 1 <= port <= 99 or language not in ("en_CA", "fr"):
        raise ValueError("Choose a COM port from 1 to 99 and a supported language")
    if os.path.lexists(output):
        raise FileExistsError(f"Output already exists: {output}")
    binary = build / "navit"
    icons = binary / "icons"
    required = ("pocket_zoom_in_44_44.png", "pocket_zoom_in_88_88.png",
                "gui_search_40_40.png", "gui_search_80_80.png")
    if not all((icons / name).is_file() for name in required):
        raise ValueError("Build the WinCE images target first")
    if not (locales / "fr/LC_MESSAGES/navit.mo").is_file():
        raise ValueError("Choose the compiled locale directory containing fr/LC_MESSAGES/navit.mo")
    with TemporaryDirectory(prefix=".navit-runtime-", dir=output.parent) as temporary:
        stage = Path(temporary) / "runtime"
        stage.mkdir()
        for name in ("navit.exe", "navit-sd.exe"):
            copy2(build / name, stage / name)
        for name in ("COPYING", "COPYRIGHT", "GPL-2", "LGPL-2"):
            copy2(UPSTREAM / name, stage / name)
        copy2(UPSTREAM / "navit/navit.dtd", stage / "navit.dtd")
        (stage / "navit.xml").write_bytes(configure((binary / "navit.xml").read_bytes(), port, language))
        for name in LAYOUTS:
            for mode in ("Car", "Cycling", "Walking"):
                target = name.replace("_car", "_" + mode.lower())
                (stage / target).write_bytes(layout.transform((binary / name).read_bytes(), mode))

        image_dir = stage / "icons"
        image_dir.mkdir()
        for icon in icons.iterdir():
            if icon.is_file() and icon.suffix.lower() in (".png", ".xpm"):
                copy2(icon, image_dir / icon.name)
        pack_menu(image_dir)
        for locale in ("en", "en_CA", "fr"):
            source = locales / locale / "LC_MESSAGES/navit.mo"
            if source.is_file():
                target = stage / "locale" / locale / "LC_MESSAGES/navit.mo"
                target.parent.mkdir(parents=True)
                copy2(source, target)
        copytree(UPSTREAM / "navit/support/espeak/espeak-data", stage / "espeak-data")
        if os.path.lexists(output):
            raise FileExistsError(f"Output already exists: {output}")
        stage.rename(output)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path, help="WinCE build directory containing both executables")
    parser.add_argument("output", type=Path, help="new runtime folder")
    parser.add_argument("--locale-dir", type=Path, help="compiled locale directory (default BUILD/locale)")
    parser.add_argument("--gps-port", type=int, default=7, help="GPS COM port (default 7 for rx5915)")
    parser.add_argument("--language", choices=("en_CA", "fr"), default="en_CA")
    args = parser.parse_args()
    try:
        stage_runtime(args.build, args.locale_dir or args.build / "locale", args.output,
                      port=args.gps_port, language=args.language)
    except (OSError, ValueError, ET.ParseError) as exc:
        parser.exit(1, f"Runtime staging failed: {exc}\n")
    print(args.output)


if __name__ == "__main__":
    main()
