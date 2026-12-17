"""Read packed HolyC layouts and object-like integer defines from the V5.03 tree.

The rules come from Compiler/PrsStmt.HC (PrsClass), Compiler/PrsVar.HC
(PrsType, PrsArrayDims and PrsVarLst), and Compiler/CInit.HC (precedence).
No host C layouts, runtime memory inspection or source execution are used.
Pointers occupy eight bytes even on the Wasm32 build. Function pointers are
reported as opaque U0* storage. A count of zero denotes either a scalar or
a zero-length array in the public schema. Byte extents distinguish them
internally. Unknown dependencies make the complete record unavailable.
"""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
import re


class Unresolved(ValueError):
    """An expression or declaration outside the supported static subset."""


_IDENTIFIER = r"[a-zA-Z_\x80-\xff][a-zA-Z0-9_\x80-\xff]*"
_TOKEN = re.compile(
    r"""'(?:\\.|[^'\\])*'|"(?:\\.|[^"\\])*"|\$\$|"""
    r"0[xX][0-9A-Fa-f]+|0[bB][01]+|[0-9]+|[a-zA-Z_\x80-\xff][a-zA-Z0-9_\x80-\xff]*|"
    r"<<|>>|>=|<=|==|!=|&&|\|\||\^\^|\S",
    re.ASCII,
)
_HEADER = re.compile(
    r"\b(class|struct|union|enum)\s+("
    + _IDENTIFIER
    + r")(?:\s*:\s*("
    + _IDENTIFIER
    + r"))?\s*\{",
    re.ASCII,
)
_SCALARS = {"Bool": 1, "F64": 8}
for _bits in (0, 8, 16, 32, 64):
    for _prefix in ("I", "U"):
        _SCALARS[_prefix + str(_bits)] = _bits // 8
        _SCALARS[_prefix + str(_bits) + "i"] = _bits // 8

# Precedence is deliberately different from C. Shifts precede multiplication,
# and the bitwise operators precede addition and subtraction.
_PRECEDENCE = {
    op: rank
    for rank, group in enumerate(
        (
            "||",
            "^^",
            "&&",
            "== !=",
            "< <= > >=",
            "+ -",
            "|",
            "^",
            "&",
            "* / %",
            "<< >>",
        ),
        1,
    )
    for op in group.split()
}
_MASK = (1 << 64) - 1


def _uncomment(src):
    """Remove nested comments while preserving character and string literals."""
    start = re.compile(r"""//|/\*|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'""")
    block = re.compile(r"/\*|\*/")
    output = []
    pos = 0
    while m := start.search(src, pos):
        output.append(src[pos : m.start()])
        part = m[0]
        pos = m.end()
        if part == "//":
            pos = src.find("\n", pos)
            if pos < 0:
                return "".join(output)
        elif part == "/*":
            depth = 1
            while depth:
                token = block.search(src, pos)
                if not token:
                    raise Unresolved("unterminated comment")
                depth += 1 if token[0] == "/*" else -1
                pos = token.end()
            output.append(" " + "\n" * src.count("\n", m.start(), pos))
        elif part.startswith('"'):
            # Class field metadata can include commas, braces or source lines.
            output.append('""' + "\n" * part.count("\n"))
        else:
            output.append(part)
    output.append(src[pos:])
    return "".join(output)


def _character(s):
    raw = bytearray()
    i = 1
    while i < len(s) - 1:
        ch = s[i]
        i += 1
        if ch == "\\":
            ch = s[i]
            i += 1
            if ch == "x":
                if not re.fullmatch(r"[0-9a-fA-F]{2}", s[i : i + 2]):
                    raise Unresolved("invalid hex escape")
                raw.append(int(s[i : i + 2], 16))
                i += 2
                continue
            escapes = {
                "n": "\n",
                "r": "\r",
                "t": "\t",
                "0": "\0",
                "'": "'",
                "\\": "\\",
                '"': '"',
            }
            if ch not in escapes:
                raise Unresolved("unknown character escape")
            ch = escapes[ch]
        raw.append(ord(ch))
    if len(raw) > 8:
        raise Unresolved("oversized character constant")
    return int.from_bytes(raw, "little")


