"""Build the packed data section for independent V5.03 applications.

Clock arithmetic and the current text font bind on first use in guest code.
Other declarations require constant data. An unresolved initializer never
becomes a zero initializer. Each included predecessor contributes one shared
object, while unrelated files and function statics keep separate storage.
"""

from dataclasses import dataclass
from pathlib import Path
from math import prod
import re, struct, operator, math

import applocal
import singlecpu
import paintunits
from globalstrings import _bytes, _LITERAL
from layouts import (
    _binary,
    _PRECEDENCE,
    _TOKEN,
    _IDENTIFIER,
    _Expression,
    LayoutCatalog,
    Unresolved,
)
from survey import mask, paired, ignore


def draw_join(f, body, source):
    """Keep synchronous CPU-zero drawing callbacks callable by WinMgr.

    The interactive compiler can see draw_it assignments in a whole file.
    The AOT compiler receives individual procedures. Prove the same narrow
    case here before splitting: a void two-parameter paint callback that
    is never called directly and joins JobQue via a single flag. JobQue
    dispatches synchronously. If the flag did not clear, return the frame
    to WinMgr as the prompt compiler does in drawLockYield.
    """
    if "Yield" not in body or "JobQue" not in body or not re.fullmatch(
        r"\s*U0\s+" + re.escape(f.name) +
        r"\s*\(\s*CTask\s*\*\s*\w+\s*,\s*CDC\s*\*\s*\w+\s*\)\s*", f.head
    ):
        return body
    unit = mask(source)
    uses = list(re.finditer(r"\b" + re.escape(f.name) + r"\b", unit))
    if len(uses) < 2 or not re.search(r"\bU0\s+$", unit[:uses[0].start()]) or any(
        not re.search(r"->\s*draw_it\s*=\s*&\s*$", unit[:use.start()])
        for use in uses[1:]
    ):
        return body
    code = mask(body)
    wait = re.search(r"\bwhile\s*\(\s*(\w+)\s*\)\s*Yield\s*;", code)
    if not wait or len(re.findall(r"\bYield\b", code)) != 1 or not re.search(
        r"\bJobQue\s*\(\s*&\w+\s*,[^;]+\)\s*;\s*$", code[:wait.start()]
    ):
        return body
    return body[:wait.start()] + f"if ({wait[1]}) return;" + body[wait.end():]


def split(text):
    """Comma list outside quotes, subscripts, calls and aggregates."""
    depth = start = 0
    for m in re.finditer(r"[(),{}\[\]]", mask(text)):
        op = m[0]
        if op == "," and not depth:
            yield text[start : m.start()].strip()
            start = m.end()
        elif op != ",":
            depth += 1 if op in "([{" else -1
    if text[start:].strip():
        yield text[start:].strip()


def clean(text):
    # Presentation-only DolDoc styles around an initializer are invisible
    # to HolyC. Keep literal text (including $$ escapes) and attachments intact.
    return ignore.sub(
        lambda m: " " if m[0].startswith("/") or re.fullmatch(
            r"\$(?:FG|BG|HL)(?:,\d+)?\$", m[0]
        ) else m[0], text
    )


def declarations(text, types, static=False):
    hidden = mask(text)
    pairs = paired(hidden)
    pattern = (
        r"(?m)^[ \t]*(?:static\s+"
        if static
        else r"(?m)^[ \t]*(?:(?:static|public|private)\s+)?(?:"
    )
    pattern += r"(" + _IDENTIFIER + r")\s+)"
    for m in re.finditer(pattern, hidden):
        before = hidden[: m.start()]
        if before.count("(") != before.count(")"):
            continue  # multiline parameter list
        if before.count("{") - before.count("}") != int(static):
            continue
        ty, start = m[1], m.end()
        # class Item { ... } list[N], *head;
        if ty in ("class", "struct", "union") and not static:
            rec = re.match(r"(\w+)(?:\s*:\s*\w+)?\s*\{", hidden[start:])
            if not rec or start + rec.end() - 1 not in pairs:
                continue
            ty = rec[1]
            start = pairs[start + rec.end() - 1] + 1
        end = hidden.find(";", start)
        if (
            ty not in types
            or end < 0
            or not re.match(
                r"\s*\**\s*" + _IDENTIFIER + r"\s*(?=[\[=,;])", hidden[start:]
            )
        ):
            continue
        yield m.start(), end + 1, ty, list(split(clean(text[start:end])))


