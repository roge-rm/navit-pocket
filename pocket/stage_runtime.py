"""Stage Navit Pocket's Windows Mobile runtime for the desktop Map Builder."""
import argparse
import os
from pathlib import Path
import re
from shutil import copy2, copytree
from tempfile import TemporaryDirectory
from xml.etree import ElementTree as ET

import hud
import layout
import location
import menu

ROOT = Path(__file__).resolve().parents[1]
LAYOUTS = ("navit_layout_car.xml", "navit_layout_car_dark.xml")


def replace_once(source: bytes, original: bytes, replacement: bytes) -> bytes:
    if source.count(original) != 1:
        raise ValueError(f"Unexpected WinCE config near {original.decode()}")
    return source.replace(original, replacement, 1)


def configure(source: bytes, port: int, language: str) -> bytes:
    source = replace_once(source, b'<config xmlns:xi="http://www.w3.org/2001/XInclude">',
                          f'<config xmlns:xi="http://www.w3.org/2001/XInclude" language="{language}" '
                          f'cache_size="2097152">'.encode())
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
    source = menu.transform(hud.transform(source))
    # These labels are generated after the gettext catalogue is built.
    if language == "fr":
        for label, translation in (
            ("Remaining", "Reste"), ("Arrival", "Arrivée"),
            ("No route found", "Aucun itinéraire"), ("Waiting for GPS", "En attente du GPS"),
            ("Calculating route", "Calcul en cours"), ("Recalculating route", "Nouveau calcul"),
        ):
            source = replace_once(source, f'label="{label}"'.encode(), f'label="{translation}"'.encode())
        for label, translation in (
            ("Nearby", "À proximité"), ("Fuel", "Carburant"), ("Charging", "Recharge"),
            ("Food", "Restaurants"), ("Shops", "Commerces"), ("Lodging", "Hébergement"),
            ("Data licences", "Licences"),
        ):
            source = source.replace(f"<text>{label}</text>".encode(), f"<text>{translation}</text>".encode())
    ET.fromstring(source)
    return source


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
            copy2(ROOT / name, stage / name)
        copy2(ROOT / "navit/navit.dtd", stage / "navit.dtd")
        (stage / "navit.xml").write_bytes(configure((binary / "navit.xml").read_bytes(), port, language))
        for name in LAYOUTS:
            (stage / name).write_bytes(layout.transform((binary / name).read_bytes()))

        image_dir = stage / "icons"
        image_dir.mkdir()
        for icon in icons.iterdir():
            if icon.is_file() and icon.suffix.lower() in (".png", ".xpm"):
                copy2(icon, image_dir / icon.name)
        for locale in ("en", "en_CA", "fr"):
            source = locales / locale / "LC_MESSAGES/navit.mo"
            if source.is_file():
                target = stage / "locale" / locale / "LC_MESSAGES/navit.mo"
                target.parent.mkdir(parents=True)
                copy2(source, target)
        copytree(ROOT / "navit/support/espeak/espeak-data", stage / "espeak-data")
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
