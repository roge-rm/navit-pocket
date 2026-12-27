"""Export a Navit Pocket SD folder as an MBR FAT16 image using mtools."""
import argparse
import os
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory

MIB = 1024 * 1024
MIN_CARD_MIB = 192
MAX_CARD_MIB = 2047
SECTOR_BYTES = 512
PARTITION_START = 128


def build_image(folder: Path, image: Path, mib: int = MIN_CARD_MIB, *, mode: str = "sd") -> None:
    if os.path.lexists(image):
        raise FileExistsError(f"Image already exists: {image}")
    with TemporaryDirectory(prefix=".navit-sd-", dir=image.parent) as stage:
        candidate = Path(stage) / "card.img"
        create_card(folder, candidate, mib, mode=mode)
        os.link(candidate, image)


def create_card(folder: Path, candidate: Path, mib: int, *, mode: str) -> None:
    """Pack the install into a new image inside a private staging folder."""
    if mode not in ("sd", "internal"):
        raise ValueError("Choose Run from SD or Copy to internal storage")
    navit = folder / "navit"
    instructions = folder / "START.txt"
    files = ("navit.exe", "navit.xml")
    if mode == "sd":
        files += ("navit-core.exe",)
    if not all((navit / name).is_file() for name in files) or not instructions.is_file():
        raise ValueError("The staged folder is missing the Navit runtime or START.txt")

    create_payload_image((navit, instructions), candidate, mib)


def create_payload_image(entries: tuple[Path, ...], candidate: Path, mib: int) -> None:
    """Create a FAT16 image with the supplied files and directories at its root."""
    if not MIN_CARD_MIB <= mib <= MAX_CARD_MIB:
        raise ValueError("Use a card size from 192 to 2047 MiB")
    sectors = mib * MIB // SECTOR_BYTES
    partition_sectors = sectors - PARTITION_START
    mbr = bytearray(SECTOR_BYTES)
    end_marker = b"\xfe\xff\xff"
    struct.pack_into("<B3sB3sII", mbr, 446, 0, end_marker, 6, end_marker, PARTITION_START, partition_sectors)
    mbr[510:] = b"\x55\xaa"

    with candidate.open("xb") as stream:
        stream.write(mbr)
        stream.truncate(sectors * SECTOR_BYTES)
    partition = f"{candidate}@@{PARTITION_START * SECTOR_BYTES}"
    subprocess.run(["mformat", "-i", partition, "-T", str(partition_sectors), "-h", "64",
                    "-s", "32", "-H", str(PARTITION_START), "-c", "64", "::"], check=True)
    copied = subprocess.run(["mcopy", "-s", "-Q", "-m", "-i", partition,
                             *map(str, entries), "::/"], stdin=subprocess.DEVNULL,
                            capture_output=True, text=True, errors="replace",
                            env=dict(os.environ, LC_ALL="C"))
    if copied.returncode:
        message = "\n".join(part.strip() for part in (copied.stdout, copied.stderr) if part.strip())
        if "disk full" in message.lower() or "not enough" in message.lower():
            raise ValueError(f"The install does not fit a {mib} MiB card")
        raise ValueError(message or "Could not copy the install to the card image")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="folder staged by card.py --run-from-sd")
    parser.add_argument("image", type=Path, help="new SD image file")
    parser.add_argument("--mib", type=int, default=192, help="card capacity in MiB")
    args = parser.parse_args()
    try:
        build_image(args.folder, args.image, args.mib)
    except (ValueError, OSError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"SD image build failed: {exc}\n")


if __name__ == "__main__":
    main()
