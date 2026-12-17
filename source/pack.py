# Plain files in 512-byte clusters and 64-byte RedSea directory records.
import struct
import hashlib

iso = Path("TempleOS.ISO").read_bytes()
if (
    hashlib.sha256(iso).hexdigest()
    != "5d0fc944e5d89c155c0fc17c148646715bc1db6fa5750c0b913772cfec19ba26"
):
    raise ValueError("ISO hash mismatch")
dates = {}


def times(path, l, n):
    dates[path] = struct.unpack_from("<Q", iso, 512 * l + 56)[0]
    for j in range(512 * l + 128, 512 * l + n, 64):
        flags, name, sector, size, date = struct.unpack_from("<H38sQQQ", iso, j)
        if not name[0]:
            continue
        p = path / name.split(b"\0")[0].decode()
        if flags & 16:
            times(p, sector, size)
        else:
            dates[p.with_suffix("") if p.suffix == ".Z" else p] = date


times(Path("T"), 98, 1536)


# A non-bootable writable RedSea drive. No executable boot sector.
sectors = 131072
bitmap = (sectors + 4095) // 4096
volume = bytearray(512 * (1 + bitmap))
manifest = []


def pack(path, parent):
    start = len(volume) // 512
    if path.is_file():
        data = path.read_bytes()
        volume.extend(data)
        volume.extend(bytes(-len(data) % 512))
        manifest.append(
            (path.as_posix()[1:], start, len(data), hashlib.sha256(data).hexdigest())
        )
        return start, len(data)
    entries = sorted(path.iterdir())
    size = 512 * ((len(entries) + 3 + 7) // 8 + 8)
    volume.extend(bytes(size))

    def record(i, name, attr, clus, n):
        if len(name.encode()) > 37:
            raise ValueError(name)
        struct.pack_into(
            "<H38sQQQ",
            volume,
            start * 512 + i * 64,
            attr | 0x800,
            name.encode(),
            clus,
            n,
            dates.get(path / name, dates.get(path, 0)),
        )

    record(0, ".", 16, start, size)
    record(1, "..", 16, parent, 0)
    for i, p in enumerate(entries, 2):
        record(i, p.name, 16 if p.is_dir() else 0, *pack(p, start))
    return start, size


root, _ = pack(Path("T"), 1 + bitmap)
struct.pack_into("<3xB4xQQQQQ", volume, 0, 0x88, 0, sectors, root, bitmap, 0x503201712)
struct.pack_into("<H", volume, 510, 0xAA55)
assert len(volume) < sectors * 512
for b in range(len(volume) // 512 - bitmap):
    volume[512 + b // 8] |= 1 << (b % 8)
save("volumesize", f"#define SC_VOLUME_BYTES {len(volume)}\n")
import csv

with open("volume.csv", "w", newline="") as f:
    csv.writer(f).writerow(["path", "cluster", "size", "sha256"])
    csv.writer(f).writerows(manifest)
