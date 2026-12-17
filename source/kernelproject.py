"""Resolve V5.03 includes and collect the ported HolyC input units for
fresh Wasm builds. Retain no previously emitted function bytes.
"""
import re
from pathlib import Path


def emit(cases, quote, save):
    for project in ("Kernel","Compiler"):
        paths = []
        def visit(path):
            if path in paths:
                return
            text = (Path("T") / path).read_bytes().decode("latin1")
            paths.append(path)
            for inc in re.findall(r'(?m)^\s*#include "([^"]+)"', text):
                child = Path(inc[1:]) if inc.startswith("/") else Path(path).parent / inc
                if not child.suffix:
                    child = child.with_suffix(".HC")
                visit(str(child))
        visit(f"{project}/{project}.PRJ")
        k = [d for d in cases if d["file"].startswith(project+"/")]
        assert all(d["body"] and d["file"] in paths for d in k)
        assert [d["name"] for d in k].count("KMain" if project=="Kernel" else "CInit") == 1
        # Project actions, headers and target adaptations all have to
        # match the supplied ISO. A modified unit must never silently
        # fall back to its unedited build recipe.
        files=[]
        for path in paths:
            b=(Path("T")/path).read_bytes()
            files.append('{"T:/'+path+'",'+quote(b.decode("latin1"))+','+str(len(b))+'},')
        save(project.lower()+"project","\n".join(files))
        k.sort(key=lambda d: (paths.index(d["file"]), d["line"]))
        save(project.lower()+"fresh","\n".join("{%d,%s}," % (d["id"],quote(d["body"])) for d in k))

        if project=="Compiler":
            # One complete, typed import list per independently compiled
            # source unit. All imports are resolved against V5.03 storage.
            headers=[]
            # PrsTryBlk looks up these private declarations by name in
            # the current hash. Preserve the exact KernelC signatures.
            kernel=Path("T/Kernel/KernelC.HH").read_text("latin1")
            handlers=re.findall(r"(?m)^extern U0 Sys(?:Try|Untry)\([^)]*\);",kernel)
            assert len(handlers)==2
            ext=Path("T/Compiler/CExts.HC").read_text("latin1")
            fields={
                "cmp":"CCmpGlbls cmp", "uasm":"CUAsmGlbls uasm", "blkdev":"CBlkDevGlbls blkdev",
                "intermediate_code_table":"CIntermediateStruct intermediate_code_table[185]",
                "lex_zeros":"U32 lex_zeros", "cmp_type_flags_src_code":"I64 cmp_type_flags_src_code[1]",
                "sys_run_level":"U32 sys_run_level", "sys_var_init_flag":"U8 sys_var_init_flag",
                "sys_var_init_val":"U8 sys_var_init_val",
            }
            # PrsUnaryTerm correctly treats a single high-bit TK_I64 as
            # unsigned. Preserve the actual unary minus tokens of negative
            # header macros instead of supplying a folded numeric value.
            kernel_a=Path("T/Kernel/KernelA.HH").read_text("latin1")
            signed_defs=re.findall(
                r"(?m)^(#define[ \t]+(\w+)[ \t]+(?:\(-(?:0x[\dA-Fa-f]+|\d+)\)|-\d+))[ \t]*(?://.*)?$",
                kernel_a)
            assert {"I8_MIN","I16_MIN","I32_MIN","I64_MIN"}<={name for _,name in signed_defs}
            for d in k:
                src=d["body"]
                names=set(re.findall(r'\b\w+\b',src))
                prefix="".join(line+"\n" for line,name in signed_defs if name in names)
                prefix+="".join("import "+decl+";\n" for name,decl in fields.items() if name in names)
                prefix+="".join(f"import U32 {name}[16];\n" for name in sorted(names)
                                if name.startswith("char_bmp_"))
                if 'try' in names: prefix+="\n".join(handlers)+"\n"
                skip=0
                if d["name"]=="PrsStmt":
                    # The recursive call uses defaults. Restore the source
                    # declaration which the bootstrap stores separately.
                    prefix+=re.search(r"extern (Bool PrsStmt\([^;]+\));",ext)[1]+"\n"
                    skip=src.index("{")
                headers.append("{%s,%d},"%(quote(prefix),skip))
            save("compilerheaders","\n".join(headers))
