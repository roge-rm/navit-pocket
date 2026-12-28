"""Make a Windows Mobile ZIP that can be copied straight to a card or device."""

import argparse
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

from install_export import check_config, runtime_files


def package(runtime: Path, updater: Path, output: Path) -> None:
    files = runtime_files(runtime, "sd")
    check_config(runtime)
    if not updater.is_file() or not updater.stat().st_size:
        raise ValueError("Missing navit-update.exe")
    programs = {"navit.exe": "navit-core.exe", "navit-sd.exe": "navit.exe"}
    with ZipFile(output, "x", compression=ZIP_DEFLATED) as archive:
        for file in files:
            relative = file.relative_to(runtime).as_posix()
            archive.write(file, "navit/" + programs.get(relative, relative))
        archive.write(updater, "navit-update.exe")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runtime", type=Path)
    parser.add_argument("updater", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    package(args.runtime, args.updater, args.output)