def attachments(path):
    data = Path("T", path).read_bytes().partition(b"\0")[2]
    result = {}
    while data:
        if len(data) < 16:
            return {}
        key, n, flags = struct.unpack_from("<QII", data)
        if not key or key in result or not 0 < n <= len(data) - 16:
            return {}
        result[key] = data[16 : 16 + n]
        data = data[16 + n :]
    return result


def replace_ib(text, images):
    def subst(m):
        size = re.fullmatch(r'\$IS,"[^"]*",BI=(\d+)\$', m[0])
        if size and int(size[1]) in images:
            return str(len(images[int(size[1])]))
        key = re.fullmatch(r'\$IB,"[^"]*",BI=(\d+)\$', m[0])
        if not key or int(key[1]) not in images:
            return m[0]
        return "__binary_" + str(int(key[1]))

    return ignore.sub(subst, text)


@dataclass
class Object:
    name: str
    ty: str
    stars: int
    dims: list
    size: int
    initial: bytes
    pointers: list
    owner: int = 0
    late: tuple = ()
    viewport: tuple = ()


_DECIMAL = r"(?:\d+\.\d*|\.\d+)(?:[eE][-+]?\d+)?"
_NUMBER = re.compile(_DECIMAL + "|" + _TOKEN.pattern, re.ASCII)


class RealExpression(_Expression):
    """Only literal arithmetic. Keep integer division until an F64 operand."""

    def atom(self):
        token = self.peek()
        if re.fullmatch(_DECIMAL, token):
            return float(self.take())
        if token == "\xe3":  # TempleOS glyph for pi
            self.take()
            return math.pi
        if token in ("Sin", "Cos", "ToI64"):
            self.take()
            self.need("(")
            n = self.expr()
            self.need(")")
            return {"Sin": math.sin, "Cos": math.cos, "ToI64": int}[token](n)
        if token in ("+", "-"):
            self.take()
            n = self.atom()
            return n if token == "+" else -n
        return super().atom()

    def expr(self, minimum=1):
        left = self.atom()
        while (level := _PRECEDENCE.get(self.peek(), 0)) >= minimum:
            op = self.take()
            right = self.expr(level + 1)
            if isinstance(left, int) and isinstance(right, int):
                left = _binary(op, left, right)
            else:
                fn = {
                    "+": operator.add,
                    "-": operator.sub,
                    "*": operator.mul,
                    "/": operator.truediv,
                }.get(op)
                if not fn or op == "/" and right == 0:
                    raise Unresolved("F64 operation")
                left = fn(left, right)
        return left


