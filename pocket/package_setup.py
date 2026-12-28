"""Append the portable runtime and its starting offset to a Windows Mobile installer."""
import argparse
from pathlib import Path
from struct import pack
from zipfile import ZipFile


def package(runtime, setup, output):
    with ZipFile(runtime) as archive, output.open("xb") as stream:
        stream.write(setup.read_bytes())
        offset = stream.tell()
        files = [f for f in archive.infolist() if f.filename.startswith("navit/") and not f.is_dir()]
        paths = {f.filename[6:].lower() for f in files}
        if len(paths) != len(files) or not {"navit.exe", "navit-core.exe", "navit.xml"} <= paths:
            raise ValueError("Expected one portable Navit Pocket runtime")
        stream.write(pack("<4sI", b"NPK1", len(files)))
        for entry in files:
            path = entry.filename[6:].encode("ascii")
            if (any(part in (b"", b".", b"..") for part in path.split(b"/")) or b"\\" in path
                    or b":" in path or path.lower().split(b"/")[0] in (b"maps", b"data", b"regions", b"navit.xml.local")):
                raise ValueError(entry.filename)
            stream.write(pack("<HII", len(path), entry.file_size, entry.CRC))
            stream.write(path)
            stream.write(archive.read(entry))
        stream.write(pack("<I", offset))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("runtime", "setup", "output"):
        parser.add_argument(name, type=Path)
    package(**vars(parser.parse_args()))
