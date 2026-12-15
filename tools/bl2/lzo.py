"""LZO1X decompression, the codec of the game's cooked packages and its profile.bin."""

from __future__ import annotations


def decompress(src: bytes, size_hint: int = 0) -> bytes:
    """Decompress one LZO1X block (the format of minilzo's lzo1x_decompress)."""
    dst = bytearray()
    ip = 0

    def copy_match(distance: int, count: int) -> None:
        start = len(dst) - distance
        if start < 0:
            raise ValueError("LZO match reaches before the output")
        if distance >= count:
            dst.extend(dst[start : start + count])
        else:
            for k in range(count):
                dst.append(dst[start + k])

    def run_length(t: int, base: int) -> int:
        nonlocal ip
        while src[ip] == 0:
            t += 255
            ip += 1
        t += base + src[ip]
        ip += 1
        return t

    state = "loop"
    t = 0
    if src[0] > 17:
        t = src[0] - 17
        ip = 1
        dst.extend(src[ip : ip + t])
        ip += t
        if t < 4:
            t = src[ip]
            ip += 1
            state = "match"
        else:
            state = "first"
    while True:
        if state == "loop":
            t = src[ip]
            ip += 1
            if t >= 16:
                state = "match"
            else:
                if t == 0:
                    t = run_length(0, 15)
                dst.extend(src[ip : ip + t + 3])
                ip += t + 3
                state = "first"
        if state == "first":
            t = src[ip]
            ip += 1
            if t >= 16:
                state = "match"
            else:
                copy_match(1 + 0x0800 + (t >> 2) + (src[ip] << 2), 3)
                ip += 1
                state = "done"
        if state == "match":
            if t >= 64:
                copy_match(1 + ((t >> 2) & 7) + (src[ip] << 3), (t >> 5) + 1)
                ip += 1
            elif t >= 32:
                t &= 31
                if t == 0:
                    t = run_length(0, 31)
                distance = 1 + ((src[ip] | (src[ip + 1] << 8)) >> 2)
                ip += 2
                copy_match(distance, t + 2)
            elif t >= 16:
                distance = (t & 8) << 11
                t &= 7
                if t == 0:
                    t = run_length(0, 7)
                distance += (src[ip] | (src[ip + 1] << 8)) >> 2
                ip += 2
                if distance == 0:
                    if size_hint and len(dst) != size_hint:
                        raise ValueError(f"LZO block gave {len(dst)} bytes, expected {size_hint}")
                    return bytes(dst)
                copy_match(distance + 0x4000, t + 2)
            else:
                copy_match(1 + (t >> 2) + (src[ip] << 2), 2)
                ip += 1
            state = "done"
        if state == "done":
            t = src[ip - 2] & 3
            if t == 0:
                state = "loop"
                continue
            dst.extend(src[ip : ip + t])
            ip += t
            t = src[ip]
            ip += 1
            state = "match"