class Unit(LayoutCatalog):
    def __init__(self, layouts, constants, extra, images):
        super().__init__()
        records, values = extra
        self.records = {**layouts, **records}
        self.constants = {
            **constants,
            **values,
            "NULL": 0,
            "TRUE": 1,
            "FALSE": 0,
            "mp_cnt": 1,
        }
        self.images = images
        # Direct grid axes have the same live pitch as aliases such
        # as (TEXT_COLS*2). Both axes are still required by parse().
        self.grid = {"TEXT_ROWS": ("ROWS",1), "TEXT_COLS": ("COLS",1)}

    def integer(self, value):
        return _Expression(self, _TOKEN.findall(value)).evaluate()

    def initializer(self, ty, stars, dims, value, late=None, dest=''):
        width = self.size(ty + stars)
        literal = ty in ("U8", "I8") and re.fullmatch(
            r"(?:" + _LITERAL + r"\s*)+", value
        )
        if literal and not stars and len(dims) == 1:
            data = _bytes(value)
            if not dims[0]:
                dims[0] = len(data)
            if len(data) == dims[0] + 1:
                data = data[:-1]
            return data, []
        if value.startswith("{") and value.endswith("}"):
            items = list(split(value[1:-1]))
            if dims:
                if not dims[0]:
                    dims[0] = len(items)
                step = width * prod(dims[1:])
                if len(items) > dims[0] or len(items) * step > 2**21:
                    raise Unresolved("array bounds")
                fields = [(step * i, ty, stars, dims[1:], f"{dest}[{i}]")
                          for i in range(len(items))]
                size = step * len(items)
            elif not stars and ty in self.records:
                fields = []
                end = 0
                for member, f in self.records[ty]["fields"].items():
                    ft = f["type"].replace(" ", "")
                    offset = f["offset"]
                    if offset < end:
                        raise Unresolved("overlapping fields")
                    end = offset + self.size(ft) * (f["count"] or 1)
                    fields.append(
                        (
                            offset,
                            ft.rstrip("*"),
                            "*" * ft.count("*"),
                            [f["count"]] if f["count"] else [],
                            dest + "." + member,
                        )
                    )
                if len(items) > len(fields) or end > width:
                    raise Unresolved("record bounds")
                size = width
            else:
                raise Unresolved("aggregate type")
            result, pointers = bytearray(size), []
            for item, (offset, target, ptr, shape, child) in zip(items, fields):
                blob, links = self.initializer(target, ptr, shape, item, late, child)
                if len(blob) > self.size(target + ptr) * prod(shape):
                    raise Unresolved("excess initializer")
                result[offset : offset + len(blob)] = blob
                pointers.extend((offset + j, x) for j, x in links)
            return bytes(result), pointers
        if dims or width > 8:
            raise Unresolved("expected aggregate")
        if stars == "*" and literal:
            return bytes(8), [(0, _bytes(value))]
        if stars == "*" and value in self.images:
            return bytes(8), [(0, value)]
        # Compile the original expression as a typed HolyC store at the
        # packed destination. Never evaluate the caller's clock at build time.
        if late is not None and (
            (ty == "U8" and stars == "*" and value == "text.font")
            or (not stars and re.fullmatch(r"[IU](8|16|32|64)|F64", ty)
                and re.search(r"\btS\b", value)
                and re.fullmatch(r"[\s\d.()+*/%\-]+", re.sub(r"\btS\b", "1", value)))
        ):
            late.append(f"{dest}={value};")
            return bytes(width), []
        if not stars and ty == "F64":
            number = RealExpression(self, _NUMBER.findall(value)).evaluate()
            return struct.pack("<d", number), []
        if not stars and ty == "I64" and getattr(self, "ordered_constants", False):
            number = int(RealExpression(self, _NUMBER.findall(value)).evaluate())
        else:
            number = self.integer(value)
        if stars and number:
            raise Unresolved("non-null address")
        return (number % (1 << width * 8)).to_bytes(width, "little"), []

    def parse(self, ty, decl, owner=0):
        m = re.fullmatch(
            r"(\**)\s*(" + _IDENTIFIER + r")\s*((?:\[[^]]*\]\s*)*)(?:=\s*(.+))?",
            decl,
            re.S,
        )
        if not m or len(m[2]) >= 48:
            raise Unresolved("declarator")
        stars, name, brackets, value = m.groups()
        width = self.size(ty + stars)
        axes = [d.strip() for d in re.findall(r"\[([^]]*)\]", brackets)]
        grid = [self.grid.get(d) for d in axes]
        viewport = ()
        if (len(grid) == 2 and all(grid) and not value
                and [g[0] for g in grid] == ["ROWS", "COLS"]):
            # Reserve for the maximum 4096 by 4096 canvas. Subscripts
            # use the live logical bounds and row pitch in lvalue.h.
            viewport = tuple(g[1] for g in grid)
            dims = [512 * scale for scale in viewport]
        else:
            dims = [self.integer(d) if d else 0 for d in axes]
        if not width or len(dims) > 8 or any(d <= 0 for d in dims[1:]):
            raise Unresolved("shape")
        late = []
        data, pointers = (
            self.initializer(ty, stars, dims, value, late, name) if value else (b"", [])
        )
        size = prod(dims) * width
        # Large zero-initialized tables need only address space. Keep the
        # payload bound for initialized data and a separate linear memory
        # bound for maps with a million packed entries.
        limit = 2**21 if value else 2**25
        if not 0 < size <= limit or len(data) > size:
            raise Unresolved("object size")
        return Object(name, ty, len(stars), dims, size, data, pointers, owner,
                      tuple(late), viewport)