def _binary(op, a, b):
    if op == "||":
        return int(bool(a or b))
    if op == "&&":
        return int(bool(a and b))
    if op == "^^":
        return int(bool(a) != bool(b))
    if op == "==":
        return int((a & _MASK) == (b & _MASK))
    if op == "!=":
        return int((a & _MASK) != (b & _MASK))
    unsigned = max(a, b) >= (1 << 63)
    if unsigned:
        a, b = a & _MASK, b & _MASK
    if op == "<":
        return int(a < b)
    if op == "<=":
        return int(a <= b)
    if op == ">":
        return int(a > b)
    if op == ">=":
        return int(a >= b)
    if op == "+":
        n = a + b
    elif op == "-":
        n = a - b
    elif op == "*":
        n = a * b
    elif op == "&":
        n = a & b
    elif op == "|":
        n = a | b
    elif op == "^":
        n = a ^ b
    elif op == "<<":
        n = a << (b & 63)
    elif op == ">>":
        n = a >> (b & 63)
    elif op in ("/", "%"):
        if b == 0:
            raise Unresolved("division by zero")
        q = abs(a) // abs(b)
        if (a < 0) != (b < 0):
            q = -q
        n = q if op == "/" else a - q * b
    else:
        raise Unresolved("unsupported binary operator")
    n &= _MASK
    return n if unsigned or n < 1 << 63 else n - (1 << 64)


class _Cursor:
    def __init__(self, tokens):
        self.items = tokens
        self.pos = 0

    def peek(self, n=0):
        j = self.pos + n
        return self.items[j] if j < len(self.items) else ""

    def take(self):
        if not self.peek():
            raise Unresolved("unexpected end of declaration")
        self.pos += 1
        return self.items[self.pos - 1]

    def eat(self, x):
        if self.peek() != x:
            return False
        self.pos += 1
        return True

    def need(self, x):
        if not self.eat(x):
            raise Unresolved(f"expected {x}, got {self.peek()!r}")

    def name(self):
        n = self.take()
        if not re.fullmatch(_IDENTIFIER, n, re.ASCII):
            raise Unresolved(f"expected name, got {n!r}")
        return n

    def group(self, left, right):
        self.need(left)
        start = self.pos
        depth = 1
        while depth:
            t = self.take()
            depth += (t == left) - (t == right)
        return self.items[start : self.pos - 1]


class _Expression(_Cursor):
    def __init__(self, db, tokens, dollar=None):
        super().__init__(db.expand(tokens))
        self.db = db
        self.dollar = dollar

    def evaluate(self):
        v = self.expr()
        if self.peek():
            raise Unresolved(f"extra token {self.peek()!r}")
        return v

    def expr(self, minimum=1):
        lhs = self.atom()
        while (level := _PRECEDENCE.get(self.peek(), 0)) >= minimum:
            op = self.take()
            rhs = self.expr(level + 1)
            lhs = _binary(op, lhs, rhs)
        return lhs

    def atom(self):
        t = self.take()
        if t == "(":
            n = self.expr()
            self.need(")")
            return n
        if t == "$$" and self.dollar is not None:
            return self.dollar
        if t in ("+", "-", "~", "!"):
            n = self.atom()
            if t == "!":
                return int(not n)
            if t == "~":
                return ~n if n < 1 << 63 else ~n & _MASK
            return -n if t == "-" else n
        if t[0].isdigit():
            n = int(t, 0 if t[:2].lower() in ("0x", "0b") else 10)
            if n > _MASK:
                raise Unresolved("constant exceeds 64 bits")
            return n
        if t.startswith("'"):
            return _character(t)
        if t in ("MaxI64", "MinI64", "MaxU64", "MinU64"):
            self.need("(")
            a = self.expr() & _MASK
            self.need(",")
            b = self.expr() & _MASK
            self.need(")")
            if t[3] == "I":
                if a >= 1 << 63:
                    a -= 1 << 64
                if b >= 1 << 63:
                    b -= 1 << 64
            return max(a, b) if t.startswith("Max") else min(a, b)
        if t in ("ToI64", "Bsf", "Bsr"):
            self.need("(")
            n = self.expr()
            self.need(")")
            if t == "Bsf":
                bits = n & _MASK
                return (bits & -bits).bit_length() - 1
            if t == "Bsr":
                return (n & _MASK).bit_length() - 1
            return n
        if t in ("sizeof", "offset") or self.peek() == ".":
            op = t if t in ("sizeof", "offset") else "offset"
            paren = t in ("sizeof", "offset") and self.eat("(")
            ty = self.name() if t in ("sizeof", "offset") else t
            extent = None
            off = 0
            while self.eat("."):
                name = self.name()
                rec = self.db.record(ty)
                if name not in rec["fields"]:
                    raise Unresolved(f"no {ty}.{name}")
                field = rec["fields"][name]
                extent = self.db.extents[ty, name]
                off += field["offset"]
                ty = field["type"]
            if op == "sizeof":
                while self.eat("*"):
                    ty += "*"
                    extent = None
                value = self.db.size(ty) if extent is None else extent
            else:
                if extent is None:
                    raise Unresolved("offset requires a member")
                value = off
            if paren:
                self.need(")")
            return value
        return self.db.constant(t)


