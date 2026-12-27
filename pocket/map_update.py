"""Refresh and package a Navit Pocket map without replacing the installation."""
import argparse
from contextlib import contextmanager
from datetime import date
import json
import os
from pathlib import Path
import shutil
import subprocess
from xml.etree import ElementTree as ET
import zlib
from tempfile import TemporaryDirectory
from zipfile import BadZipFile, ZipFile

from build_map import build_map, sha256
from install_export import FORMATS, check_map
from map_sources import fetch_source, inspect_source, load_catalogue
from sd_image import create_payload_image

UPDATE_FOLDER = "navit-update"
UPDATE_EXE = "navit-update.exe"
CHECKSUM = "map.crc"


def read_manifest(folder: Path) -> dict:
    return json.loads((folder / "manifest.json").read_text(encoding="utf-8"))


def refresh_map(previous: Path, output: Path, cache: Path, scratch: Path,
                maptool: Path, progress=lambda message: None) -> Path:
    """Fetch and rebuild the saved Geofabrik region and map profile."""
    try:
        recipe = read_manifest(previous)
        source = recipe["source"]
        if source.get("provider") != "Geofabrik":
            raise ValueError("For a local extract, select the new PBF and build a map.")
        region_id = source["region_id"]
        published = date.fromisoformat(source["date"])
        profile = recipe["profile"]
        options = recipe["converter"]["options"]
        country = options[options.index("--default-country") + 1] if "--default-country" in options else None
        details = None
        if profile == "custom":
            details = [key for key, enabled in recipe["details"].items() if enabled is True]
    except (AttributeError, IndexError, KeyError, TypeError) as exc:
        raise ValueError("The saved map recipe is incomplete") from exc

    progress("Loading saved region…")
    regions = load_catalogue(cache)
    region = next((entry for entry in regions if entry.id == region_id), None)
    if region is None:
        regions = load_catalogue(cache, refresh=True)
        region = next((entry for entry in regions if entry.id == region_id), None)
    if region is None:
        raise ValueError("The saved region is unavailable in the catalogue")
    progress("Checking for a newer extract…")
    latest = inspect_source(region)
    if latest.date < published or (latest.date == published and
                                    (not source.get("snapshot_url") or latest.url == source["snapshot_url"])):
        raise ValueError("The saved map already uses the latest extract")
    progress("Preparing the updated extract…")
    raw = fetch_source(region, latest, cache)
    scratch.mkdir(parents=True, exist_ok=True)
    return build_map(raw, output, maptool, scratch, latest.date, country, region=region,
                     snapshot_url=latest.url, profile=profile, details=details, progress=progress)


def check_map_index(path: Path) -> None:
    with ZipFile(path) as archive:
        if not archive.read("index"):
            raise ValueError("The map has an empty index")


def verify_map(folder: Path) -> None:
    check_map(folder)
    check_map_index(folder / "map.bin")


def prepare_payload(map_folder: Path, payload: Path) -> None:
    payload.mkdir()
    for name in ("map.bin", "manifest.json"):
        shutil.copyfile(map_folder / name, payload / name)
    verify_map(payload)
    checksum = 0
    with (payload / "map.bin").open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            checksum = zlib.crc32(block, checksum)
    (payload / CHECKSUM).write_text(f"{checksum:08x}\n", encoding="ascii", newline="\n")


def export_update(map_folder: Path, output: Path, *, output_format: str, card_mib: int,
                  updater: Path) -> Path:
    if output_format not in FORMATS:
        raise ValueError("Choose a folder or SD image")
    if os.path.lexists(output):
        raise FileExistsError(f"Output already exists: {output}")
    if not updater.is_file():
        raise ValueError("Choose the built Windows Mobile map updater")
    with TemporaryDirectory(prefix=".navit-update-", dir=output.parent) as temporary:
        work = Path(temporary)
        stage = work / "update"
        stage.mkdir()
        prepare_payload(map_folder, stage / UPDATE_FOLDER)
        shutil.copyfile(updater, stage / UPDATE_EXE)
        (stage / "START.txt").write_text(
            "Navit Pocket map update\n\n"
            "Quit Navit. For a File Store install, open the update card in File Explorer\n"
            "and tap navit-update.exe. Check that this update is for the installed region.\n"
            "If interrupted, run the updater again before opening Navit.\n"
            "For Run from SD, use Map Builder on the computer and select the original card.\n"
            "Only write this image onto a spare transfer card.\n",
            encoding="ascii", newline="\r\n")
        image = work / "update.img"
        create_payload_image(tuple(sorted(stage.iterdir())), image, card_mib)
        if output_format == "image":
            os.link(image, output)
        else:
            if os.path.lexists(output):
                raise FileExistsError(f"Output already exists: {output}")
            stage.rename(output)
    return output


def installed_map(install: Path) -> Path:
    configs = (install / "data" / "navit.xml", install / "navit.xml.local", install / "navit.xml")
    config = next((path for path in configs if path.is_file()), None)
    if config is None or not (install / "navit.exe").is_file():
        raise ValueError("Choose the existing navit installation folder, not the card root")
    xml = ET.parse(config)
    maps = [entry.get("data") for group in xml.iter("mapset") if group.get("enabled", "yes") == "yes"
            for entry in group.findall("map") if entry.get("type") == "binfile" and
            entry.get("enabled", "yes") == "yes"]
    for name in ("map.bin", "alberta.bin"):
        if maps == [f"$NAVIT_SHAREDIR/maps/{name}"]:
            return install / "maps" / name
    raise ValueError("The existing config must use one local map.bin or alberta.bin")