def first_use(records, unit, objects, owner=0):
    actions = "".join(stmt for obj in objects for stmt in obj.late)
    if not actions:
        return ""
    # Static declarations use per-procedure storage. File initializers
    # share a guard across all exported procedures in their own scope.
    guard = "__init_" + (objects[0].name if owner else "globals")
    if (guard, owner) in records:
        raise ValueError("initializer guard conflict: " + guard)
    records[guard, owner] = unit.parse("Bool", guard, owner)
    return f"if(!{guard}){{{actions}{guard}=TRUE;}}"


def registry_defaults(text):
    """Expose scalar types and defaults only for an executed matching branch.

    The interpreter-free build reads declarations. The live include continues
    to run RegExe, resolving the current RedSea branch through ExeDoc.
    """
    # HolyC concatenates adjacent string literals. A branch may seed
    # several declarations. Accept the complete branch or none of it.
    pattern = (
        r"(?m)^RegDft\(\s*("
        + _LITERAL
        + r")\s*,\s*((?:"
        + _LITERAL
        # RegistryDemo installs a child branch between the default
        # value and its execution. Cross only other literal defaults.
        + r"\s*)+)\);(?=(?:\s*RegDft\(\s*(?!\1)" + _LITERAL
        + r"\s*,\s*(?:" + _LITERAL + r"\s*)+\);)*\s*RegExe\(\s*\1\s*\);)"
    )
    number = r"[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)"
    item = r"[A-Za-z_]\w*\s*=\s*" + number
    scalar = re.compile(
        r"\s*(?:[IU](?:8|16|32|64)|F64|Bool)\s+" + item + r"(?:\s*,\s*" + item + r")*;\s*"
    )
    visible = mask(text)
    for pair in re.finditer(pattern, text):
        if not visible.startswith("RegDft", pair.start()):
            continue
        before = visible[: pair.start()]
        if before.count("{") != before.count("}"):
            continue
        declaration = _bytes(pair[2])[:-1].decode("latin1")
        parts = []
        at = 0
        while match := scalar.match(declaration, at):
            parts.append(match[0])
            at = match.end()
        if at == len(declaration):
            yield from parts


# Verified loader dependencies whose initial RegDft/RegExe preamble
# must still run at include time. Edited files go through the prompt lexer.
DRAW_LIBRARIES = ("Apps/Titanium/Titanium.HC",)


def checked_mesh_frames(blobs):
    """Repair only the private linked copy of the damaged last V5.03 frame.

    Titanium BI=9 ends in 28 38. That makes the final triangle index
    exceed the vertex count and removes the sprite's zero terminator.
    Its two neighbours have identical face lists apart from that tail.
    The mounted bytes, including those used by prelinkedUnit, stay intact.
    """
    from hashlib import sha256
    p = blobs[9]
    assert sha256(p).hexdigest() == "5b8b1d04c57d7ce431c46992b629240ce536069628c327dac484eedae0c62ae8"
    assert struct.unpack_from("<BII", p) == (24, 112, 168)
    edges = 9 + 112 * 12
    assert len(p) == edges + 168 * 16 + 1 and p[-2:] == b"\x28\x38"
    assert blobs[7][edges:] == blobs[8][edges:] == p[edges:-2] + b"\0\0"
    blobs[9] = p[:-2] + blobs[8][-2:]


