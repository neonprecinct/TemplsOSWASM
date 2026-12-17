"""Portable bindings for V5.03's two assembly-only math and utility units.

Read exported names, line positions and the corresponding KernelB declarations.
No instructions are used. Only exact stock units select these source adapters.
"""

from pathlib import Path
import re

# The private dispatch labels and segment setters have no HolyC declarations.
PRIVATE = {"SYS_POW", "SET_GS_BASE", "SET_FS_BASE", "_RET"}
# Keep the public prototypes but deliberately provide no implementation.
# Calls receive the compiler's usual unavailable-import diagnostic.
HARDWARE = {
    "Fclex", "Fldcw", "Fstcw", "Fstsw", "CPUId", "SetMSR", "SysHlt",
    "RepInU8", "RepInU16", "RepInU32", "RepOutU8", "RepOutU16", "RepOutU32",
}
# Preserve checked whole-span operations, typed fills, live Wasm callbacks
# and the port's scalar math implementations at the existing service ABI.
SERVICES = {
    "MemCmp", "MemCpy", "MemSet", "MemSetU8", "MemSetU16", "MemSetU32",
    "MemSetI64", "BFieldOrU32", "BFieldExtU32",
    "Call", "CallInd", "CallExtNum", "CallExtStr",
    "Arg", "Sign", "Ceil", "Floor", "Exp", "Ln", "Log10", "Log2",
    "Pow", "Pow10", "Round", "Trunc",
}


def bodies():
    # Use GrMath's four real V5.03 distance/norm expressions on CD3 fields.
    # Keep F64 throughout, including the square and the final reduction.
    gr = Path("T/Adam/Gr/GrMath.HC").read_text("latin1")
    local = {}
    for op in ("Dist", "DistSqr", "Norm", "NormSqr"):
        body = re.search(r"public (?:I64|F64) D3I32" + op + r"\([^)]*\)\n(\{[^}]+\})", gr)[1]
        assert body.count("SqrI64(") == 3
        local["D3"+op] = re.sub(r"\bp(?=[12]?->)", "d", body.replace("SqrI64(", "Sqr("))

    # The remaining CD3 exports are expressed in HolyC against KernelB's
    # parameter names. Evaluate all components before copying the result.
    # This supports in-place transforms and validates the full destination.
    local.update({
        "D3Dot": "{return d1->x*d2->x+d1->y*d2->y+d1->z*d2->z;}",
        "D3Equ": "{CD3 tmp;tmp.x=x;tmp.y=y;tmp.z=z;MemCpy(dst,&tmp,sizeof(CD3));return dst;}",
        "D3Zero": "{return D3Equ(dst);}",
        "D3Cross": ("{return D3Equ(prod,d1->y*d2->z-d1->z*d2->y,"
                    "d1->z*d2->x-d1->x*d2->z,d1->x*d2->y-d1->y*d2->x);}"),
        "D3Unit": "{F64 norm=D3Norm(d);if(!norm)return d;return D3DivEqu(d,norm);}",
    })
    for name, dst, expr in (
        ("D3Add", "sum", "d1->@+d2->@"), ("D3Sub", "diff", "d1->@-d2->@"),
        ("D3Mul", "prod", "s*d->@"), ("D3Div", "quot", "d->@/s"),
        ("D3AddEqu", "sum", "sum->@+d->@"), ("D3SubEqu", "diff", "diff->@-d->@"),
        ("D3MulEqu", "prod", "prod->@*s"), ("D3DivEqu", "quot", "quot->@/s"),
        ("D3Copy", "dst", "src->@"),
    ):
        coords = ",".join(expr.replace("@", c) for c in "xyz")
        local[name] = "{return D3Equ(" + dst + "," + coords + ");}"

    # KMathB.Clamp returns immediately at its lower bound. KUtils compares
    # the intermediate result against hi too, even if lo > hi.
    src = Path("T/Kernel/KMathB.HC").read_text("latin1")
    clamp = re.search(r"F64 Clamp\([^)]*\)\n(\{[^}]+\})", src)[1]
    local["ClampI64"] = re.sub(r"\bd\b", "num", clamp.replace("return lo;", "d=lo;").replace("F64", "I64"))
    local["ClampU64"] = "{return MinU64(MaxU64(num,lo),hi);}"
    # No scheduler yield can interleave a single read/exchange/write.
    for lock in ("", "L"):
        local[lock+"BEqu"] = ("{if(val)return "+lock+"Bts(bit_field,bit);"
                                "return "+lock+"Btr(bit_field,bit);}")
        for ty in ("I64", "U32", "U16", "U8"):
            local[lock+"Xchg"+ty] = "{"+ty+" old=*dst;*dst=d;return old;}"
    return local


def adapt(raw):
    assert raw.startswith("asm {\n") and raw.endswith("}\n")
    header = Path("T/Kernel/KernelB.HH").read_text("latin1")
    local = bodies()
    labels = list(re.finditer(r"(?m)^([_A-Z0-9]+)::", raw))
    out = [""] * raw.count("\n")
    for entry in labels:
        symbol = entry[1]
        if symbol in PRIVATE:
            continue
        if symbol == "_SQR":
            # Sqr is declared as a compiler intrinsic in KernelB.
            decl = re.search(r"_intern IC_SQR (F64 Sqr\([^)]*\));", header)[1]
            source = "import " + decl + ";"
        else:
            signatures = re.findall(r"_extern " + symbol + r"\s+([^;]+);", header)
            assert len(signatures) == (2 if symbol=="_MEMSET" else 1), symbol
            source = ""
            for sig in signatures:
                name = re.search(r"(\w+)\(", sig)[1]
                if name == "D3Equ":
                    # Earlier vector exports must resolve this local helper
                    # even when the prompt also has a builtin with that name.
                    out[0] = " ".join(sig.split()) + ";"
                if name in local:
                    source += sig + "\n" + local[name]
                else:
                    assert name in HARDWARE or name in SERVICES, name
                    source += ("\n" if source else "") + "_import " + symbol + " " + sig + ";"
        at = raw.count("\n", 0, entry.start())
        for i, line in enumerate(source.splitlines(), at):
            assert not out[i], symbol
            out[i] = line
    return "\n".join(out) + "\n"
