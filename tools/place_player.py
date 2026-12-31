#!/usr/bin/env python3
"""Read or set where the player stands in a running bl2native, to reach a test scene without the walk.

    python3 tools/place_player.py PID                  where the player and the loaded cloths and vehicles are
    python3 tools/place_player.py PID --show Den       where the player and the enemy dens are
    python3 tools/place_player.py PID --commands       let the game's console run commands, "open Ice_P" to go to a level
    python3 tools/place_player.py PID X Y Z [YAW]      put player 1 there, in Unreal units (50 to a metre), yaw in degrees

The console opens with the key that `ConsoleKey` names in the profile's WillowInput.ini (`Tilde`); as shipped it says
every line in the chat instead. It writes the pawn's Location straight into the guest's memory (mapped at its own addresses on the host CPU), so
nothing between the two places is touched.
"""

import argparse
import re
import struct
from pathlib import Path

DECOMP = Path(__file__).resolve().parent.parent / "external" / "bl2-decomp"


def constants(*maps: str) -> dict[str, int]:
    """Every name in the decomp's maps with its address or offset."""
    lines = (line for path in maps for line in (DECOMP / "config" / path).read_text().splitlines())
    found = (re.match(r"([\w.]+)\s*=\s*(0x[0-9A-Fa-f]+);", line) for line in lines)
    return {match[1]: int(match[2], 16) for match in found if match}


MAP = constants("symbols/borderlands2.txt", "layouts/borderlands2.txt")
NAMES, OBJECTS = MAP["g_Names"], MAP["g_Objects"]
IMAGE = 0x00400000
NAME, CLASS = MAP["UObject.name"], MAP["UObject.class"]
LOCATION, ROTATION = MAP["AActor.location"], MAP["AActor.rotation"]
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
        return self.read(entry + MAP["NameEntry.text"], 64).split(b"\0")[0].decode("latin-1") if entry else ""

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

    def player(self, number: int) -> tuple[int, int]:
        """The controller and the pawn of a player at this machine, counted from 1."""
        players, count = self.words(self.words(MAP["g_Engine"], 1)[0] + MAP["Engine.gamePlayers"], 2)
        if number > count:
            raise SystemExit(f"there is no player {number}")
        local = self.words(players + (number - 1) * 4, 1)[0]
        controller = self.words(local + MAP["LocalPlayer.actor"], 1)[0]
        pawn = self.field(controller, "Pawn") if controller else 0
        if not pawn:
            raise SystemExit(f"player {number} has no body")
        return controller, pawn

    def field(self, item: int, name: str) -> int:
        """The word a property of an object holds."""
        kind = self.words(item + CLASS, 1)[0]
        while kind:
            field = self.words(kind + MAP["UStruct.children"], 1)[0]
            while field:
                if self.name(self.words(field + NAME, 1)[0]) == name:
                    return self.words(item + self.words(field + MAP["UProperty.offset"], 1)[0], 1)[0]
                field = self.words(field + MAP["UField.next"], 1)[0]
            kind = self.words(kind + MAP["UStruct.super"], 1)[0]
        raise SystemExit(f"there is no property {name}")

    def place(self, actor: int) -> tuple[float, ...]:
        return struct.unpack("<3f", self.read(actor + LOCATION, 12))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("pid", type=int)
    parser.add_argument("place", nargs="*", type=float, metavar="X Y Z [YAW]")
    parser.add_argument("--show", action="append", metavar="WORD", help="list classes with WORD in their name instead")
    parser.add_argument("--player", type=int, default=1, help="which player to put there, 1 or 2")
    parser.add_argument("--commands", action="store_true", help="let the console run commands")
    options = parser.parse_args()
    shown = options.show or SHOWN
    guest = Guest(options.pid)
    if options.commands:
        guest.write(MAP["g_ConsoleSayPrefix"], "    ".encode("utf-16-le"))
        return
    if options.place and len(options.place) not in (3, 4):
        parser.error("a place is X Y Z, with an optional yaw")
    if options.place:
        controller, pawn = guest.player(options.player)
        guest.write(pawn + LOCATION, struct.pack("<3f", *options.place[:3]))
        if len(options.place) == 4:
            guest.write(controller + ROTATION, struct.pack("<3i", 0, int(options.place[3] / 360 * 65536), 0))
        return
    for address, kind, name in guest.objects():
        if kind == "WillowPlayerPawn" or (any(word in kind for word in shown) and "Component" not in kind):
            x, y, z = guest.place(address)
            if (x, y, z) != (0, 0, 0):
                print(f"{address:#010x} {kind} {name}: {x:.0f} {y:.0f} {z:.0f}")


if __name__ == "__main__":
    main()
