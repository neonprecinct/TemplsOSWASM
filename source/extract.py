from pathlib import Path
import hashlib, struct

iso = Path("TempleOS.ISO").read_bytes()
if (
    len(iso) != 17350656
    or hashlib.sha256(iso).hexdigest()
    != "5d0fc944e5d89c155c0fc17c148646715bc1db6fa5750c0b913772cfec19ba26"
):
    raise ValueError("Wrong ISO")


def expand(d):
    size, n, k = struct.unpack_from("<QQB", d)
    if k == 1:
        return d[17:]
    base = 128 if k == 2 else 256
    t = [bytes([i]) for i in range(base)] + [None] * (4096 - base)
    refs = [0] * 4096
    parent = [0] * 4096
    idx = base
    w = base.bit_length()

    def reserve():
        nonlocal idx, w
        if w < 12:
            slot = idx
            idx += 1
            if idx == 1 << w:
                w += 1
            return slot
        while True:
            idx += 1
            if idx == 4096:
                idx = base
            if not refs[idx]:
                break
        refs[parent[idx]] -= 1
        return idx

    slot = reserve()
    out = bytearray()
    p = 136
    last = None
    while len(out) < n:
        assert p + w <= size * 8
        i = int.from_bytes(d[p // 8 : p // 8 + 3], "little") >> (p % 8) & ((1 << w) - 1)
        p += w
        s = t[last] + t[last][:1] if i == slot else t[i]
        if last != None:
            t[slot] = t[last] + s[:1]
            refs[last] += 1
            parent[slot] = last
            slot = nxt
        nxt = reserve()
        last = i
        out += s
    assert len(out) == n
    return out


def walk(path, b, n):
    path.mkdir(exist_ok=True)
    for j in range(b * 512 + 128, b * 512 + n, 64):
        flags, name, l, m = struct.unpack_from("<H38sQQ", iso, j)
        if not name[0]:
            continue
        f = path / name.split(b"\0")[0].decode()
        if flags & 16:
            walk(f, l, m)
        else:
            d = iso[l * 512 : l * 512 + m]
            if f.suffix == ".Z":
                d = expand(d)
                f = f.with_suffix("")
            f.write_bytes(d)


walk(Path("T"), 98, 1536)
