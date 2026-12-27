"""Package the Navit Pocket Map Builder for Debian 13 on amd64."""

import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile

from install_export import check_config, runtime_files


ROOT = Path(__file__).resolve().parents[1]
PACKAGE = "navit-pocket-map-builder"
MODULES = (
    "map_builder.py", "build_map.py", "install_export.py", "map_profiles.py",
    "map_sources.py", "map_update.py", "sd_image.py", "map-rules-car.txt",
)


def stage_maptool(maptool: Path, tools: Path, work: Path) -> None:
    library = maptool.parent.parent / "libnavit_core.so"
    headers = subprocess.check_output(["readelf", "-h", str(maptool)], text=True)
    if not re.search(r"Machine:\s+Advanced Micro Devices X86-64", headers):
        raise ValueError("Build maptool for Linux amd64")
    dynamic = subprocess.check_output(["readelf", "-d", str(maptool)], text=True)
    runpath = re.search(r"\((?:RUNPATH|RPATH)\).*?\[(.*?)\]", dynamic)
    if not runpath or str(library.parent) not in runpath[1].split(":"):
        raise ValueError("Use maptool and libnavit_core.so from the host CMake build")

    tools.mkdir()
    executable = tools / "maptool"
    core = tools / library.name
    shutil.copy2(maptool, executable)
    shutil.copy2(library, core)
    script = work / "relocate.cmake"
    script.write_text(
        f'file(RPATH_CHANGE FILE [[{executable}]] OLD_RPATH [[{runpath[1]}]] NEW_RPATH "$ORIGIN")\n'
        f'file(RPATH_REMOVE FILE [[{core}]])\n',
        encoding="utf-8",
    )
    subprocess.run(["cmake", "-P", str(script)], check=True)
    help_text = subprocess.check_output([str(executable), "--help"], cwd=work, text=True)
    if "rule-file" not in help_text or "--protobuf" not in help_text:
        raise ValueError("This maptool has no custom rules or Protobuf support")


def stage_runtime(archive: Path, install: Path) -> None:
    with ZipFile(archive) as runtime:
        for name in runtime.namelist():
            relative = Path(name)
            if relative.is_absolute() or ".." in relative.parts:
                raise ValueError("Unsafe path in the Pocket runtime archive")
            if relative.parts[0] == "runtime" or name == "navit-update.exe":
                runtime.extract(name, install)
    runtime_files(install / "runtime", "sd")
    check_config(install / "runtime")
    if not (install / "navit-update.exe").is_file():
        raise ValueError("The runtime archive is missing navit-update.exe")


def package(maptool: Path, runtime: Path, output: Path, version: str) -> None:
    if not re.fullmatch(r"\d[\w.+:~-]*", version, flags=re.ASCII):
        raise ValueError("Use a valid Debian package version")
    if os.path.lexists(output):
        raise FileExistsError(f"Output already exists: {output}")

    with TemporaryDirectory(prefix=".navit-deb-", dir=output.parent) as directory:
        work = Path(directory)
        package_root = work / "package"
        prefix = package_root / "usr"
        install = prefix / "lib" / PACKAGE
        sources = install / "pocket"
        sources.mkdir(parents=True)
        for name in MODULES:
            shutil.copyfile(ROOT / "pocket" / name, sources / name)
        stage_runtime(runtime, install)
        stage_maptool(maptool, install / "tools", work)

        docs = prefix / "share" / "doc" / PACKAGE
        docs.mkdir(parents=True)
        (docs / "docs").mkdir()
        for name in ("README.md", "README.upstream.md", "docs/navit-pocket-route.png",
                     "COPYING", "GPL-2", "LGPL-2"):
            shutil.copyfile(ROOT / name, docs / name)
        shutil.copyfile(ROOT / "COPYRIGHT", docs / "copyright")

        launcher = prefix / "bin" / PACKAGE
        launcher.parent.mkdir()
        launcher.write_text(
            f'#!/bin/sh\nexec /usr/bin/python3 -B /usr/lib/{PACKAGE}/pocket/map_builder.py "$@"\n',
            encoding="utf-8",
        )
        launcher.chmod(0o755)
        applications = prefix / "share" / "applications"
        applications.mkdir()
        (applications / f"{PACKAGE}.desktop").write_text(
            "[Desktop Entry]\nType=Application\nName=Navit Pocket Map Builder\n"
            "Comment=Build an offline map and installation for Windows Mobile\n"
            f"Exec={PACKAGE}\nIcon={PACKAGE}\nTerminal=false\nCategories=Utility;Geography;\n",
            encoding="utf-8",
        )
        icons = prefix / "share" / "icons" / "hicolor" / "48x48" / "apps"
        icons.mkdir(parents=True)
        icon = ROOT / "navit/gui/win32/resources/navit-pocket.ico"
        subprocess.run(["convert", f"{icon}[2]", str(icons / f"{PACKAGE}.png")], check=True)

        control = package_root / "DEBIAN"
        control.mkdir()
        (control / "control").write_text(
            f"Package: {PACKAGE}\nVersion: {version}\nArchitecture: amd64\n"
            "Maintainer: rmrf\nSection: utils\nPriority: optional\n"
            "Depends: python3 (>= 3.10), python3-tk, mtools, ca-certificates, libc6 (>= 2.38), "
            "libglib2.0-0t64, liblzma5, libprotobuf-c1, zlib1g\n"
            "Description: Offline map builder for Navit Pocket\n"
            " Download a region or open an OpenStreetMap extract and prepare an SD\n"
            " card or File Store installation for Windows Mobile.\n",
            encoding="utf-8",
        )
        candidate = work / "builder.deb"
        subprocess.run(["dpkg-deb", "--root-owner-group", "--build", str(package_root), str(candidate)], check=True)
        os.link(candidate, output)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("maptool", type=Path, help="maptool from the Linux amd64 CMake build")
    parser.add_argument("runtime", type=Path, help="Windows Mobile runtime ZIP")
    parser.add_argument("output", type=Path, help="new Debian package file")
    parser.add_argument("--version", required=True, help="Debian version, for example 0.6.0~rc2-1")
    args = parser.parse_args()
    try:
        package(args.maptool.resolve(strict=True), args.runtime, args.output.absolute(), args.version)
    except (OSError, ValueError, subprocess.SubprocessError) as exc:
        parser.exit(1, f"Could not package Map Builder: {exc}\n")


if __name__ == "__main__":
    main()
