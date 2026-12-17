"""Lower file-scope HolyC integer arrays with constant initializers.

Reuse the layout reader's expanded definitions, packed offsets and HolyC
integer precedence. Skip a declaration on any unresolved operand rather
than substituting zero or running source in the build process.
"""
from collections import Counter
from pathlib import Path
import re

from layouts import _TOKEN, _Expression, _uncomment, load_catalog, Unresolved
from survey import mask


def declarations(raw, db):
    text = mask(raw)
    # Match the first array declarator in an initialized declaration. The
    # expression reader consumes all following comma-separated declarators.
    pattern = r"^(?:public\s+)?([IU](?:8|16|32|64)|Bool)\s+(?=\w+\s*\[[^;\n]*\]\s*=\s*\{)"
    for m in re.finditer(pattern, text, re.M):
        prefix = text[:m.start()]
        if prefix.count("{") != prefix.count("}"):
            continue
        end = text.find(";", m.end())
        if end < 0:
            continue
        ty = m[1]
        width = db.size(ty)
        try:
            tokens = _TOKEN.findall(_uncomment(raw[m.end():end]))
            p = _Expression(db, tokens)
            while p.peek():
                name = p.name()
                p.need("[")
                count = None if p.peek() == "]" else p.expr()
                p.need("]")
                p.need("=")
                p.need("{")
                data = bytearray()
                while p.peek() != "}":
                    value = p.expr() & ((1 << (8 * width)) - 1)
                    data.extend(value.to_bytes(width, "little"))
                    if not p.eat(","):
                        break
                p.need("}")
                if count is None:
                    count = len(data) // width
                if not 0 < len(data) <= count * width <= 65536:
                    break
                yield name, ty, count, bytes(data).ljust(count * width, b"\0")
                if not p.eat(","):
                    break
        except Unresolved:
            continue


def emit(head, refs, ids):
    db = load_catalog()
    found = []
    for directory in ("Kernel", "Compiler", "Adam"):
        for path in sorted(Path("T", directory).rglob("*.HC")):
            source = path.relative_to("T").as_posix()
            if source.startswith(("Compiler/Asm", "Compiler/UAsm", "Compiler/Back",
                                  "Compiler/Templates", "Kernel/BlkDev/DskATA",
                                  "Kernel/BlkDev/DskAHCI", "Kernel/KDbg", "Kernel/KLoad")):
                continue
            raw = path.read_bytes().split(b"\0", 1)[0].decode("latin1")
            if source == "Kernel/SerialDev/Keyboard.HC":
                from keydata import key_tables
                found.extend(key_tables(source, raw, db))
            for decl in declarations(raw, db):
                found.append((source, *decl))
    counts = Counter(row[1] for row in found)
    occupied = {row.split('"')[1] for row in refs}
    # Explicitly provided runtime symbols retain their current ABI.
    for fname in ("stringlibdefs.inc", "program.h", "graphicsfields.h"):
        occupied.update(re.findall(r'"(\w+)"', Path(fname).read_text("latin1")))
    data = bytearray()
    declarations_log = []
    for source, name, ty, count, blob in found:
        if counts[name] != 1 or name in occupied or len(name) >= 48:
            continue
        data += bytes(-len(data) % db.size(ty))
        refs.append(f'{{"{name}",{ids[ty]},{count},world.array_data+{len(data)}}},')
        declarations_log.append(f"// {source}  {ty} {name}[{count}]  +{len(data)}")
        data.extend(blob)
    head.append(f" U8 array_data[{len(data)}];")
    lines = ["static const U8 sourceArrayData[] = {", *declarations_log]
    for i in range(0, len(data), 24):
        lines.append(" " + ",".join(map(str, data[i:i+24])) + ",")
    return lines + ["};"]
