"""Mount the V5.03 memory units over the page's checked linear-memory heap."""

import re
import guestpools

ROOT = "Kernel/Mem/"
# These operations use the linked caller identity to authorize changes to
# per-task page ownership and the single shared device span.
LINKED = {"Mem64DevAlloc", "Mem64DevFree", "UncachedAliasAlloc"}
# Native allocation headers have a checked start and requested size.
# V5.03's raw store at res[-1] cannot update them. Both imports still run
# the ISO wrappers lowered by heap.py for this precise ABI.
ALIGNED = {"MAllocAligned", "CAllocAligned"}


def make(raw):
    lines = raw.splitlines(keepends=True)
    assert lines[0].strip() == "#exe {Cd(__DIR__);};"
    assert lines[-1].strip() == '#exe {Cd("..");};'
    # Wasm has no accessible CPU page tables. Linear memory and its page
    # arena are already initialized. The read-only span query is linked
    # in the kernel. MakeMem can also run on volumes without PageTables.HC.
    assert lines[1] == '#include "PageTables"\n'
    lines[1] = "\n"
    for i, line in enumerate(lines[2:-1], 2):
        assert re.fullmatch(r'#include "\w+"\n', line)
        lines[i] = line.replace('#include "', '#include "/Kernel/Mem/')
    return "".join(lines)


def wrappers(raw):
    # The five assembler leaves are already provided by the checked heap.
    # Start at their HolyC declarations, preserving source coordinates.
    at = raw.index("_extern _FREE U0 Free(")
    text, count = re.subn(r"(?m)^_extern _\w+ ", "import ", raw[at:])
    assert count == 5 and "asm {" not in text
    return "\n" * raw[:at].count("\n") + text


def register(ports, items, source_body):
    def mounted(path, raw):
        original_lines = raw.count("\n")
        if path.endswith("/MAllocFree.HC"):
            raw = wrappers(raw)
        for f in items:
            if f.path != path or f.kind != "HolyC":
                continue
            if f.name in LINKED or f.name in ALIGNED:
                start = raw.index(f.head)
                original = raw[start:raw.index(f.body, start) + len(f.body)]
                assert raw.count(original) == 1, f.name
                declaration = ("import " if f.name in ALIGNED else "extern ") + f.head + ";"
                padding = original.count("\n") - declaration.count("\n")
                raw = raw.replace(original, declaration + "\n" * padding)
                continue
            body = source_body(f)
            if path.endswith("/MAllocFree.HC"):
                # Do not copy from a stale or interior address, or write
                # through a NULL allocation on invalid owner / exhaustion.
                body = body.replace("if (!src)", "if (!MSize2(src))")
                body = re.sub(r"(res=MAlloc\([^;]+;)", r"\1 if(!res)return NULL;", body)
            if body == f.body:
                continue
            assert raw.count(f.body) == 1
            extra = body.count("\n") - f.body.count("\n")
            if extra > 0:
                body = re.sub(r"(?<=[;{}])\n[ \t]*", " ", body, count=extra)
            padding = f.body.count("\n") - body.count("\n")
            assert padding >= 0, (path, f.name, padding)
            raw = raw.replace(f.body, body + "\n" * padding)
        assert raw.count("\n") == original_lines
        return raw

    def page_query(raw):
        # Keep the original location and HolyC declaration. No USE32
        # boot section participates in compilation or execution.
        f,=[x for x in items if x.path==ROOT+"PageTables.HC" and x.kind=="HolyC"]
        assert f.name=="MemPageTable" and raw.count(f.head)==1
        prefix=raw[:raw.index(f.head)]
        return "\n"*prefix.count("\n")+f.head+"\n"+source_body(f)+"\n"
    ports[ROOT + "PageTables.HC"] = page_query
    ports[ROOT + "MakeMem.HC"] = make
    ports[ROOT + "BlkPool.HC"] = lambda raw: guestpools.mounted(raw, items, source_body)
    for unit in ("MAllocFree", "HeapCtrl", "MemPag", "MemPhysical"):
        path = ROOT + unit + ".HC"
        ports[path] = lambda raw, path=path: mounted(path, raw)
