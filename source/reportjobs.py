"""Feed file-local HolyC string #defines into isolated application bodies."""

from functools import cache
from pathlib import Path
import re

from survey import ignore, mask

_TOKENS = re.compile(ignore.pattern + r"|\b\w+\b", ignore.flags)


@cache
def quoted_defines(path):
    unit = Path("T", path).read_bytes().partition(b"\0")[0].decode("latin1")
    if "#define" not in unit:
        return ()
    # Only unconditional local defines preceding the function are included.
    # Preserve original escape sequences and adjacent literal boundaries.
    directives = []
    conditional = 0
    raw = unit.split("\n")
    hidden = mask(unit).split("\n")
    for i, line in enumerate(hidden):
        op = re.match(r"^\s*#\s*(\w+)\s*(\w*)", line)
        if not op:
            continue
        if op[1] in ("if", "ifdef", "ifndef"):
            conditional += 1
        elif op[1] == "endif":
            conditional -= 1
        elif op[1] in ("define", "undef") and op[2]:
            value = None
            if op[1] == "define" and not conditional:
                text = raw[i]
                while text.endswith("\\") and i + 1 < len(raw):
                    i += 1
                    text = text[:-1] + " " + raw[i]
                if m := re.fullmatch(
                    r'\s*#\s*define\s+\w+\s+((?:"(?:\\.|[^"\\])*"\s*)+)(?://.*)?',
                    text,
                ):
                    value = m[1]
            directives.append((i + 1, op[2], value))
    return directives


def adapt(f, s):
    strings = {}
    for line, key, value in quoted_defines(f.path):
        if line >= f.line:
            break
        if value is not None:
            strings[key] = value
        else:
            strings.pop(key, None)
    return _TOKENS.sub(lambda m: strings.get(m[0], m[0]), s) if strings else s
