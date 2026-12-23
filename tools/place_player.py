#!/usr/bin/env python3
"""Read or set where the player stands in a running bl2native, to reach a test scene without the walk.

    python3 tools/place_player.py PID                  where the player and the loaded cloths and vehicles are
    python3 tools/place_player.py PID --show Den       where the player and the enemy dens are
    python3 tools/place_player.py PID X Y Z [YAW]      put them there, in Unreal units (50 to a metre), yaw in degrees

It writes the pawn's Location straight into the guest's memory (mapped at its own addresses on the host CPU), so
nothing between the two places is touched.
"""

import argparse
import struct
from pathlib import Path

# bl2-decomp docs/notes/engine-anchors.md
NAMES = 0x01A407F4
OBJECTS = 0x01A82BD0
IMAGE = 0x00400000
OUTER, NAME, CLASS = 0x28, 0x2C, 0x34
LOCATION, ROTATION = 0x60, 0x6C  # of an Actor
SHOWN = ("KActor", "SkeletalMeshActor", "Vehicle", "Cloth")


class Guest:
    def __init__(self, pid: int):
        self.memory = Path(f"/proc/{pid}/mem").open("r+b", buffering=0)
        self.base = self.find_base(pid)

    def find_base(self, pid: int) -> int:
        """Where guest address 0 is: 0 on the host CPU, the start of the JIT's reservation otherwise."""
        starts = [int(line.split("-")[0], 16) for line in Path(f"/proc/{pid}/maps").read_text().splitlines()]
        for base in [0, *(at for start in starts if 1 << 32 <= start < 1 << 47 for at in (start, start - IMAGE))]:
            self.base = base
            try:
                pe = self.words(IMAGE + 0x3C, 1)[0]
                if self.read(IMAGE, 2) == b"MZ" and self.words(IMAGE + pe + 0x34, 1)[0] == IMAGE:
                    return base
            except (OSError, struct.error):
                continue
        raise SystemExit(f"process {pid} has no game image mapped")

    def read(self, address: int, size: int) -> bytes:
        self.memory.seek(self.base + address)
        return self.memory.read(size)

    def write(self, address: int, data: bytes) -> None:
        self.memory.seek(self.base + address)
        self.memory.write(data)

    def words(self, address: int, count: int) -> tuple[int, ...]:
        return struct.unpack(f"<{count}I", self.read(address, count * 4))

    def name(self, index: int) -> str:
        entry = self.words(self.words(NAMES, 1)[0] + index * 4, 1)[0]
        return self.read(entry + 0x10, 64).split(b"\0")[0].decode("latin-1") if entry else ""

    def objects(self):
        """Every object that is not a class default, with its class's name and its own."""
        data, count = self.words(OBJECTS, 2)
        classes: dict[int, str] = {}
        for address in self.words(data, count):
            if not address:
                continue
            try:
                index, kind = self.words(address + NAME, 1)[0], self.words(address + CLASS, 1)[0]
                if kind not in classes:
                    classes[kind] = self.name(self.words(kind + NAME, 1)[0])
                name = self.name(index)
            except OSError:
                continue
            if not name.startswith("Default__"):
                yield address, classes[kind], name

    def place(self, actor: int) -> tuple[float, ...]:
        return struct.unpack("<3f", self.read(actor + LOCATION, 12))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("pid", type=int)
    parser.add_argument("place", nargs="*", type=float, metavar="X Y Z [YAW]")
    parser.add_argument("--show", action="append", metavar="WORD", help="list classes with WORD in their name instead")
    options = parser.parse_args()
    shown = options.show or SHOWN
    guest = Guest(options.pid)
    if options.place and len(options.place) not in (3, 4):
        parser.error("a place is X Y Z, with an optional yaw")
    for address, kind, name in guest.objects():
        if options.place:
            if kind == "WillowPlayerPawn":
                guest.write(address + LOCATION, struct.pack("<3f", *options.place[:3]))
            elif kind == "WillowPlayerController" and len(options.place) == 4:
                guest.write(address + ROTATION, struct.pack("<3i", 0, int(options.place[3] / 360 * 65536), 0))
        elif kind == "WillowPlayerPawn" or (any(word in kind for word in shown) and "Component" not in kind):
            x, y, z = guest.place(address)
            if (x, y, z) != (0, 0, 0):
                print(f"{address:#010x} {kind} {name}: {x:.0f} {y:.0f} {z:.0f}")


if __name__ == "__main__":
    main()
