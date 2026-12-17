"""Kernel byte operations, an Adam note conversion, and integer intrinsics.

The ISO defines the latter in KernelB.HH as compiler intrinsics or assembly
entries. Supply Wasm equivalents and keep their origin distinct from the
routines that have HolyC bodies.
"""


def lower_mathmore():
    library, calls = [], []

    def expose(name, least, most, expression):
        number = 220 + len(library)
        library.append(f'{{"{name}",{number},{least},{most}}},')
        calls.append(f"case {number}:return {expression};")

    # Keep the 5.03 startup loops. The port uses static zero-initialized
    # tables and runs this portion of SysGlblsInit on the first BCnt call.
    main = fn("Kernel/KMain", "SysGlblsInit")
    loops = main[main.index("  for (i=0;i<256;i++)") : main.index("  ext=CAlloc")]
    loops = loops.replace("LBts(rev_bits_table+i,j)", "rev_bits_table[i]|=1U<<j")
    code = ["""
static U8 set_bits_table[256], rev_bits_table[256];
static void initBitTables(void) {
  static Bool ready;
  if(ready)return;
  ready=TRUE;
  I64 i,j;
""" + loops + "}"]
    for name in ("EndianU16", "EndianU32", "EndianI64", "BCnt"):
        body = fn("Kernel/KMisc", name)
        # HolyC permits indexed byte fields on any integer scalar.
        body = re.sub(r"\b(d|res)\.u8\[", r"((U8*)&\1)[", body)
        if name == "BCnt":
            body = body.replace("  I64 res=0,i;", "  initBitTables();\n  I64 res=0,i;")
        code.append(body)
        expose(name, 1, 1, f"{name}(a)")

    # The statement compiler supplies the default octave before service(2).
    note = fn("Adam/ASnd", "Note2Ona")
    assert "octave=4" in note
    note = note.replace("octave=4", "octave", 1)
    # Unsigned C arithmetic preserves wraparound for out-of-range octaves.
    note = note.replace("I64 octave", "U64 octave")
    code.append(note)
    expose("Note2Ona", 1, 2, "Note2Ona(a,b)")

    entries = Path("T/Kernel/KernelB.HH").read_text("latin1")
    for name, expr in (
        ("SqrI64", "(U64)a*(U64)a"),
        ("SqrU64", "(U64)a*(U64)a"),
        ("MinU64", "(U64)a < (U64)b ? a : b"),
        ("MaxU64", "(U64)a > (U64)b ? a : b"),
        ("ClampU64", "(U64)b > (U64)c ? c : (U64)a < (U64)b ? b : (U64)a > (U64)c ? c : a"),
        ("ToBool", "!!a"),
        ("ToUpper", "ToUpper((U8)a)"),
    ):
        declaration = re.search(
            r"^public _(?:intern|extern) \w+\s+\w+\s+" + name + r"\(([^)]*)\);",
            entries,
            re.M,
        )
        assert declaration, name
        arity = 1 + declaration[1].count(",")
        expose(name, arity, arity, expr)
    # KernelB.HH declares the CD3 register primitives as external entries.
    # Generate their Wasm operations here, with checked reads into temporaries
    # so that a destination may alias either input vector.
    vectors = {
        "D3Zero": ("", "0"),
        "D3Equ": ("", "xyz[i]"),
        "D3Copy": ("b", "u[i]"),
        "D3Add": ("bc", "u[i]+v[i]"),
        "D3Sub": ("bc", "u[i]-v[i]"),
        "D3AddEqu": ("ab", "u[i]+v[i]"),
        "D3SubEqu": ("ab", "u[i]-v[i]"),
        "D3Cross": ("bc", "u[j]*v[k]-u[k]*v[j]"),
        "D3Mul": ("c", "u[i]*realValue(b)"),
        "D3MulEqu": ("a", "u[i]*realValue(b)"),
        "D3Div": ("b", "u[i]/realValue(c)"),
        "D3DivEqu": ("a", "u[i]/realValue(b)"),
        "D3Unit": ("a", "len?u[i]/len:u[i]"),
        "D3Norm": ("a", "u[i]*u[i]"),
        "D3NormSqr": ("a", "u[i]*u[i]"),
        "D3Dot": ("ab", "u[i]*v[i]"),
        "D3Dist": ("ab", "(u[i]-v[i])*(u[i]-v[i])"),
        "D3DistSqr": ("ab", "(u[i]-v[i])*(u[i]-v[i])"),
    }
    for number, (name, (inputs, expr)) in enumerate(vectors.items(), 1510):
        decl = re.search(r"public _extern _D3_\w+ (F64 |CD3 \*)"+name+r"\(([^)]*)\);", entries)
        assert decl, name
        args = decl[2].split(",")
        mask = sum(1 << i for i,arg in enumerate(args) if arg.strip().startswith("F64 "))
        scalar = int(decl[1] == "F64 ")
        least = sum("=" not in arg for arg in args)
        library.append(f'{{"{name}",{number},{least},{len(args)},0,{mask},{scalar}}},')
        lines = [f"case {number}: {{"]
        for vec, arg in zip("uv", inputs):
            lines += [f"F64 {vec}[3];U8 *src_{vec}=checked({arg},24,0);",
                      f"if(!src_{vec})return 0;memcpy({vec},src_{vec},24);"]
        if scalar:
            lines.append(f"F64 q=0;for(int i=0;i<3;i++)q+={expr};")
            val = "__builtin_sqrt(q)" if name in ("D3Norm","D3Dist") else "q"
            lines.append(f"return realBits({val});")
        else:
            lines.append("F64 out[3];U8 *dst=checked(a,24,1);if(!dst)return 0;")
            if name == "D3Equ":
                lines.append("F64 xyz[3]={realValue(b),realValue(c),realValue(d)};")
            if name == "D3Unit":
                lines.append("F64 len=__builtin_sqrt(u[0]*u[0]+u[1]*u[1]+u[2]*u[2]);")
            lines.append("for(int i=0;i<3;i++){")
            if name == "D3Cross":
                lines.append("int j=(i+1)%3,k=(i+2)%3;")
            lines.append(f"out[i]={expr};}} memcpy(dst,out,24);return a;")
        calls.append("\n".join(lines+["}"]))
    save("mathmore", "\n".join(code) + "\n")
    save("mathmorelib", "\n".join(library) + "\n")
    save("mathmorecalls", "\n".join(calls) + "\n")


lower_mathmore()
