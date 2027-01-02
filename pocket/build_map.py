"""Convert a Geofabrik-compatible OpenStreetMap PBF to a Navit Pocket map."""
from __future__ import annotations

import argparse
from collections.abc import Iterable
from datetime import date
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
from typing import TYPE_CHECKING, Callable
from zipfile import BadZipFile, ZipFile

from map_profiles import DETAILS, EXTRA_RULES, PROFILES, profile_details, rules_for

if TYPE_CHECKING:
    from map_sources import Region


MAX_MAP_BYTES = (1 << 31) - 1


def sha256(path: Path) -> str:
    with path.open("rb") as stream:
        digest = hashlib.sha256()
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def source_identity(stat: os.stat_result) -> tuple[int, ...]:
    return stat.st_dev, stat.st_ino, stat.st_size, stat.st_mtime_ns, stat.st_ctime_ns


def build_map(source: Path, output: Path, maptool: Path, scratch: Path,
              source_date: date, default_country: str | None = None,
              expected_sha256: str | None = None, *, region: Region | None = None,
              snapshot_url: str | None = None, progress: Callable[[str], None] | None = None,
              profile: str = "car", details: Iterable[str] | None = None) -> Path:
    """Build a map and manifest in a new output directory."""
    included_details = profile_details(profile, details)
    source = source.resolve(strict=True)
    maptool = maptool.resolve(strict=True)
    scratch = scratch.resolve(strict=True)
    output = output.absolute()
    if not source.is_file() or source.suffix.lower() != ".pbf":
        raise ValueError("Choose a local .osm.pbf file")
    if not 1980 <= source_date.year <= 2107:
        raise ValueError("The map date must be in the ZIP date range, 1980 through 2107")
    if default_country is not None and not re.fullmatch("[A-Z]{2}", default_country):
        raise ValueError("Use a two-letter uppercase country code")
    if os.path.lexists(output):
        raise FileExistsError(f"Output already exists: {output}")

    env = dict(os.environ, LC_ALL="C", TZ="UTC")
    if included_details.intersection(EXTRA_RULES):
        help_result = subprocess.run([str(maptool), "--help"], env=env, stdout=subprocess.PIPE,
                                     stderr=subprocess.STDOUT)
        if b"v rules match fallback way types" not in help_result.stdout:
            raise ValueError("Rebuild Navit Pocket maptool to include the selected map details")

    source_stat = source.stat()
    source_digest = sha256(source)
    if expected_sha256 and source_digest != expected_sha256.lower():
        raise ValueError("The source does not match the expected SHA-256")
    options = ["--protobuf", "--ignore-unknown", "--unknown-country", "--pocket-search", "--threads", "1",
               "--timestamp", f"{source_date.isoformat()}T00:00:00"]
    if default_country:
        options += ["--default-country", default_country]
    name = "map.bin"
    with TemporaryDirectory(prefix="navit-map-", dir=scratch) as folder:
        work = Path(folder)
        rules = rules_for(included_details, work)
        command = [str(maptool), *options, "--rule-file", str(rules),
                   "--input-file", str(source), name]
        if progress is None:
            subprocess.run(command, cwd=work, env=env, check=True)
        else:
            with subprocess.Popen(command, cwd=work, env=env, stdout=subprocess.PIPE,
                                  stderr=subprocess.STDOUT, text=True, encoding="utf-8",
                                  errors="replace") as process:
                assert process.stdout is not None
                last = ""
                for line in process.stdout:
                    line = line.strip()
                    if not line:
                        continue
                    last = line
                    phase = re.fullmatch(r"PROGRESS: Phase \d+: (.+?) \d+:\d+(?: \d+ MB)?", line)
                    if phase:
                        progress(phase[1].capitalize())
                if process.wait():
                    raise ValueError(f"Maptool exited with status {process.returncode}. {last}")
        if source_identity(source_stat) != source_identity(source.stat()):
            raise ValueError("The source changed during conversion")
        generated = work / name
        size = generated.stat().st_size
        if size > MAX_MAP_BYTES:
            raise ValueError("The map exceeds 2 GiB. Choose a smaller extract for Windows Mobile.")
        with ZipFile(generated) as archive:
            if not archive.read("index"):
                raise ValueError("The converted map has an empty index")
        manifest = {
            "schema": 1,
            "profile": profile,
            "details": {option: option in included_details for option in DETAILS},
            "source": {"filename": source.name, "date": source_date.isoformat(),
                       "sha256": source_digest, "bytes": source_stat.st_size},
            "converter": {"maptool_sha256": sha256(maptool), "rules_sha256": sha256(rules),
                          "options": options},
            "map": {"filename": name, "sha256": sha256(generated), "bytes": size},
            "attribution": {
                "text": "© OpenStreetMap contributors",
                "url": "https://www.openstreetmap.org/copyright",
                "licence": "ODbL-1.0",
            },
        }
        if region:
            manifest["source"].update(provider="Geofabrik", region_id=region.id,
                                      region=region.label, url=region.url, date_basis="publication")
            if snapshot_url:
                manifest["source"]["snapshot_url"] = snapshot_url
        with TemporaryDirectory(prefix=f".{output.name}-", dir=output.parent) as pending:
            staging = Path(pending) / "result"
            staging.mkdir()
            shutil.move(generated, staging / name)
            (staging / "manifest.json").write_text(
                json.dumps(manifest, indent=2, sort_keys=True, ensure_ascii=False) + "\n",
                encoding="utf-8", newline="\n",
            )
            if os.path.lexists(output):
                raise FileExistsError(f"Output already exists: {output}")
            staging.rename(output)
    return output / name


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="local OpenStreetMap .osm.pbf extract")
    parser.add_argument("output", type=Path, help="new folder for map.bin and manifest.json")
    parser.add_argument("--maptool", type=Path, required=True, help="host maptool built from this project")
    parser.add_argument("--scratch", type=Path, required=True, help="existing folder for temporary conversion files")
    parser.add_argument("--source-date", type=date.fromisoformat, required=True, metavar="YYYY-MM-DD",
                        help="date of the source extract")
    parser.add_argument("--default-country", metavar="ISO2",
                        help="country for unassigned towns in a single-country extract")
    parser.add_argument("--source-sha256", metavar="SHA256",
                        help="verify the extract against a known SHA-256 before converting")
    parser.add_argument("--profile", choices=PROFILES, default="car")
    parser.add_argument("--details", nargs="*", choices=DETAILS, metavar="DETAIL",
                        help="Custom only. Options: " + ", ".join(DETAILS))
    args = parser.parse_args()
    try:
        result = build_map(args.source, args.output, args.maptool, args.scratch,
                           args.source_date, args.default_country, args.source_sha256,
                           profile=args.profile, details=args.details)
    except (ValueError, OSError, subprocess.CalledProcessError, BadZipFile, KeyError) as exc:
        parser.exit(1, f"Map build failed: {exc}\n")
    print(result)


if __name__ == "__main__":
    main()
