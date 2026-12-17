"""Lower file-scope U8 * literals, preserving embedded NULs and file scope."""

from pathlib import Path
import re
from survey import mask


# Restrict the accepted literals to escape sequences handled below. Expressions,
# directives, binary attachments and link markup need the full statement compiler.
_LITERAL = r'"(?:[^"\\$]|\$\$|\\[0dtrn\x27\x60"\\])*"'
_ITEM = re.compile(r'\*([a-zA-Z_]\w*)\s*=\s*((?:' + _LITERAL + r'\s*)+)([,;])\s*')
_ESC = {"0": 0, "d": 36, "t": 9, "r": 13, "n": 10}


def _bytes(text):
    data = bytearray()
    for token in re.findall(_LITERAL, text):
        source = iter(token[1:-1])
        for ch in source:
            if ch in ("\\", "$"):
                ch = next(source)
                data.append(_ESC.get(ch, ord(ch)))
            else:
                data.append(ord(ch))
    return bytes(data) + b"\0"


def declarations(raw):
    cleaned = mask(raw)
    for m in re.finditer(r"^(?:public\s+)?U8\s+(?=\*\w+\s*=)", cleaned, re.M):
        prefix = cleaned[:m.start()]
        if prefix.count("{") != prefix.count("}"):
            continue
        pos = m.end()
        while item := _ITEM.match(raw, pos):
            blob = _bytes(item[2])
            if len(item[1]) < 48 and len(blob) < 65536:
                yield item[1], blob
            if item[3] == ";":
                break
            pos = item.end()


def emit(head, refs, ids):
    names = {row.split('"')[1] for row in refs}
    data = bytearray()
    starts = []
    for path in sorted(Path("T").rglob("*.HC")):
        source = path.relative_to("T").as_posix()
        raw = path.read_bytes().split(b"\0", 1)[0].decode("latin1")
        if not re.search(r"(?m)^(?:public\s+)?U8\s+\*\w+\s*=", raw):
            continue
        core = source.split("/")[0] in ("Kernel", "Compiler", "Adam")
        for name, blob in declarations(raw):
            if name in names:
                continue
            scope = "NULL" if core else f'"{source}"'
            refs.append(
                f'{{"{name}",{65536+ids["U8"]},0,world.string_ptrs[{len(starts)}],{scope}}},'
            )
            starts.append(str(len(data)))
            data.extend(blob)
            if core:
                names.add(name)
    head.append(f" U8 string_data[{len(data)}],string_ptrs[{len(starts)}][8];")
    lines = ["static const U32 stringOffsets[]={" + ",".join(starts) + "};",
             "static const U8 sourceStrings[]={"]
    for i in range(0, len(data), 24):
        lines.append(" " + ",".join(map(str, data[i:i+24])) + ",")
    return lines + ["};"]