@dataclass
class _Record:
    kind: str
    base: str | None
    body: list
    source: str


class LayoutCatalog:
    def __init__(self):
        self.defs = {}
        self.classes = {}
        self.constants = {}
        self.records = {}
        self.extents = {}
        self.shapes = {}
        self.busy = set()
        self.skipped = {}
        self.conflicts = set()
        self.header_defs = set()
        self.header_classes = set()

    def _define(self, key, expr, header):
        if key in self.header_defs and not header:
            return
        if header:
            self.header_defs.add(key)
        if key in self.defs and self.defs[key] != expr:
            self.conflicts.add(key)
            self.constants.pop(key, None)
        self.defs[key] = expr

    def expand(self, tokens, active=()):
        # HolyC substitutes the lexical stream. Do not parenthesize an
        # object-like define, e.g. A = 1+2 used in A*3 expands to 1+2*3.
        out = []
        for t in tokens:
            if t not in self.defs:
                out.append(t)
                continue
            if t in self.conflicts or t in active or len(active) >= 100:
                raise Unresolved("ambiguous or cyclic macro " + t)
            out.extend(self.expand(self.defs[t], active + (t,)))
            if len(out) > 65536:
                raise Unresolved("macro expansion limit")
        return out

    def constant(self, key):
        if key in self.constants:
            return self.constants[key]
        tag = ("define", key)
        if tag in self.busy or key not in self.defs or key in self.conflicts:
            raise Unresolved("unknown or ambiguous constant " + key)
        self.busy.add(tag)
        try:
            value = _Expression(self, self.defs[key]).evaluate()
            self.constants[key] = value
            return value
        finally:
            self.busy.remove(tag)

    def size(self, ty):
        if ty.endswith("*"):
            return 8
        if ty in _SCALARS:
            return _SCALARS[ty]
        return self.record(ty)["size"]

    def read(self, src, source, header=True):
        text = _uncomment(src).replace("\\\n", " ")
        body = []
        active = True
        stack = []
        for line in text.split("\n"):
            directive = re.match(r"^\s*#(\w+)\s*(.*)$", line)
            if not directive:
                if active:
                    body.append(line)
                continue
            keyword, rest = directive.groups()
            if keyword in ("if", "ifdef", "ifndef", "ifaot", "ifjit"):
                cond = None
                if active and keyword == "if":
                    try:
                        cond = bool(_Expression(self, _TOKEN.findall(rest)).evaluate())
                    except Unresolved:
                        pass
                if active and cond is None:
                    # Reject a containing record rather than silently dropping
                    # conditional members whose presence cannot be computed.
                    body.append("@unresolved;")
                stack.append((active, cond))
                active = active and cond is True
            elif keyword == "else" and stack:
                prev, cond = stack[-1]
                active = prev and cond is False
            elif keyword == "endif" and stack:
                active = stack.pop()[0]
            elif not active:
                continue
            elif keyword == "define":
                match = re.match(r"(" + _IDENTIFIER + r")\s+(.+)", rest)
                if match:
                    self._define(match[1], _TOKEN.findall(match[2]), header)
            elif keyword == "assert":
                # Check class-local offset assertions when resolving that class.
                body.append("@assert (" + rest + ");")
        text = "\n".join(body)
        scan = 0
        while m := _HEADER.search(text, scan):
            level = 1
            scan = m.end()
            for bracket in re.finditer(r"""'(?:\\.|[^'\\])*'|[{}]""", text[scan:]):
                level += (bracket[0] == "{") - (bracket[0] == "}")
                if level == 0:
                    end = scan + bracket.start()
                    break
            else:
                raise Unresolved("unclosed class in " + source)
            kind, name, base = m.groups()
            fields = _TOKEN.findall(text[scan:end])
            scan = end + 1
            if kind == "enum":
                self._enum(fields, header)
                continue
            if name in self.header_classes and not header:
                continue
            if header:
                self.header_classes.add(name)
            defn = _Record(kind, base, fields, source)
            if name in self.classes and self.classes[name] != defn:
                self.classes[name] = None
            else:
                self.classes[name] = defn

    def _enum(self, tokens, header):
        c = _Cursor(tokens)
        prev = None
        while c.peek():
            name = c.name()
            if c.eat("="):
                value = []
                while c.peek() and c.peek() != ",":
                    value.append(c.take())
            else:
                value = [prev, "+", "1"] if prev else ["0"]
            self._define(name, ["(", *value, ")"], header)
            prev = name
            if c.peek():
                c.need(",")

    def record(self, name):
        if name in self.records:
            return self.records[name]
        item = self.classes.get(name)
        tag = ("class", name)
        if not item or tag in self.busy:
            raise Unresolved("unknown or circular class " + name)
        self.busy.add(tag)
        try:
            base = self.record(item.base) if item.base else None
            fields = base["fields"].copy() if base else {}
            if base:
                for k in fields:
                    self.extents[name, k] = self.extents[item.base, k]
            local = {}
            members = list(base["members"]) if base else []
            size = self._fields(
                _Cursor(item.body),
                name,
                item.kind == "union",
                base["size"] if base else 0,
                local, members,
            )
            fields.update(local)
            self.records[name] = {"size": size, "fields": fields, "members": members}
            return self.records[name]
        finally:
            self.busy.remove(tag)

    def _fields(self, c, owner, union, start, fields, ordered):
        end = start
        negative = 0
        while c.peek():
            if c.eat(";"):
                continue
            offset = start if union else end
            if c.eat("@"):
                c.need("assert")
                tokens = c.group("(", ")")
                if not _Expression(self, tokens, offset).evaluate():
                    raise Unresolved("failed ISO assertion " + " ".join(tokens))
                continue
            if c.eat("$$"):
                c.need("=")
                expression = []
                while c.peek() != ";":
                    expression.append(c.take())
                position = _Expression(self, expression, offset).evaluate()
                negative = max(negative, -position)
                if union:
                    start = position
                else:
                    end = position
                continue
            ty = c.name()
            if ty in ("union", "struct", "class"):
                tag = c.name() if c.peek() != "{" else None
                members = c.group("{", "}")
                if (
                    c.peek() in (";", "")
                    or not tag
                    and ty == "union"
                    and c.peek(1) not in (";", "[")
                ):
                    next_end = self._fields(
                        _Cursor(members), owner, ty == "union", offset, fields, ordered
                    )
                    end = max(end, next_end) if union else next_end
                    continue
                nested = tag or f"{owner}__{c.peek()}"
                self.classes[nested] = _Record(ty, None, members, owner)
                ty = nested
            if ty.endswith("i") and ty in _SCALARS:
                ty = ty[:-1]
            while True:
                offset = start if union else end
                field_type = ty
                while c.eat("*"):
                    field_type += "*"
                callback = None
                shape = []
                if c.eat("("):
                    c.need("*")
                    result = field_type
                    field_type = "U0*"
                    while c.eat("*"):
                        field_type += "*"
                    key = c.name()
                    dims = self._dims(c, offset, shape)
                    c.need(")")
                    callback = (result, tuple(c.group("(", ")")))
                else:
                    key = c.name()
                    dims = self._dims(c, offset, shape)
                extent = self.size(field_type) * (1 if dims is None else dims)
                # Preserve every declared slot for positional initialization
                # and structural ABI checks. MemberFind and offset() continue
                # to resolve the first occurrence of a repeated pad name.
                member = {"type": field_type, "offset": offset, "count": dims or 0}
                if callback is not None:
                    member["callback"] = callback
                ordered.append((key, member))
                if key not in fields:
                    fields[key] = member
                    self.extents[owner, key] = extent
                    self.shapes[owner, key] = tuple(shape)
                end = max(end, offset + extent) if union else offset + extent
                # PrsVarLst attaches metadata to CMemberLst. It takes no
                # space in the instance. Permit only the forms used by these
                # sources, leaving unknown tokens to the delimiter check.
                while c.peek() in (
                    "format",
                    "print_str",
                    "output_fun",
                    "dft_val",
                    "percentile",
                ):
                    tag = c.take()
                    if tag in ("format", "print_str"):
                        c.need('""')
                        while c.eat('""'):
                            pass
                    elif tag == "output_fun":
                        c.need("&")
                        c.name()
                    elif tag == "percentile":
                        if not c.take().isdigit():
                            raise Unresolved("expected percentile")
                        if c.eat(".") and not c.take().isdigit():
                            raise Unresolved("expected percentile fraction")
                    else:
                        start = c.pos
                        while c.peek() not in (
                            "",
                            ";",
                            ",",
                            "percentile",
                            "output_fun",
                            "format",
                            "print_str",
                        ):
                            if c.peek() == "(":
                                c.group("(", ")")
                            else:
                                c.take()
                        _Expression(self, c.items[start : c.pos], offset).evaluate()
                if not c.eat(","):
                    break
            if c.peek():
                c.need(";")
        return end + negative

    def _dims(self, c, offset, shape):
        total = None
        while c.peek() == "[":
            expr = c.group("[", "]")
            n = _Expression(self, expr, offset).evaluate() if expr else 0
            if n < 0:
                raise Unresolved("negative array bound")
            shape.append(n)
            total = (1 if total is None else total) * n
        return total

    def collect(self):
        for group, collection, get in (
            ("record", self.classes, self.record),
            ("define", self.defs, self.constant),
        ):
            for key in list(collection):
                try:
                    get(key)
                except Unresolved as ex:
                    self.skipped[group, key] = str(ex)
        return self.records, self.constants


def load_catalog(root=None):
    root = Path(root) if root is not None else Path(__file__).resolve().parent / "T"
    db = LayoutCatalog()
    headers = [
        "Kernel/KernelA.HH",
        "Compiler/CompilerA.HH",
        "Adam/Gr/Gr.HH",
        "Kernel/KernelB.HH",
        "Kernel/KernelC.HH",
        "Compiler/CompilerB.HH",
    ]
    for file in headers:
        db.read((root / file).read_text("latin1"), file)
    for directory in ("Kernel", "Compiler", "Adam"):
        for f in sorted((root / directory).rglob("*.HC")):
            source = f.read_text("latin1")
            if "#define" not in source and not _HEADER.search(source):
                continue
            db.read(source, f.relative_to(root).as_posix(), False)
    return db


def extract_layouts(root=None):
    """Return the resolved class and integer-constant dictionaries."""
    return load_catalog(root).collect()
