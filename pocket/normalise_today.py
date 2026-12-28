"""Make the Today DLL comparable across installer builds with the same plug-in."""
from pathlib import Path
from struct import unpack_from, pack_into
import sys


def normalise(path):
    data = bytearray(path.read_bytes())
    pe, = unpack_from("<I", data, 60)
    count, = unpack_from("<H", data, pe + 6)
    size, = unpack_from("<H", data, pe + 20)
    optional = pe + 24
    if data[pe:pe+4] != b"PE\0\0" or unpack_from("<H", data, optional)[0] != 0x10b:
        raise ValueError("Expected a PE32 DLL")
    export, = unpack_from("<I", data, optional + 96)
    for i in range(count):
        section = optional + size + 40*i
        address, length, offset = unpack_from("<III", data, section + 12)
        if address <= export and export + 8 <= address + length:
            # COFF and export timestamps, then the optional image checksum.
            for pos in (pe + 8, offset + export - address + 4, optional + 64):
                pack_into("<I", data, pos, 0)
            path.write_bytes(data)
            return
    raise ValueError("Missing Today DLL exports")


if __name__ == "__main__":
    normalise(Path(sys.argv[1]))