def registry_library(out, scopes, quote):
    paintunits.library(out, scopes, quote)
    for file in DRAW_LIBRARIES:
        path = Path(file)
        loader = path.with_name("Load.HC")
        data = Path("T", path).read_bytes().decode("latin1")
        assert f'#include "{path.stem}"' in Path("T", loader).read_text("latin1")
        startup = data[:data.index("#define")]
        decls = list(registry_defaults(startup))
        assert decls and startup.count("RegExe(") == len(decls)
        for decl in decls:
            for name in re.findall(r"(\w+)\s*=", decl):
                startup += f"__reg_{scopes[file]}_{name}={name};\n"
        fields = (f"T:/{loader}", f"T:/{loader}.Z", f"T:/{file}", f"T:/{file}.Z", data, startup)
        out.write("{" + ",".join(map(quote, fields)) + f",{len(data)},{scopes[file]},0}},\n")


def generated_defines(text, unit):
    """Fold only immediately invoked, pure DefinePrint sequences.

    Reject the entire preamble for input, mutation or an unrecognized
    expression. Never pick a value for a prompt-dependent dimension.
    """
    pattern = r"(?ms)^U0\s+(\w+)\(\)\s*\{([^{}]*)\}\s*\1\s*;"
    for p in re.finditer(pattern, text):
        statements = list(split_statements(p[2]))
        if not statements or not mask(text).startswith("U0", p.start()):
            continue
        values = {}
        try:
            for name, fmt, expr in statements:
                val = RealExpression(unit, _NUMBER.findall(expr)).evaluate()
                if fmt == "%d":
                    if not isinstance(val, int):
                        raise Unresolved("expected integer")
                    values[name] = str(val)
                else:
                    precision = int(fmt.split(".")[1][:-1])
                    if precision > 15:
                        raise Unresolved("precision")
                    values[name] = format(val, f".{precision}f")
        except (Unresolved, ArithmeticError, ValueError, TypeError):
            continue
        return values
    return {}


def split_statements(body):
    rows = []
    for line in clean(body).split(";"):
        if not line.strip():
            continue
        match = re.fullmatch(
            r'\s*DefinePrint\("(\w+)",\s*"(%d|%\d*\.\d+f)",\s*([^;]+)\)\s*', line, re.S
        )
        if not match:
            return []
        rows.append(match.groups())
    return rows


def expand_numbers(text, defs):
    if not defs:
        return text
    # Lexical replacements only. Strings, comments and field names retain
    # their original spelling and literal pool positions.
    bare = mask(text)
    changes = [
        m
        for m in re.finditer(_IDENTIFIER, bare)
        if m[0] in defs and not bare[: m.start()].rstrip().endswith((".", "->"))
    ]
    for m in reversed(changes):
        text = text[: m.start()] + defs[m[0]] + text[m.end() :]
    return text


# TreeCheckers computes five integer definitions from the size prompt.
# The interactive compiler freezes them after InitDefines. In AOT code
# retain that exact sequence in file-private storage, including the
# expressions for the two margins. No board size is chosen at build time.
BOARD = "Demo/Games/TreeCheckers.HC"
BOARD_KEYS = ("UNITS_NUM","CIRCLE_RAD","MOVE_CIRCLES","BORDER_X","BORDER_Y")
BOARD_VARS = {key:"board_"+key for key in BOARD_KEYS}


def board_globals(src):
    decl = "} u[UNITS_NUM];"
    assert src.count(decl)==1
    return src.replace(decl,"} *u;") + "\nI64 " + ",".join(BOARD_VARS.values()) + ";\n"


def board_release(text):
    # A button-up after Restart, after Game Over, or when the initial
    # press was outside the board has no selected piece. Match both
    # compilation paths without consuming a turn or entering UnitMove.
    case = "case MSG_MS_L_UP:"
    assert text.count(case) == 1
    return text.replace(case, case + " if(!tmpu)break;")


