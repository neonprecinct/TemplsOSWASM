"""Scan every source unit before lowering. Offsets use raw ISO bytes."""

from pathlib import Path
import re, csv, collections, hashlib
from dataclasses import dataclass


@dataclass
class Fun:
    path: str
    name: str
    line: int
    head: str
    body: str
    kind: str = "HolyC"
    state: str = "pending"
    note: str = ""

    @property
    def key(self):
        return self.path + ":" + str(self.line)


# Skip comments, strings, multi-byte char constants and inline document tokens.
ignore = re.compile(
    r'//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\\n])*\'|\$[A-Za-z][^$\n]*\$',
    re.S,
)


def mask(s):
    s = re.sub(r"\$[A-Z]{2}[^$\n]*\$", lambda m: " " * len(m[0]), s)
    return ignore.sub(lambda m: re.sub("[^\n]", " ", m[0]), s)


def paired(s):
    stack = []
    out = {}
    for m in re.finditer("[{}()]", s):
        c = m[0]
        if c in "({":
            stack.append(m.start())
        elif stack and s[stack[-1]] == ("(" if c == ")" else "{"):
            j = stack.pop()
            out[j] = m.start()
            out[m.start()] = j
    return out


units = {}


def scan():
    for p in sorted(Path("T").rglob("*")):
        if p.suffix not in (".HC", ".HH", ".PRJ"):
            continue
        path = p.relative_to("T").as_posix()
        raw = p.read_bytes().split(b"\0", 1)[0].decode("latin1")
        s = mask(raw)
        pairs = paired(s)
        units[path] = [len(raw), 0, 0]
        for m in re.finditer(
            r"(?m)^[ \t]*(?:(?:public|private|static|argpop|interrupt|_intern|_import|reg|noreg|no_warn)\s+)*(\w+)\s+(\**\s*)([a-zA-Z_\x80-\xff][\w\x80-\xff]*)\s*\(",
            s,
        ):
            if m[3] in ("if", "for", "while", "switch") or m[1] in (
                "CLI",
                "POPFD",
                "PAUSE",
                "PUSHFD",
                "return",
                "else",
                "if",
                "while",
                "do",
                "case",
                "goto",
                "throw",
                "try",
                "catch",
                "for",
                "switch",
                "extern",
                "_extern",
                "_import",
                "import",
                "class",
                "union",
                "lock",
            ):
                continue
            a = m.end() - 1
            if a not in pairs:
                continue
            b = pairs[a] + 1
            j = b + len(s[b:]) - len(s[b:].lstrip())
            if j >= len(s) or s[j] != "{":
                continue
            end = pairs.get(j)
            units[path][1] += 1
            yield Fun(
                path,
                m[3],
                s.count("\n", 0, m.start()) + 1,
                raw[m.start() : b],
                raw[j : (end + 1 if end else j + 1)],
                state="pending" if end else "unbalanced",
            )
        for m in re.finditer(
            r"(?m)^\s*(?:public\s+)?(?:_extern|_intern)\s+(\w+)\s+[\w*]+\s+\**(\w+)\s*\(",
            s,
        ):
            units[path][2] += 1
            yield Fun(
                path,
                m[2],
                s.count("\n", 0, m.start(1)) + 1,
                raw[m.start() : m.end()].strip(),
                "",
                "asm binding",
                "requires port",
                m[1],
            )


def report(items):
    with open("functions.csv", "w", newline="") as out:
        w = csv.writer(out)
        w.writerow(["file", "line", "name", "kind", "status", "detail", "body_sha256"])
        for f in items:
            w.writerow(
                [
                    f.path,
                    f.line,
                    f.name,
                    f.kind,
                    f.state,
                    f.note,
                    (
                        hashlib.sha256(f.body.encode("latin1")).hexdigest()
                        if f.body
                        else ""
                    ),
                ]
            )
    with open("units.csv", "w", newline="") as out:
        w = csv.writer(out)
        w.writerow(["file", "text_bytes", "bodies", "asm_bindings"])
        w.writerows((k, *v) for k, v in units.items())
    print(
        len(units),
        "units",
        len(items),
        "entries",
        collections.Counter(f.state for f in items),
    )


if __name__ == "__main__":
    items = list(scan())
    report(items)
    print(collections.Counter(f.path.split("/")[0] for f in items))
    print([(f.key, f.name) for f in items if f.state == "unbalanced"][:30])
    print([f.name for f in items if f.path == "Kernel/KMain.HC"])
