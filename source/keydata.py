"""Read the three V5.03 keyboard constant arrays. Only data directives are accepted."""

import re
import ast


def key_tables(source, raw, db):
    text = raw.split("asm {", 1)[1].split("\n}", 1)[0]
    labels = list(re.finditer(r"(?m)^([A-Z_]+_KEY_SCAN_DECODE_TABLE)::", text))
    assert len(labels) == 3
    token = re.compile(
        r"""\s*(DU8|[,;]|0|CH_[A-Z_]+|'(?:\\.|[^'\\])'|"(?:\\.|[^"\\])*")"""
    )
    for i, match in enumerate(labels):
        part = text[
            match.end() : labels[i + 1].start() if i + 1 < len(labels) else None
        ].strip()
        pos = 0
        data = bytearray()
        while pos < len(part):
            m = token.match(part, pos)
            if not m:
                raise ValueError(part[pos : pos + 32])
            value = m[1]
            pos = m.end()
            if value in ("DU8", ",", ";"):
                continue
            if value.startswith(("'", '"')):
                value = value.replace("\\`", "`").replace("$$", "$")
                data.extend(ast.literal_eval(value).encode("latin1"))
            else:
                data.append(0 if value == "0" else db.constant(value))
        assert len(data) == 80, (match[1], len(data))
        yield source, match[1], "U8", len(data), bytes(data)
