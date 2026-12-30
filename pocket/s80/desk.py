"""Package the SDK's resource and bitmap files in a Unicode Series 80 AIF."""
from pathlib import Path
from struct import pack

header = Path("Desk.uid").read_bytes()
resource = Path("Desk.rsc").read_bytes()
icons = Path("Desk.mbm").read_bytes()
assert len(header) == 16 and resource and icons
Path("Navit.aif").write_bytes(header + pack("<I", len(resource)) + resource
                              + b"_" * (-len(resource) % 4) + icons)