def board_body(name, text):
    if name=="InitDefines":
        for key,cell in BOARD_VARS.items():
            call = 'DefinePrint("'+key+'","%d",'
            assert text.count(call)==1
            text = text.replace(call,call+cell+'=')
        return text
    if name=="TreeCheckers":
        # The source invokes InitDefines at file scope, before the main
        # function. A direct call to the AOT entry has no top-level code.
        text=text.replace("  SettingsPush;", "  InitDefines;\n  SettingsPush;")
    if name=="Init":
        # The primary allocation is made after the choice. Its lifetime
        # ends on either Exit or Restart, before the next allocation.
        text=text.replace("  map_dc=DrawHexMap", """  if(!UNITS_NUM || u)throw('Board');
  u=CAlloc(UNITS_NUM*sizeof(Unit));
  if(!u)throw('Board');
  map_dc=DrawHexMap""")
    if name=="CleanUp":
        text=text.replace("DCDel(map_dc);","DCDel(map_dc);map_dc=NULL;Free(u);u=NULL;")
    if name=="TreeCheckers":
        text=board_release(text)
    return expand_numbers(text,BOARD_VARS)


class Section:
    def __init__(self, items, layouts, constants, extra, scope_types, scopes):
        self.types = scope_types
        self.scopes = scopes
        self.sources = applocal._sources(Path("T"))
        self.deps = dict(applocal._contexts(self.sources))
        self.records = {file: {} for file in self.sources}
        self.bodies = {}
        self.numbers = {}
        self.beats = []
        self.initializers = {}
        units = {}
        self.files = files = {f.path for f in items if f.path in self.sources}
        needed = files | {dep for path in files for dep in self.deps[path]}
        for path in sorted(needed):
            records = self.records[path]
            src = singlecpu.globals_for(path, self.sources[path])
            if path == BOARD:
                src = board_globals(src)
            blobs = attachments(path) if "$IB," in src or "$IS," in src else {}
            if path in DRAW_LIBRARIES:
                checked_mesh_frames(blobs)
            src = replace_ib(src, blobs)
            used = set(re.findall(r"__binary_\d+", src))
            images = {
                "__binary_" + str(k): v
                for k, v in blobs.items()
                if "__binary_" + str(k) in used
            }
            unit = units[path] = Unit(layouts, constants, extra[path], images)
            numbers = {}
            for dep in (*self.deps[path], path):
                body = self.sources[dep]
                for name, literal in re.findall(
                    r"(?m)^#define[ \t]+(\w+)[ \t]+([-+]?"
                    + _DECIMAL
                    + r")[ \t]*(?://[^\n]*)?$",
                    body,
                ):
                    numbers[name] = literal
                numbers.update(generated_defines(body, unit))
            # Retain expressions involving locals as lexical substitutions
            # in code only. The initializer pass cannot fold those locals.
            expressions = {}
            for name, expr in re.findall(
                r"(?m)^#define[ \t]+("
                + _IDENTIFIER
                + r")[ \t]+([^/\n]*(?:/(?!/)[^/\n]*)*)",
                src,
            ):
                expr = expr.strip()
                axis = re.fullmatch(r"\(\s*TEXT_(ROWS|COLS)\s*\*\s*([1-8])\s*\)", expr)
                if axis:
                    unit.grid[name] = (axis[1], int(axis[2]))
                    expressions[name] = expr
                    continue
                # Keep nested text-grid dimensions live for the window.
                if (re.fullmatch(r"\([\w\s()*+<>-]+\)",expr)
                        and re.search(r"\bTEXT_(ROWS|COLS)\b",expr)
                        and not re.search(r"\b"+re.escape(name)+r"\b",expr)):
                    expressions[name] = expr
                    continue
                if (
                    re.fullmatch(r"[ \t\w\x80-\xff.+*/()\-]+", expr)
                    and ("\xe3" in expr or re.search(r"\d\.\d", expr))
                    and "(" in expr
                    and expr.count("(") == expr.count(")")
                    and not re.search(r"\w\s*\(", expr)
                    and not re.search(r"\b" + re.escape(name) + r"\b", expr)
                ):
                    expressions[name] = expr
            self.numbers[path] = {**numbers, **expressions}
            for name, literal in numbers.items():
                unit._define(name, _NUMBER.findall(literal), False)
            for decl in registry_defaults(src):
                src += "\n" + decl
            for name, data in images.items():
                records[name, 0] = Object(
                    name, "U8", 0, [len(data)], len(data), data, []
                )
            computed = path == singlecpu.RADIX or bool(generated_defines(src, unit))
            unit.ordered_constants = computed
            for _, _, ty, ds in declarations(src, scope_types[path]):
                for decl in ds:
                    try:
                        # Beat is a live time source. Evaluate it on first
                        # access to this scope, never at package build time.
                        match = (
                            re.fullmatch(r"(\w+)\s*=\s*Beat", decl)
                            if ty == "F64"
                            else None
                        )
                        obj = unit.parse(ty, match[1] if match else decl)
                        if match:
                            self.beats.append((path, (obj.name, 0)))
                        records[obj.name, 0] = obj
                        # Within an ordered preamble only, subsequent array
                        # extents can use earlier explicitly initialized cells.
                        if (
                            computed
                            and obj.initial
                            and not obj.dims
                            and not obj.stars
                            and ty == "I64"
                        ):
                            unit.constants[obj.name] = int.from_bytes(
                                obj.initial, "little", signed=True
                            )
                    except Unresolved:
                        pass
            self.initializers[path] = first_use(records, unit, list(records.values()))
        for i, f in enumerate(items):
            if f.path in units:
                self.bodies[f.key] = (i + 1, f.path, units[f.path])
        # Preserve the same predecessor order for symbols as for data.
        links = [
            f"{{{scopes[file]},{scopes[dep]}}},"
            for file in sorted(files)
            for dep in self.deps[file]
            if dep in files
        ]
        # A shared header may declare a procedure whose body comes later
        # in the same include sequence. Export only that name backwards,
        # never the later unit's other symbols or data. Match the complete
        # prototype conservatively (including argument names).
        def signature(text):
            return re.sub(r"\s+", "", text)
        heads = {}
        for f in items:
            if f.path in files and re.fullmatch(r"[a-zA-Z_]\w*", f.name):
                heads.setdefault(signature(f.head), []).append(f)
        prototypes = {
            path: {signature(m[1]) for m in re.finditer(
                r"(?m)^\s*extern[ \t]+([^;{}]+\))\s*;", mask(self.sources[path])
            )}
            for path in needed
        }
        for file in sorted(files):
            context = {*self.deps[file], file}
            for head in sorted(set().union(*(prototypes[d] for d in context))):
                targets = [f for f in heads.get(head, []) if file in self.deps[f.path]]
                if len(targets) != 1:
                    continue
                f = targets[0]
                # A zero-argument HolyC call may omit both parentheses.
                suffix = r"\b" if head.endswith("()") else r"\s*\("
                if re.search(r"\b" + re.escape(f.name) + suffix, mask(self.sources[file])):
                    links.append(f'{{{scopes[file]},{scopes[f.path]},"{f.name}"}},')
        Path("sysincludes.inc").write_text("\n".join(links) + "\n")

    def lower(self, f, text):
        if f.key not in self.bodies:
            return text
        owner, path, unit = self.bodies[f.key]
        if path == BOARD:
            text = board_body(f.name,text)
        text = draw_join(f, text, self.sources[path])
        text = paintunits.paint_lock(f, text, self.sources[path])
        text = paintunits.external_sprite(text)
        if "#assert" in text:
            text = paintunits.bounds_assertions(text,unit)
        if path in DRAW_LIBRARIES:
            # WinMax targets the native-resolution drawing surface. Init
            # reads its bounds before draw_it is installed, including on
            # the first frame following PressAKey. The terminal may be
            # several times taller/wider than the graphics window.
            text = text.replace("Fs->pix_width", "GR_WIDTH").replace("Fs->pix_height", "GR_HEIGHT")
        text = expand_numbers(text, self.numbers[path])
        if "$IB," in text or "$IS," in text:
            text = replace_ib(text, {int(n[9:]): data for n, data in unit.images.items()})
        if self.initializers[path]:
            text = text.replace("{", "{\n  " + self.initializers[path] + "\n", 1)
        if "static" not in text:
            return text
        for start, end, ty, ds in reversed(
            list(declarations(text, self.types[path], True))
        ):
            try:
                objects = [unit.parse(ty, d, owner) for d in ds]
            except Unresolved:
                continue
            for obj in objects:
                self.records[path][obj.name, owner] = obj
            init = first_use(self.records[path], unit, objects, owner)
            text = text[:start] + (init or ";") + text[end:]
        return text

    def emit(self, head, refs):
        from sysimage import quote

        size = 0
        payload = bytearray()
        segments, reloc, ranges = [], [], []

        def allocate(n, data):
            nonlocal size
            off = (size + 7) // 8 * 8
            size = off + n
            if data:
                segments.append((off, len(payload), len(data)))
                payload.extend(data)
            return off

        offsets = {}
        for path, records in self.records.items():
            for key, obj in records.items():
                offsets[path, key] = allocate(obj.size, obj.initial)
        for path, records in self.records.items():
            for key, obj in records.items():
                for delta, target in obj.pointers:
                    if isinstance(target, bytes):
                        ptr = allocate(len(target), target)
                    else:
                        ptr = offsets[path, (target, 0)]
                    reloc.append((offsets[path, key] + delta, ptr))
        first = len(refs)
        registry = []
        for file in sorted(self.scopes, key=self.scopes.get):
            visible = {}
            if file not in self.files:
                ranges.append((0, 0))
                continue
            for dep in self.deps[file]:
                visible.update(
                    {
                        k: dep
                        for k in self.records[dep]
                        if not k[1] and not k[0].startswith("__binary_")
                    }
                )
            visible.update({k: file for k in self.records[file]})
            publish = set()
            if file in DRAW_LIBRARIES:
                for decl in registry_defaults(self.sources[file]):
                    publish.update(re.findall(r"(\w+)\s*=", decl))
            begin = len(refs)
            for key in sorted(visible, key=lambda k: -k[1]):
                path = visible[key]
                obj = self.records[path][key]
                if obj.ty not in self.types[file]:
                    continue
                ty = self.types[file][obj.ty] + 65536 * obj.stars
                count = prod(obj.dims) if obj.dims else 0
                shape = ",".join(
                    "{%d,%d}" % (d, prod(obj.dims[j + 1 :]))
                    for j, d in enumerate(obj.dims)
                )
                grid = (",{" + ",".join(map(str, obj.viewport)) + "}") if obj.viewport else ""
                refs.append(
                    f"{{{quote(obj.name)},{ty},{count},world.app_data+{offsets[path,key]},"
                    f"{quote(file)},{obj.owner},{{{len(obj.dims)},{{{shape}}}}}{grid}}},"
                )
                if not obj.owner and obj.name in publish:
                    scope = self.scopes[file]
                    registry.append(f'{{"__reg_{scope}_{obj.name}",{scope},{len(refs)-1}}},')
                    publish.remove(obj.name)
            assert not publish, (file, publish)
            ranges.append((begin, len(refs)))
        if 3004 + len(refs) > 8192:
            raise ValueError("guest globals overlap saved Wasm locals")
        head.append(f" U8 app_data[{size}] __attribute__((aligned(8)));")
        beat_offsets = [offsets[k] for k in self.beats]
        head.append(f" U8 app_beat_init[{len(beat_offsets)+1}];")
        lines = [f"#define CORE_RECORDS {first}", "static const U8 appPayload[]={"]
        for j in range(0, len(payload), 32):
            lines.append(",".join(map(str, payload[j : j + 32])) + ",")
        lines.append("};")
        for name, table, width in (
            ("appSegments", segments, 3),
            ("appPointers", reloc, 2),
            ("appRanges", [(0, 0)] + ranges, 2),
        ):
            lines.append(f"static const U32 {name}[][{width}]={{")
            lines.extend("{" + ",".join(map(str, row)) + "}," for row in table)
            lines.append("};")
        lines.append(
            "static const U32 appBeatOffsets[]={"
            + ",".join(map(str, beat_offsets))
            + "};"
        )
        lines.extend(["static const struct {const char *name; int scope, id;} appRegistry[]={", *registry, "};"])
        return lines
