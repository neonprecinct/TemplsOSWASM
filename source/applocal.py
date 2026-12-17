"""File-local HolyC layout and integer define overlays for the V5.03 tree.

Each result is keyed by the path used in survey.py. Only non-core definitions
are returned. A loader's ordered #include list makes preceding siblings visible
to a later file, e.g. Psalmody.HC precedes PsalmodyDraw.HC. Independent demos
in a shared folder never inherit each other's definitions.
"""

from collections import ChainMap, defaultdict
from pathlib import Path
from survey import mask, paired
import posixpath, re
from layouts import LayoutCatalog, load_catalog, _uncomment


class _Unit(LayoutCatalog):
    """Resolve local symbols first and keep inherited records immutable."""

    def __init__(self, base):
        super().__init__()
        self.base = base
        self.extents = ChainMap({}, base.extents)

    def constant(self, key):
        if key in self.defs:
            return super().constant(key)
        return self.base.constant(key)

    def record(self, name):
        if name in self.classes:
            return super().record(name)
        return self.base.record(name)


def _sources(root):
    sources = {}
    for path in sorted(root.rglob("*")):
        if path.suffix not in (".HC", ".HH", ".PRJ"):
            continue
        rel = path.relative_to(root)
        if rel.parts[0] in ("Kernel", "Compiler", "Adam"):
            continue
        # The text portion of a binary DolDoc file ends at its first NUL.
        text = path.read_bytes().split(b"\0", 1)[0].decode("latin1")
        # A DolDoc style reset can be adjacent to a preprocessor line.
        sources[rel.as_posix()] = re.sub(
            r"(?m)^(?:\$(?:BG|FG|PURPLE|BLACK)\$)+(?=#define\b)", "", text
        )
    return sources


def _resolve(path, name, sources):
    directory = posixpath.dirname(path)
    if name.startswith("::/"):
        options = [name[3:]]
    elif name.startswith("/"):
        options = [name[1:]]
    elif name.startswith("~/"):
        # AcctExample carries its own example home directory.
        options = [posixpath.join(directory, name[2:]), name[2:]]
    else:
        options = [posixpath.join(directory, name)]
    for value in options:
        value = posixpath.normpath(value.removesuffix(".Z"))
        if not value.endswith((".HH", ".HC", ".PRJ")):
            value += ".HC"
        if value in sources:
            return value
    return None


def _includes(path, text, sources):
    if "#include" not in text:
        return []
    raw = text.split("\n")
    children = []
    # _uncomment preserves line numbers and erases literals, so strings
    # containing example #include commands do not affect the build.
    for n, line in enumerate(_uncomment(text).split("\n")):
        if not re.match(r'^\s*#include\s+""', line):
            continue
        m = re.match(r'^\s*#include\s+"([^"]+)"', raw[n])
        if m and (target := _resolve(path, m[1], sources)):
            children.append(target)
    return children


def _contexts(sources):
    graph = {k: _includes(k, v, sources) for k, v in sources.items()}

    def closure(path, seen):
        if path in seen:
            return []
        seen.add(path)
        result = []
        for child in graph[path]:
            result.extend(closure(child, seen))
        return [*result, path]

    # Contexts are constructed from actual include edges. When a file occurs
    # in several drivers, retain only common predecessors.
    contexts = defaultdict(list)
    for parent, children in graph.items():
        before = []
        for child in children:
            if posixpath.dirname(parent) == posixpath.dirname(child):
                contexts[child].append(tuple(before))
            before.extend(closure(child, {parent}))
    # The game loader executes the selected player file after loading
    # its shared types and routines. Resolve only directories actually
    # passed by a literal PlayerPick call in the loading unit.
    for parent, children in graph.items():
        if not children:
            continue
        loaded = closure(parent, set())[:-1]
        if not any(
            "ExeFile(tmpde1->full_name)" in sources[k]
            and "U0 PlayerPick(" in sources[k]
            for k in loaded
        ):
            continue
        for entry in loaded:
            visible = mask(sources[entry])
            for call in re.finditer(r'PlayerPick\("(\w+)",', sources[entry]):
                if not visible.startswith("PlayerPick(", call.start()):
                    continue
                folder = call[1]
                directory = posixpath.join(posixpath.dirname(entry), folder)
                for candidate in sources:
                    if posixpath.dirname(candidate) == directory and candidate.endswith(
                        ".HC"
                    ):
                        contexts[candidate].append(tuple(loaded))
    for path in sources:
        preceding = []
        if contexts[path]:
            orders = contexts[path]
            preceding = [v for v in orders[0] if all(v in row for row in orders[1:])]
        deps = [*preceding, *closure(path, set())[:-1]]
        yield path, tuple(dict.fromkeys(v for v in deps if v != path))


def _collect(root=None, shadowed=None):
    root = Path(root) if root is not None else Path(__file__).resolve().parent / "T"
    core = load_catalog(root)
    core.collect()
    sources = _sources(root)
    answer = {}
    skipped = {}
    contexts = {}
    for path, deps in _contexts(sources):
        if deps not in contexts:
            inherited = _Unit(core)
            for dep in deps:
                inherited.read(sources[dep], dep, False)
            inherited.collect()
            contexts[deps] = inherited
        inherited = contexts[deps]
        unit = _Unit(inherited)
        unit.read(sources[path], path, False)
        local, constants = unit.collect()
        if shadowed is not None:
            # A single file-wide class map cannot represent a name rebound
            # between two procedures. Preserve the actual declarations and
            # let each compilation parse the one in effect at its line.
            for name, rec in unit.classes.items():
                if rec is not None:
                    continue
                original = sources[path]
                visible = mask(original)
                ends = paired(visible)
                pattern = r"\bclass\s+" + re.escape(name) + r"\s*\{"
                for declaration in re.finditer(pattern, visible):
                    end = ends[declaration.end() - 1] + 1
                    line = visible.count("\n", 0, end) + 1
                    text = original[declaration.start():end] + ";\n"
                    shadowed.setdefault(path, {}).setdefault(name, []).append((line, text))
        # Even a failed local declaration shadows a visible earlier name.
        records = {k: v for k, v in inherited.records.items() if k not in unit.classes}
        values = {k: v for k, v in inherited.constants.items() if k not in unit.defs}
        records.update(local)
        values.update(constants)
        answer[path] = (records, values)
        if unit.skipped:
            skipped[path] = unit.skipped
    return answer, skipped


def class_prefix(shadowed, path, line):
    prefix = ""
    for versions in shadowed.get(path, {}).values():
        for end, text in reversed(versions):
            if end <= line:
                prefix += text
                break
    return prefix


def extra_layouts(root=None, shadowed=None):
    """Return {relative_source_path: (local_records, local_integer_defines)}."""
    return _collect(root, shadowed)[0]
