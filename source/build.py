"""Targeted HolyC to freestanding C lowering for the verified 5.03 tree."""

import re, os, subprocess
from pathlib import Path

if not Path("T/Once.HC").exists():
    import extract


def src(name):
    return Path("T/" + name + ".HC").read_text("latin1")


def fn(file, name):
    s = src(file)
    m = re.search(r"^(?:public )?\w+ [*]?" + name + r"\(", s, re.M)
    return s[m.start() : s.index("\n}", m.end()) + 2].replace("public ", "")


def save(name, s):
    Path(name + ".inc").write_text(s, encoding="latin1")


# The V5.03 loader identified its CD via the compile time in an x86
# executable. In the source port retain the actual two entry units so a
# probe can identify matching media even after users have edited T:.
entry_sources = []
for entry in ("Kernel/KMain.HC", "Compiler/CMain.HC"):
    data = Path("T", entry).read_bytes()
    entry_sources.append("{"+str(len(data))+",(const U8[]){"+
                         ",".join(map(str,data))+"}},")
save("entrysources","\n".join(entry_sources)+"\n")


def unlocked(s):
    return re.sub(r"(?m)^\s*(?:PUSHFD|CLI|POPFD|while \(LBts.*|PAUSE|LBtr.*)$", "", s)


def page_links(source):
    # Pointer slots retain the ISO's eight-byte stride on wasm32.
    return re.sub(r"(bp->free_pag_hash2?\[[^\]]+\])", r"\1.ptr", source)


s = page_links(unlocked(fn("Kernel/Mem/MemPag", "MemPagAlloc")))
s = (
    s.replace("bp=NULL", "bp")
    .replace("1<<i+", "(1LL<<i)+")
    .replace(
        "res(U8 *)+=res->pags<<MEM_PAG_BITS",
        "res=(CMemBlk*)((U8*)res+(res->pags<<MEM_PAG_BITS))",
    )
    .replace("m=&bp->mem_free_lst", "m=(CMemBlk*)&bp->mem_free_lst")
    .replace("return res;", "return (U8*)res;")
)
save("pool", s)

s = src("Kernel/FontStd") + unlocked(fn("Kernel/Display", "WinDerivedValsUpdate"))
s += "\n"
# GrUpdateTextBG and GrUpdateTextFG now run as linked HolyC. Only the
# primitive replacing the eight assembly row stores is lowered here.
bg = fn("Adam/Gr/GrScrn", "GrUpdateTextBG")
stores = bg[bg.index("      c=gr.to_8_colors"):bg.index("      dst(U8 *)+=w2;")]
assert stores.count("MOV") == 8 and stores.count("ADD") == 7
save("screen", s + """
static void screenBackground(U32 cur_ch,U8 *dst,I64 stride) {
  U64 c=screenColors[(cur_ch>>12)&15];
  for(int r=0;r<8;r++)
    __builtin_memcpy(dst+stride*r,&c,sizeof c);
}
""")
s = (
    fn("Adam/Gr/GrMath", "Line")
    .replace("step=1,I64 start=0", "step,I64 start")
    .replace("_x,_y,_z", "_x=0,_y=0,_z=0")
)
s = re.sub(r"(\w+)\.i32\[1\]", r"(\1>>32)", s)
s = re.sub(r"(d[xyz])<<32/d", r"(\1*4294967296LL)/d", s)
s += (
    fn("Adam/Gr/GrPrimatives", "GrLine")
    .replace("dc=gr.dc", "dc")
    .replace("step=1,I64 start=0", "step,I64 start")
    .replace("Line(dc,", "Line((U8*)dc,")
)
save("graphics", s)
s = src("Compiler/PrsLib").split("U0 PrsPopDeref")[0]
s += (
    fn("Compiler/PrsExp", "PrsAddOp")
    .replace("stk_op.u16[0]", "(stk_op&65535)")
    .replace("stk_op.u8[3]", "(stk_op>>24)")
)
save("prs", s)
h = Path("T/Compiler/CompilerA.HH").read_text("latin1") + Path(
    "T/Adam/Gr/Gr.HH"
).read_text("latin1")
save(
    "constants",
    "\n".join(
        re.findall(
            r"^#define (?:IC_|SPT_|ASSOC|PREC_)\w+\s+(?:0x[\da-fA-F]+|\d+)\b", h, re.M
        )
    )
    + "\n",
)
exec(Path("lower.py").read_text())
exec(Path("desktop.py").read_text())
exec(Path("graphics.py").read_text())
exec(Path("filenames.py").read_text())
exec(Path("heap.py").read_text())
exec(Path("filehandles.py").read_text())
exec(Path("fileutils.py").read_text())
exec(Path("mathmore.py").read_text())
exec(Path("stringlib.py").read_text())
exec(Path("containers.py").read_text())
exec(Path("formatlib.py").read_text())
exec(Path("real.py").read_text())
exec(Path("docs.py").read_text())
exec(Path("docguest.py").read_text())
exec(Path("guestdrive.py").read_text())
exec(Path("guestfind.py").read_text())
exec(Path("archive.py").read_text())
exec(Path("nested.py").read_text())
exec(Path("lexerapi.py").read_text())
exec(Path("pack.py").read_text())
import installstage
installstage.lower(fn, save)
import heapreports

heapreports.helpers(fn, save)
heapreports.trace(fn, save, unlocked)
import displaypath
displaypath.emit(fn,src,save)
import sysimage

# Preserve the source's three rotations and their order in the menu.
recalc = src("Adam/DolDoc/DocRecalc")
start = recalc.index("Mat4x4IdentEqu(dc->r);",recalc.index("if (ii&(1<<SPT_MESH"))
rotations = recalc[start:recalc.index("dc->flags|=DCF_TRANSFORMATION;",start)]
assert rotations.count("Mat4x4Rot")==3
save("menurotation",rotations.replace("dc->r","matrix"))
import meshloops
meshloops.lower(fn,save)
import terrain
terrain.lower(fn,src,save)
import singlecpu
singlecpu.helpers(fn,save)
native_inputs = sysimage.prepare()
import kernelproject
kernelproject.emit(native_inputs, sysimage.quote, save)
# A browser can reload during a rebuild. Keep the last linked artifacts
# readable and publish only finished files on the same filesystem.
from tempfile import TemporaryDirectory
with TemporaryDirectory(prefix=".link-", dir=".") as temp:
    module = Path(temp, "temple.wasm")
    packed = Path(temp, "volume.dat")
    packed.write_bytes(volume)
    subprocess.run(
        [
            os.getenv("ZIG", "zig"),
            "cc",
            "-target",
            "wasm32-freestanding",
            "-O3",
            "-g0",
            "-fno-strict-aliasing",
            "-Wno-parentheses",
            "-nostdlib",
            "-Wl,--no-entry",
            "-Wl,--export-dynamic",
            "-Wl,-z,stack-size=1048576",
            "port.c",
            "-o",
            str(module),
        ],
        check=True,
    )

    sysimage.link(native_inputs, module)
    packed.replace("volume.dat")
    module.replace("temple.wasm")
