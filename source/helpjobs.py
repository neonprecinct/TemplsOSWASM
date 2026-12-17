"""V5.03 help indices and symbol sizes for the linked HolyC procedures."""

from pathlib import Path
import re
from functools import cache
from survey import mask


@cache
def groups(path):
    raw = Path("T", path).read_bytes().split(b"\0", 1)[0].decode("latin1")
    hidden = mask(raw)
    return [
        (raw.count("\n", 0, m.start()) + 1, m[1])
        for m in re.finditer(r'(?m)^#help_index\s+"([^"\n]*)"', raw)
        if hidden[m.start()] == "#"
    ]


def group_at(path, line):
    result = ""
    for n, label in groups(path):
        if n > line:
            break
        result = label
    return result


def exported():
    # Kernel and compiler implementations typically inherit the help index
    # and public flag from an earlier external declaration in their headers.
    by_unit = {}
    decl = re.compile(r"(?m)^public\s+(?:extern|_extern\s+\w+)\s+\w+\s+\**(\w+)\s*\(")
    for path in ("Kernel/KernelB.HH", "Kernel/KernelC.HH", "Compiler/CompilerB.HH"):
        unit = path.split("/", 1)[0]
        text = mask(Path("T", path).read_text("latin1"))
        for m in decl.finditer(text):
            by_unit[unit, m[1]] = group_at(path, text.count("\n", 0, m.start()) + 1)
    return by_unit


def emit(items, constants, quote):
    externs = exported()
    header = Path("T/Kernel/KernelA.HH").read_text("latin1")
    kernel = re.search(r'(?m)^#define KERNEL_MODULE_NAME\s+("[^"]+")', header)[1]
    rows = ["#define SYSTEM_MODULE_NAME " + kernel]
    for f in items:
        key = f.path.split("/", 1)[0], f.name
        label = group_at(f.path, f.line) or externs.get(key, "")
        flags = 0
        if key in externs or re.search(r"\bpublic\b", f.head):
            flags |= constants["HTF_PUBLIC"]
        if re.search(r"\bprivate\b", f.head):
            flags |= constants["HTF_PRIVATE"]
        # HelpComment uses the first line starting at the opening brace.
        line = f.body.partition("\n")[0]
        if not line.startswith(("//", "/*")):
            line = line[1:] if line.startswith("{") else line
        rows.append("{" + quote(label) + "," + quote(line) + "," + str(flags) + "},")
    Path("syshelp.inc").write_text("\n".join(rows) + "\n", encoding="ascii")


def adapt(f, s):
    if f.name == "HashEntrySize":
        s = s.replace("    case HTt_MODULE:",
                      "    case HTt_MODULE:\n      I64 object_bytes=PortProject(3,tmph,0);\n      if(object_bytes)return object_bytes;")
        s = s.replace(
            "bfh=mem_boot_base-sizeof(CBinFile);\n\treturn bfh->file_size;",
            "return PortBodySize;",
        )
        s = s.replace("else\n\treturn -1;", "else\n\treturn PortBodySize(tmph);")
    if f.name == "Who":
        s = (
            s[: s.index("  if (idx) {\n    task=User;")]
            + "  task=NULL;\n\n"
            + s[s.index("  cnt=0;") :]
        )
        s = s.replace("  Kill(task);", "")
    if f.name == "HelpComment":
        # The module carries its source opening lines. No second terminal
        # or synthetic keystrokes are necessary to recover this text.
        start = s.index("      if (ptr2=StrMatch")
        stop = s.index("      doc_e=doc_e->next;", start)
        s = (
            """{
  U8 *ptr=PortHelpLine(tmph),*ptr2,*res=NULL,*base=ptr;
  if (!ptr) return NULL;
"""
            + s[start:stop]
            + """  Free(base);
"""
            + s[s.rindex("  if (res) {") :]
        )
    if f.name == "PopUpHelpIndex":
        # Present the generated document on the same modal editor stack
        # as a help-index link, keeping the caller and clipboard intact.
        return """{
  CDoc *doc=DocNew;
  if(!doc)return;
  DocHelpIdx(doc,idx);
  DocEd(doc);
  DocDel(doc);
}"""
    if f.name == "DocHighlight":
        raw = Path("T", f.path).read_text("latin1")
        values = (
            raw.split("highlight_hash_type_colors[HTt_TYPES_NUM]=", 1)[1]
            .split("};", 1)[0]
            .strip()
        )
        s = s.replace(
            "  CHash *tmph;",
            "  CHash *tmph;\n  U32 highlight_hash_type_colors[HTt_TYPES_NUM]={"
            + values
            + "};",
        )
        s = s.replace(
            "  U32 *res=MAlloc",
            "  if(!doc_e||!src||len<0||len>StrLen(src))return NULL;U32 *res=MAlloc",
        )
        s = s.replace(
            "  U8 *ptr;",
            "  if(!res)return NULL;U8 *ptr,*copy=StrNew(src);if(!copy){Free(res);return NULL;}src=copy;",
        )
        s = s.replace("  return res;", "  Free(copy);return res;")
    return s


def link_cases(s, bible):
    # Resolve manual-name links only through source records which contain
    # an actual file link, avoiding recursive cycles in user hash tables.
    manual = s[
        s.index("if (tmph=HashFind", s.index("case LK_MAN_PAGE:")) : s.index(
            "case LK_ADDR:"
        )
    ]
    manual = manual.replace(
        "if (tmph=HashFind(filename2,Fs->hash_table,HTG_SRC_SYM))",
        'if ((tmph=HashFind(filename2,Fs->hash_table,HTG_SRC_SYM)) && tmph->src_link && !StrNCmp(tmph->src_link,"FL:",3))',
    )
    definition = s[
        s.index("if (ptr=StrLastOcc", s.index("case LK_DEF:")) : s.index(
            "case LK_HELP_INDEX:"
        )
    ]
    index = s[
        s.index("filename=StrNew", s.index("case LK_HELP_INDEX:")) : s.index(
            "case LK_BIBLE_FIND:"
        )
    ]
    verse = s[
        s.index("if (ptr=StrLastOcc", s.index("case LK_BIBLE_FIND:")) : s.index(
            "break;", s.index("case LK_BIBLE_FIND:")
        )
    ]
    verse = verse.replace("BIBLE_FILENAME", bible)
    return (
        "if(res==LK_MAN_PAGE){"
        + manual
        + "} else if(res==LK_DEF){"
        + definition
        + "} else if(res==LK_HELP_INDEX){"
        + index
        + "} else if(res==LK_BIBLE_FIND){"
        + verse
        + "} else "
    )
