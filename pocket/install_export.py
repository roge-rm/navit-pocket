"""Package a converted map and a Navit Pocket runtime for Windows Mobile."""

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import xml.etree.ElementTree as ET

from build_map import MAX_MAP_BYTES, sha256
from map_profiles import PROFILES
from sd_image import MAX_CARD_MIB, MIB, MIN_CARD_MIB, build_image, create_card

MODES = {"sd": "Run from SD", "internal": "Copy to internal storage"}
FORMATS = {"folder": "Copyable folder", "image": "SD card image"}
CLUSTER_BYTES = 32 * 1024
INTERNAL_RESERVE_BYTES = MIB
# Ratios from the Alberta Car and detailed builds, rounded up.
MAP_RATIO = {name: 0.20 if name == "car" else 0.70 for name in PROFILES}
WORK_RATIO = 10


def estimates(extract_bytes: int, profile: str) -> tuple[int, int]:
    return round(extract_bytes * MAP_RATIO[profile]), extract_bytes * WORK_RATIO


def check_options(mode: str, output_format: str, card_mib: int, internal_mib: int | None = None) -> None:
    if mode not in MODES or output_format not in FORMATS:
        raise ValueError("Choose an install mode and output format")
    if not MIN_CARD_MIB <= card_mib <= MAX_CARD_MIB:
        raise ValueError(f"Use a card size from {MIN_CARD_MIB} to {MAX_CARD_MIB} MiB")
    if mode == "internal" and (internal_mib is None or internal_mib < 1):
        raise ValueError("Enter the free space on the device in MiB")


def runtime_files(runtime: Path, mode: str) -> list[Path]:
    required = ("navit.exe", "navit.xml", "locale/fr/LC_MESSAGES/navit.mo",
                "espeak-data/voices/en", "espeak-data/voices/fr",
                "espeak-data/en_dict", "espeak-data/fr_dict",
                "espeak-data/phondata", "espeak-data/phonindex", "espeak-data/phontab")
    if mode == "sd":
        required += ("navit-sd.exe",)
    if not all((runtime / name).is_file() and (runtime / name).stat().st_size for name in required):
        raise ValueError("Choose an unpacked Navit Pocket runtime folder")
    paths = sorted(runtime.rglob("*"))
    seen = set()
    for path in paths:
        if path.is_symlink() or not (path.is_dir() or path.is_file()):
            raise ValueError(f"Unsupported runtime entry: {path.relative_to(runtime)}")
        relative = path.relative_to(runtime)
        key = relative.as_posix().casefold()
        if key in seen:
            raise ValueError(f"Runtime contains conflicting Windows filenames: {relative}")
        seen.add(key)
        if relative.parts[0].casefold() in ("maps", "data"):
            raise ValueError("Use a clean runtime without maps or saved data")
        if path.name.casefold() == "navit.xml.local":
            raise ValueError(f"Remove the local configuration override: {relative}")
        if path.name.casefold() in ("2577", "store.txt"):
            raise ValueError(f"Remove the private emulator transfer probe: {relative}")
        if path.suffix.casefold() in (".exe", ".lnk", ".cab") and relative.as_posix() not in (
                "navit.exe", "navit-sd.exe"):
            raise ValueError(f"Unexpected executable or shortcut in the runtime: {relative}")
    return paths


def check_config(runtime: Path) -> None:
    try:
        root = ET.parse(runtime / "navit.xml").getroot()
    except ET.ParseError as exc:
        raise ValueError("The runtime has an invalid navit.xml") from exc
    maps = [entry.get("data") for mapset in root.iter("mapset") if mapset.get("enabled", "yes") == "yes"
            for entry in mapset.findall("map")
            if entry.get("type") == "binfile" and entry.get("enabled", "yes") == "yes"]
    if maps != ["$NAVIT_SHAREDIR/maps/map.bin"]:
        raise ValueError("The runtime must use maps/map.bin from its own install folder")


def check_map(map_folder: Path) -> None:
    navmap = map_folder / "map.bin"
    manifest_path = map_folder / "manifest.json"
    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        record = manifest["map"]
        size = navmap.stat().st_size
        if record["filename"] != navmap.name or not 0 < size <= MAX_MAP_BYTES or size != record["bytes"]:
            raise ValueError("The map size does not match the manifest or exceeds the Windows Mobile limit")
        if record["sha256"] != sha256(navmap):
            raise ValueError("The map checksum does not match the manifest")
    except (KeyError, TypeError) as exc:
        raise ValueError("The map manifest is incomplete") from exc