@contextmanager
def update_lock(folder: Path):
    lock = folder / ".navit-update.lock"
    if lock.is_symlink():
        raise ValueError("The update lock cannot be a link")
    with lock.open("a+b") as stream:
        if not stream.tell():
            stream.write(b"\0")
            stream.flush()
        stream.seek(0)
        try:
            if os.name == "nt":
                import msvcrt
                msvcrt.locking(stream.fileno(), msvcrt.LK_NBLCK, 1)
            else:
                import fcntl
                fcntl.flock(stream.fileno(), fcntl.LOCK_EX | fcntl.LOCK_NB)
        except OSError as exc:
            raise ValueError("Another map update is in progress or the card is unavailable") from exc
        yield


def sync_directory(folder: Path) -> None:
    if os.name != "nt":
        fd = os.open(folder, os.O_RDONLY)
        try:
            os.fsync(fd)
        finally:
            os.close(fd)


def durable_copy(source: Path, destination: Path) -> None:
    with source.open("rb") as incoming, destination.open("xb") as written:
        shutil.copyfileobj(incoming, written, 1024 * 1024)
        written.flush()
        os.fsync(written.fileno())


@contextmanager
def staging_directory(folder: Path):
    stage = folder / ".navit-map-stage"

    def clear():
        for path in stage.iterdir():
            if path.name not in ("map.bin", "manifest.json") or not path.is_file() or path.is_symlink():
                raise ValueError(f"Unexpected file in the update staging folder: {path.name}")
        for path in stage.iterdir():
            path.unlink()
        stage.rmdir()

    if os.path.lexists(stage):
        if stage.is_symlink() or not stage.is_dir():
            raise ValueError("The update staging path is not a local folder")
        clear()
    stage.mkdir()
    try:
        yield stage
    finally:
        clear()


def update_sd(map_folder: Path, install: Path) -> Path:
    """Replace the map on a closed SD installation and retain its previous map."""
    active = installed_map(install.resolve(strict=True))
    maps = active.parent
    previous = active.with_name(active.name + ".previous")
    manifest = maps / "manifest.json"
    if any(path.is_symlink() for path in (maps, active, previous, manifest)):
        raise ValueError("The installed map, backup, manifest and folder must be local files")
    with update_lock(maps):
        valid_active = active.is_file()
        if valid_active:
            try:
                check_map_index(active)
            except (BadZipFile, OSError, ValueError, KeyError):
                valid_active = False
        if not valid_active:
            if not previous.is_file():
                raise ValueError("The installation has no usable map or recovery copy")
            check_map_index(previous)
            previous.replace(active)
            sync_directory(maps)
        incoming = map_folder / "map.bin"
        with staging_directory(maps) as stage:
            new_size = incoming.stat().st_size
            free = shutil.disk_usage(maps).free
            if free < new_size and previous.is_file() and free + previous.stat().st_size >= new_size:
                try:
                    installed = read_manifest(maps)["map"]
                    valid = (installed["filename"] == active.name and
                             installed["bytes"] == active.stat().st_size and
                             installed["sha256"] == sha256(active))
                except (KeyError, OSError, TypeError, ValueError):
                    valid = False
                if not valid:
                    raise ValueError("Keep the previous map until the active map can be verified")
                verify_map(map_folder)
                previous.unlink()
                sync_directory(maps)
            if shutil.disk_usage(maps).free < new_size:
                raise ValueError("The card has insufficient space to stage the updated map")
            staged_map = stage / "map.bin"
            staged_manifest = stage / "manifest.json"
            durable_copy(incoming, staged_map)
            durable_copy(map_folder / "manifest.json", staged_manifest)
            verify_map(stage)
            recipe = read_manifest(stage)
            recipe["map"]["filename"] = active.name
            if active.name != staged_map.name:
                with staged_manifest.open("w", encoding="utf-8") as stream:
                    json.dump(recipe, stream, indent=2, sort_keys=True, ensure_ascii=False)
                    stream.write("\n")
                    stream.flush()
                    os.fsync(stream.fileno())

            active.replace(previous)
            try:
                sync_directory(maps)
                staged_map.replace(active)
            except OSError:
                if not active.is_file():
                    previous.replace(active)
                    sync_directory(maps)
                raise
            try:
                sync_directory(maps)
                staged_manifest.replace(manifest)
                sync_directory(maps)
            except OSError as exc:
                raise OSError(f"The map switched, but its final metadata could not be saved: {exc}") from exc
    return active


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    refresh = commands.add_parser("refresh", help="rebuild using a saved Geofabrik map recipe")
    refresh.add_argument("previous", type=Path)
    refresh.add_argument("output", type=Path)
    for option in ("cache", "scratch", "maptool"):
        refresh.add_argument(f"--{option}", required=True, type=Path)
    export = commands.add_parser("export", help="prepare a map-only transfer card")
    export.add_argument("map_folder", type=Path)
    export.add_argument("output", type=Path)
    export.add_argument("--format", choices=FORMATS, default="folder")
    export.add_argument("--card-mib", required=True, type=int)
    export.add_argument("--updater", required=True, type=Path)
    apply = commands.add_parser("apply-sd", help="update a closed Run from SD installation")
    apply.add_argument("map_folder", type=Path, help="converter output or navit-update folder")
    apply.add_argument("install", type=Path, help="existing navit folder on the SD card")
    args = parser.parse_args()
    try:
        if args.command == "refresh":
            result = refresh_map(args.previous, args.output, args.cache, args.scratch, args.maptool, print)
        elif args.command == "export":
            result = export_update(args.map_folder, args.output, output_format=args.format,
                                   card_mib=args.card_mib, updater=args.updater)
        else:
            result = update_sd(args.map_folder, args.install)
    except (KeyError, ValueError, OSError, ET.ParseError, BadZipFile, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"Map update failed: {exc}\n")
    print(result)


if __name__ == "__main__":
    main()
