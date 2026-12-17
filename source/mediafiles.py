"""Recompile the mounted V5.03 media utilities with their page data paths."""

import re
import isojobs

ROOT = "Adam/Opt/Boot/"
DISK = ROOT + "DskISORedSea.HC"
MENU = ROOT + "BootMHDIns.HC"


def register(ports, items, source_body):
    def adapt(path, raw, targets):
        found = set()
        for f in items:
            if f.path != path or f.name not in targets:
                continue
            assert raw.count(f.body) == 1 and f.name not in found
            portable = source_body(f)
            assert portable != f.body
            raw = raw.replace(f.body, portable)
            found.add(f.name)
        assert found == targets
        return raw

    def menu(raw):
        # Keep only the four guest file operations. Never load either
        # of the boot stages, even from the current guest directory.
        assert re.findall(r'^#include "(.*)"', raw, re.M) == ["BootMHD", "BootMHD2"]
        lines = raw.splitlines(keepends=True)
        for i, line in enumerate(lines):
            if line.startswith("#include"):
                lines[i] = "\n"
        out = adapt(MENU, "".join(lines), {"BootMHDOldRead", "BootMHDOldWrite", "BootMHDZero", "BootMHDIns"})
        assert not any(op in out for op in ("ATAWriteBlks(", "BMHD_", "BMHD2_", "#include"))
        return out

    def disc(raw):
        # The page can create data images only. The ISO boot-sector
        # writer becomes the same read-side helper used by isoPayload.
        # Preserve all following line numbers in the mounted source.
        begin = raw.index("U0 RedSeaISO9660Stage1(")
        end = raw.index("U0 RedSeaISO9660(")
        assert raw.count("U0 RedSeaISO9660Stage1(") == 1
        f, = (item for item in items if isojobs.extent_source(item))
        extent = f"I64 {isojobs.READER}({isojobs.ARGUMENTS})\n" + source_body(f)
        padding = raw[begin:end].count("\n") - extent.count("\n")
        assert padding > 0
        out = raw[:begin] + extent + "\n" * padding + raw[end:]
        out = adapt(DISK, out, {"RedSeaISO9660", "RedSeaISO"})
        assert not any(op in out for op in ("BDVD_", "RedSeaISO9660Stage1(", "FBlkWrite("))
        return out

    import bootmedia
    bootmedia.register(ports)
    ports[DISK] = disc
    ports[MENU] = menu
