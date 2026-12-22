#!/usr/bin/env python3
"""Name PhysXCore's vtable slots from the method names its own code reports.

PhysX 2.8.4 passes "NpActor::setMass" and the like to its write-lock checks and errors. Each vtable a
constructor stores is listed with, per slot, the method names the slot's function references:

    python3 tools/nx_slots.py PhysXCore.dll [--vtable RVA] [--class NpActor]
"""

import argparse
import bisect
import collections
import re
import struct
import subprocess
from pathlib import Path

METHOD = re.compile(rb"\b((?:Np|Nx)?[A-Z][A-Za-z0-9]*::~?[A-Za-z][A-Za-z0-9]*)")


class Image:
    def __init__(self, path: Path):
        self.path = path
        self.data = path.read_bytes()
        pe = struct.unpack_from("<I", self.data, 0x3C)[0]
        count, optional = struct.unpack_from("<H", self.data, pe + 6)[0], struct.unpack_from("<H", self.data, pe + 20)[0]
        self.base = struct.unpack_from("<I", self.data, pe + 24 + 28)[0]
        self.sections = {}
        for i in range(count):
            at = pe + 24 + optional + i * 40
            size, rva, raw_size, raw = struct.unpack_from("<4I", self.data, at + 8)
            self.sections[self.data[at : at + 8].rstrip(b"\0").decode()] = (rva, size, raw, raw_size)

    def section(self, rva: int) -> str | None:
        return next((n for n, (r, s, _, _) in self.sections.items() if r <= rva < r + s), None)

    def offset(self, rva: int) -> int | None:
        for r, s, raw, raw_size in self.sections.values():
            if r <= rva < r + min(s, raw_size):
                return raw + rva - r
        return None

    def word(self, rva: int) -> int:
        at = self.offset(rva)
        return struct.unpack_from("<I", self.data, at)[0] if at is not None else 0

    def text_at(self, rva: int) -> bytes:
        at = self.offset(rva)
        return b"" if at is None else self.data[at : self.data.index(b"\0", at)]


def vtables(image: Image) -> dict[int, list[int]]:
    rva, size, raw, raw_size = image.sections[".text"]
    code = image.data[raw : raw + min(size, raw_size)]

    def function(at: int) -> int | None:
        target = image.word(at) - image.base
        return target if image.section(at) == ".rdata" and rva <= target < rva + size else None

    starts = set()
    for match in re.finditer(rb"\xc7", code):
        for skip in (2, 3):
            at = match.start() + skip
            if at + 4 <= len(code):
                table = struct.unpack_from("<I", code, at)[0] - image.base
                if table > 0 and table % 4 == 0 and function(table) is not None:
                    starts.add(table)
    tables = {}
    for start in starts:
        slots, at = [], start
        while (target := function(at)) is not None and (at == start or at not in starts):
            slots.append(target)
            at += 4
        tables[start] = slots
    return tables


def method_references(image: Image) -> list[tuple[int, str]]:
    """Every instruction that pushes or loads a string starting with a method name."""
    rva, size, raw, raw_size = image.sections[".text"]
    code = image.data[raw : raw + min(size, raw_size)]
    found = []
    # push imm32, mov reg imm32, mov [esp+n] imm32
    for match in re.finditer(rb"[\x68\xb8-\xbf]|\xc7\x44\x24.|\xc7\x04\x24|\xc7\x45.", code, re.S):
        if match.end() + 4 > len(code):
            continue
        target = struct.unpack_from("<I", code, match.end())[0] - image.base
        if target > 0 and image.section(target) in (".rdata", ".data"):
            name = METHOD.match(image.text_at(target))
            if name:
                found.append((rva + match.start(), name[1].decode()))
    return sorted(found)


def function_ends(image: Image, starts: list[int]) -> dict[int, int]:
    """The end of each function: its first run of INT3 padding, or the next known start."""
    rva, size, raw, raw_size = image.sections[".text"]
    ends = {}
    for i, start in enumerate(starts):
        at = image.offset(start)
        limit = image.offset(starts[i + 1]) if i + 1 < len(starts) else raw + raw_size
        padding = image.data.find(b"\xcc\xcc", at, limit)
        ends[start] = start + ((padding if padding != -1 else limit) - at)
    return ends


def arguments(image: Image, start: int, end: int) -> str:
    """The dwords the function pops on return; `?` for one that ends in a jump to another function."""
    code = image.data[image.offset(start) : image.offset(start) + end - start].rstrip(b"\xcc")
    if len(code) >= 3 and code[-3] == 0xC2 and code[-1] == 0:
        return str(code[-2] // 4)
    return "0" if code[-1:] == b"\xc3" else "?"


def shape(image: Image, start: int, end: int) -> str:
    """What a short function does, disassembled, for the slots that report no name."""
    if end - start > 48:
        return f"({end - start} bytes)"
    text = subprocess.run(
        ["objdump", "-d", "-Mintel", "--no-show-raw-insn", f"--start-address={image.base + start:#x}",
         f"--stop-address={image.base + end:#x}", str(image.path)],
        capture_output=True, text=True, check=True).stdout  # fmt: skip
    lines = re.findall(r"^\s*[0-9a-f]+:\s+(.*?)\s*$", text, re.M)
    return "; ".join(re.sub(r"\s+", " ", line) for line in lines)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("image", type=Path)
    parser.add_argument("--vtable", type=lambda v: int(v, 0), action="append", default=[])
    parser.add_argument("--class", dest="owner", action="append", default=[])
    args = parser.parse_args()
    image = Image(args.image)
    tables = vtables(image)
    starts = sorted({f for slots in tables.values() for f in slots})
    ends = function_ends(image, starts)
    references = method_references(image)
    addresses = [a for a, _ in references]

    def names(function: int) -> list[str]:
        low, high = bisect.bisect_left(addresses, function), bisect.bisect_left(addresses, ends[function])
        return list(dict.fromkeys(n for _, n in references[low:high]))

    for start, slots in sorted(tables.items()):
        found = [names(f) for f in slots]
        owners = collections.Counter(n.split("::")[0] for slot in found for n in slot)
        owner = owners.most_common(1)[0][0] if owners else "?"
        detailed = start in args.vtable or owner in args.owner
        if (args.vtable or args.owner) and not detailed:
            continue
        print(f"{start:#x} {owner}: {len(slots)} slots, {sum(bool(n) for n in found)} named")
        if detailed:
            for i, (function, slot) in enumerate(zip(slots, found)):
                popped = arguments(image, function, ends[function])
                print(f"  +{i * 4:#05x} {function:#x} ({popped}) {', '.join(slot) or shape(image, function, ends[function])}")


if __name__ == "__main__":
    main()
