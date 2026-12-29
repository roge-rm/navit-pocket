"""Record absolute pointers to rebase when Palm OS loads the ARM resource."""
import pathlib
import struct
import subprocess


def output(tool, flag):
    return subprocess.check_output(["arm-palmos-" + tool, flag, "map.elf"], text=True).splitlines()


size = pathlib.Path("armc03e8.bin").stat().st_size
entry, = [int(line.split()[0], 16) for line in output("nm", "-n") if line.endswith(" T entry")]
offsets = [entry]
for line in output("objdump", "-r"):
    if "R_ARM_" in line:
        address, kind, symbol = line.split()[:3]
        if kind == "R_ARM_ABS32":
            offsets.append(int(address, 16))
        elif kind != "R_ARM_PC24":
            raise ValueError(line)
if size > 65535 or any(x % 4 or x >= size for x in offsets):
    raise ValueError("Invalid ARM resource size or relocation")
pathlib.Path("npRL03e8.bin").write_bytes(struct.pack(f">{len(offsets)}H", *offsets))
