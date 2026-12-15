"""The game's cooked UE3 packages (`*.upk`, file version 832, licensee 46): names, imports, exports.

A cooked package is stored as one LZO chunk stream (tag 0x9E2A83C1, block size, compressed and
uncompressed totals, then a compressed and uncompressed size per block); `Package` unpacks it and
reads the summary's name, import and export tables. The layout below is the one this build writes,
checked against WillowGame.upk: an export entry has no component map.
"""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
import struct

from bl2 import lzo

PACKAGE_TAG = 0x9E2A83C1


@dataclass(frozen=True)
class Import:
    class_name: str
    name: str
    outer: int


@dataclass(frozen=True)
class Export:
    index: int  # 1-based, as object references name it
    class_ref: int
    outer: int
    name: str
    size: int
    offset: int


def unpack(raw: bytes) -> bytes:
    """The package's bytes, unpacked when the file is one compressed chunk stream."""
    tag, block, _, total = struct.unpack_from("<IIII", raw, 0)
    if tag != PACKAGE_TAG:
        raise ValueError("not a UE3 package")
    version = struct.unpack_from("<I", raw, 4)[0]
    if version != block:  # an uncompressed package has its file version here, not a block size
        return raw
    count = (total + block - 1) // block
    sizes = [struct.unpack_from("<II", raw, 16 + 8 * i) for i in range(count)]
    position = 16 + 8 * count
    out = bytearray()
    for packed, size in sizes:
        out += lzo.decompress(raw[position : position + packed], size)
        position += packed
    if len(out) != total:
        raise ValueError(f"unpacked {len(out)} bytes, the chunk header says {total}")
    return bytes(out)


def _fstring(data: bytes, offset: int) -> tuple[str, int]:
    length = struct.unpack_from("<i", data, offset)[0]
    offset += 4
    if length >= 0:
        return data[offset : offset + length].decode("latin1").rstrip("\0"), offset + length
    return data[offset : offset - 2 * length].decode("utf-16-le").rstrip("\0"), offset - 2 * length


class Package:
    def __init__(self, path: Path) -> None:
        self.path = path
        self.data = unpack(path.read_bytes())
        d = self.data
        _, offset = _fstring(d, 12)  # tag, version, header size, folder name
        _, names, name_offset, exports, export_offset, imports, import_offset = struct.unpack_from(
            "<Iiiiiii", d, offset
        )
        self.names: list[str] = []
        position = name_offset
        for _ in range(names):
            name, position = _fstring(d, position)
            self.names.append(name)
            position += 8  # flags
        self.imports: list[Import] = []
        position = import_offset
        for _ in range(imports):
            _, _, class_name, _, outer, name, _ = struct.unpack_from("<iiiiiii", d, position)
            self.imports.append(Import(self.names[class_name], self.names[name], outer))
            position += 28
        self.exports: list[Export] = []
        position = export_offset
        for index in range(1, exports + 1):
            class_ref, _, outer, name, _, _ = struct.unpack_from("<iiiiii", d, position)
            size, serial = struct.unpack_from("<ii", d, position + 32)
            generations = struct.unpack_from("<i", d, position + 44)[0]
            self.exports.append(Export(index, class_ref, outer, self.names[name], size, serial))
            position += 48 + 4 * generations + 20  # generations, package GUID and flags
        self.name_index = {name: i for i, name in enumerate(self.names)}

    def object_name(self, ref: int) -> str:
        """An object reference (export > 0, import < 0) as `Outer.Name`."""
        if ref > 0:
            export = self.exports[ref - 1]
            return f"{self.object_name(export.outer)}.{export.name}" if export.outer else export.name
        if ref < 0:
            item = self.imports[-ref - 1]
            return f"{self.object_name(item.outer)}.{item.name}" if item.outer else item.name
        return "None"

    def class_name(self, export: Export) -> str:
        return self.object_name(export.class_ref).rsplit(".", 1)[-1] if export.class_ref else "Class"

    def body(self, export: Export) -> bytes:
        return self.data[export.offset : export.offset + export.size]

    def find(self, path: str) -> list[Export]:
        """Exports whose `Outer.Name` path ends with `path`."""
        return [e for e in self.exports if f".{self.object_name(e.index)}".endswith(f".{path}")]

    def const_value(self, export: Export) -> str | None:
        """A `Const` export's value text: the FString that ends its body."""
        body = self.body(export)
        for start in range(len(body) - 5, -1, -1):
            length = struct.unpack_from("<i", body, start)[0]
            if 0 < length < 256 and start + 4 + length == len(body):
                return body[start + 4 : start + 3 + length].decode("latin1")
        return None

    def script_tokens(self, export: Export) -> list[str]:
        """Calls and small int constants in a function body, by token scan (not a disassembler).

        `0x1b` VirtualFunction is followed by an FName, `0x1c` FinalFunction by an object
        reference, `0x2c` IntConstByte by one byte and `0x1d` IntConst by four.
        """
        body = self.body(export)
        tokens = []
        for at in range(len(body) - 1):
            code = body[at]
            if code == 0x1B and at + 9 <= len(body):
                name, number = struct.unpack_from("<ii", body, at + 1)
                if number == 0 and 0 <= name < len(self.names):
                    tokens.append(f"{at:#06x} call {self.names[name]}")
            elif code == 0x1C and at + 5 <= len(body):
                ref = struct.unpack_from("<i", body, at + 1)[0]
                if 0 < ref <= len(self.exports) or 0 < -ref <= len(self.imports):
                    tokens.append(f"{at:#06x} final {self.object_name(ref)}")
            elif code == 0x2C:
                tokens.append(f"{at:#06x} int {body[at + 1]}")
            elif code == 0x1D and at + 5 <= len(body):
                tokens.append(f"{at:#06x} int {struct.unpack_from('<i', body, at + 1)[0]}")
        return tokens
