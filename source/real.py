"""Lower selected 5.03 math routines with checked guest-pointer entry points."""

import json
import re


def lower_real():
    code, defs, calls, mapping = [], [], [], {}

    def expose(name, sig, expr, ret=True, minargs=None, pre=""):
        idx = 800 + len(defs)
        flags = sum(1 << i for i, c in enumerate(sig) if c == "d")
        defs.append(
            f'{{"{name}",{idx},{len(sig) if minargs is None else minargs},{len(sig)},{int(ret is None)},{flags},{int(ret is True)}}},'
        )
        if ret is True:
            expr = f"realBits({expr})"
        if ret is None:
            expr = f"{expr};return 0"
        else:
            expr = "return " + expr
        calls.append(f"case {idx}:{{{pre}{expr};}}")
        return idx

    # Exact typed constants from KernelA. Keep these out of the integer
    # define table: their initializers reinterpret an I64 as an F64.
    constants = re.findall(
        r"(?m)^#define[ \t]+(\S+)[ \t]+\((0x[0-9A-Fa-f]{16})\(F64\)\)",
        Path("T/Kernel/KernelA.HH").read_text("latin1"),
    )
    assert constants
    # KernelA also has plain decimal and rational F64 definitions.
    import struct
    for name, numerator, denominator in re.findall(
        r"(?m)^#define[ \t]+(\w+)[ \t]+\(?(-?\d+\.\d+)(?:/(\d+))?\)?[ \t]*$",
        Path("T/Kernel/KernelA.HH").read_text("latin1"),
    ):
        value = float(numerator) / int(denominator or "1")
        bits = int.from_bytes(struct.pack("<d",value),"little")
        constants.append((name, f"0x{bits:016X}"))
    code.append("static const struct { const char *name; U64 bits; } realConstants[]={")
    for name,bits in constants:
        encoded = "".join(c if c.isascii() else f"\\{ord(c):03o}" for c in name)
        code.append(f' {{"{encoded}",{bits}ULL}},')
    code.append("};")
    # The first two IDs are consumed directly by the power and modulo emitters.
    expose("Pow", "dd", "power(realValue(a),realValue(b))")
    expose("FMod", "dd", "realMod(realValue(a),realValue(b))")
    for name, formula in [
        ("Abs", "__builtin_fabs(x)"),
        ("Sqrt", "Sqrt(x)"),
        ("Sqr", "(x*x)"),
        ("Floor", "__builtin_floor(x)"),
        ("Ceil", "Ceil(x)"),
        ("Round", "__builtin_nearbyint(x)"),
        ("Trunc", "__builtin_trunc(x)"),
        ("Sign", "(x>0?1.0:x<0?-1.0:0.0)"),
        ("Pow10", "mathPower(10,x)"),
    ]:
        expose(name, "d", formula, pre="F64 x=realValue(a);")
    for name in "Cos Sin ATan Tan Exp Ln Log2 Log10".split():
        expose(name, "d", name + "(realValue(a))")
    expose("Arg", "dd", "Arg(realValue(a),realValue(b))")
    expose("ToI64", "d", "(I64)realValue(a)", False)
    expose("ToF64", "i", "(F64)a")
    expose("Pow10I64", "i", "Pow10I64(a)")
    expose("Rand", "", "Rand()")
    expose("tS", "", "now()")
    for unit, names in {
        "Kernel/KMathB": "Clamp Min Max",
        "Adam/AMathODE": "LowPass1",
        "Adam/AMath": "R2P P2R Wrap ASin ACos Sinh Cosh CAdd CSub CMul CDiv CScale CCopy CEqu CPoly",
        "Adam/Gr/GrMath": "Mat4x4MulMat4x4Equ Mat4x4MulMat4x4New Mat4x4Equ Mat4x4New Mat4x4RotX Mat4x4RotY Mat4x4RotZ Mat4x4Scale Mat4x4TranslationEqu Mat4x4TranslationAdd D3I32Dist D3I32DistSqr D3I32Norm D3I32NormSqr",
    }.items():
        mapping[unit] = names
        for name in names.split():
            f = (
                fn(unit, name)
                .replace(chr(227), "REAL_PI")
                .replace(chr(233), "theta")
                .replace(chr(232), "theta")
                .replace(chr(234), "theta")
            )
            f = f.replace("theta%(2*REAL_PI)", "realMod(theta,2*REAL_PI)")
            head, body = f.split("{", 1)
            ty = head.split()[0]
            args = head[head.index("(") + 1 : head.index(")")].split(",")
            required = sum(1 for arg in args if "=" not in arg)
            sig, pre, values = "", "", []
            for i, arg in enumerate(args):
                letter = "abcdef"[i]
                kind = arg.split()[0]
                if "=" not in arg:
                    required = i + 1
                elif i == 0:
                    required = 0
                if "*" in arg:
                    sig += "i"
                    if kind == "CTask":
                        pre += f"CTask *t{i}={letter}?gxTaskByPtr({letter}):NULL;if({letter}&&!t{i})return 0;"
                        values.append(f"t{i}")
                        continue
                    size = f"sizeof({kind})"
                    if name.startswith("Mat4"):
                        size = "128"
                    if name == "CPoly" and i == 2:
                        pre += "if(b<0||b>1048576)return 0;"
                        size = "b*sizeof(Complex)"
                    pre += f"{kind} *p{i}=({kind}*)"
                    if "=NULL" in arg:
                        pre += f"({letter}?checked({letter},{size},1):NULL);"
                    else:
                        pre += (
                            f'checked({letter},{size},{int(i==0 and kind!="CD3I32")});'
                        )
                    values.append(f"p{i}")
                elif kind == "F64":
                    sig += "d"
                    values.append(f"realValue({letter})")
                else:
                    sig += "i"
                    values.append(letter)
            if pre:
                pre += "if(memoryFault)return 0;"
            head = re.sub(r"=[^,)]+", "", head)
            f = head + "{" + body
            f = f.replace("MemCpy(", "memcpy(")
            f = f.replace(
                "return Mat4x4MulMat4x4Equ(MAlloc(sizeof(I64)*16,mem_task),m1,m2);",
                "I64 *r=(I64*)MAlloc(128,mem_task);return r?Mat4x4MulMat4x4Equ(r,m1,m2):NULL;",
            )
            f = f.replace(
                "return Mat4x4Equ(MAlloc(sizeof(I64)*16,mem_task),src);",
                "I64 *r=(I64*)MAlloc(128,mem_task);return r?Mat4x4Equ(r,src):NULL;",
            )
            f = re.sub(r"([xyz])<<32", r"((U64)\1)<<32", f)
            code.append("static " + f)
            expr = (
                ("(U32)" if "*" in head.split("(")[0] else "")
                + name
                + "("
                + ",".join(values)
                + ")"
            )
            expose(name, sig, expr, None if ty == "U0" else ty == "F64", required, pre)
    for k, values in [("real", code), ("realdefs", defs), ("realcalls", calls)]:
        save(k, "\n".join(values) + "\n")
    Path("real-ports.json").write_text(json.dumps(mapping, indent=2) + "\n")


lower_real()