def installed_bytes(runtime: Path) -> int:
    """Round each file and directory up for a 32 KiB allocation unit."""
    used = CLUSTER_BYTES
    for path in runtime.rglob("*"):
        size = path.stat().st_size if path.is_file() else CLUSTER_BYTES
        used += (size + CLUSTER_BYTES - 1) // CLUSTER_BYTES * CLUSTER_BYTES
    return used


def instructions(mode: str) -> str:
    if mode == "sd":
        return (
            "Navit Pocket on SD\n\n"
            "In File Explorer, open the card, open navit, then tap navit.exe.\n"
            "Allow about 2 MB of free temporary space on the device.\n"
            "Quit Navit before removing the card. Favourites and History are saved on the card.\n"
        )
    return (
        "Navit Pocket in internal storage\n\n"
        "On the device, quit Navit and check the free space in the iPAQ File Store.\n"
        "For a first installation, copy the navit folder from the card into the File Store.\n"
        "Open the copied folder in File Explorer and tap navit.exe.\n"
        "If you already have Navit installed, keep the original folder and its saved data.\n"
    )


def export_install(runtime: Path, map_folder: Path, output: Path, *, mode: str,
                   output_format: str, card_mib: int, internal_mib: int | None = None) -> Path:
    """Write a complete folder or card image after checking the destination budgets."""
    check_options(mode, output_format, card_mib, internal_mib)
    if os.path.lexists(output):
        raise FileExistsError(f"Output already exists: {output}")
    runtime = runtime.resolve(strict=True)
    output = output.absolute()
    if output.resolve().is_relative_to(runtime):
        raise ValueError("Keep the output outside the runtime folder")
    paths = runtime_files(runtime, mode)
    navmap = map_folder / "map.bin"
    manifest = map_folder / "manifest.json"
    if navmap.stat().st_size >= card_mib * MIB:
        raise ValueError(f"The map alone does not fit a {card_mib} MiB card")
    with TemporaryDirectory(prefix=".navit-install-", dir=output.parent) as work:
        stage = Path(work) / "install"
        target = stage / "navit"
        target.mkdir(parents=True)
        for path in paths:
            relative = path.relative_to(runtime)
            if relative.as_posix() in ("navit.exe", "navit-sd.exe"):
                continue
            destination = target / relative
            if path.is_dir():
                destination.mkdir(exist_ok=True)
            else:
                shutil.copy2(path, destination)
        if mode == "sd":
            shutil.copy2(runtime / "navit-sd.exe", target / "navit.exe")
            shutil.copy2(runtime / "navit.exe", target / "navit-core.exe")
        else:
            shutil.copy2(runtime / "navit.exe", target / "navit.exe")
        check_config(target)
        maps = target / "maps"
        maps.mkdir()
        shutil.copy2(navmap, maps / navmap.name)
        shutil.copy2(manifest, maps / manifest.name)
        check_map(maps)
        if mode == "internal":
            assert internal_mib is not None
            needed = installed_bytes(target) + INTERNAL_RESERVE_BYTES
            if needed > internal_mib * MIB:
                raise ValueError(f"Allow at least {(needed + MIB - 1) // MIB} MiB free on the device")
        (stage / "START.txt").write_text(instructions(mode), encoding="ascii", newline="\r\n")

        if output_format == "image":
            build_image(stage, output, card_mib, mode=mode)
        else:
            create_card(stage, Path(work) / "fit.img", card_mib, mode=mode)
            if os.path.lexists(output):
                raise FileExistsError(f"Output already exists: {output}")
            stage.rename(output)
    return output


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runtime", type=Path, help="unpacked Navit Pocket runtime")
    parser.add_argument("map_folder", type=Path, help="converter output with map.bin and manifest.json")
    parser.add_argument("output", type=Path, help="new install folder or image file")
    parser.add_argument("--mode", choices=MODES, required=True)
    parser.add_argument("--format", choices=FORMATS, default="folder")
    parser.add_argument("--card-mib", type=int, required=True)
    parser.add_argument("--internal-mib", type=int, help="free space reported by the device")
    args = parser.parse_args()
    try:
        result = export_install(args.runtime, args.map_folder, args.output, mode=args.mode,
                                output_format=args.format, card_mib=args.card_mib,
                                internal_mib=args.internal_mib)
    except (ValueError, OSError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"Install export failed: {exc}\n")
    print(result)


if __name__ == "__main__":
    main()
