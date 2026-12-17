"""Retarget the lecture's code output at build time, using only its source grammar."""

FILE = "Demo/Lectures/MiniCompiler.HC"


def lower(f, s):
    if f.name=="Parse":
        # Preserve each source dispatch, nested call and precedence result.
        # None of the original instruction templates are compiled.
        s="{\n"+s[s.index("  I64 i;"):]
        ops={"TK_NUM": "0x42,i", "TK_EOF": "0x0B",
             "OP_MUL": "0x7E", "OP_DIV": "0x7F",
             "OP_ADD": "0x7C", "OP_SUB": "0x7D"}
        for arm,op in ops.items():
            a=s.index("case "+arm+":")+len(arm)+6
            if arm.startswith("OP_"):
                a=s.index(";",s.index("PrsTerm(",a))+1
            b=s.index("*_dst=dst;",a)
            s=s[:a]+f"""
      if (!(dst=PortWasmScalar(dst,{op}))) throw('Wasm');
      """+s[b:]
        assert s.count("PortWasmScalar")==6 and "dst++" not in s
        return s
    if f.name=="Main":
        # Address arithmetic operates only on a checked guest code buffer.
        # The final immutable Wasm module goes through the ordinary Call ABI.
        s=s[:s.index("  //Fixed size")]+"""  I64 i;
  U8 *module;
  code=MAlloc(512);
  if (!code) throw('Memory');

"""+s[s.index("  while (TRUE)"):]
        s=s.replace("      dst=code;","      module=NULL;")
        s=s.replace("PrsTerm(&src2,&dst,PREC_PAREN);","""if (StrLen(src)>96 || !(dst=PortWasmScalar(code,0))) throw('Limit');
        PrsTerm(&src2,&dst,PREC_PAREN);""")
        a=s.index("Un(code,")
        b=s.index('"$$LTBLUE$$Answer:',a)
        s=s[:a]+r'''if (!(module=PortWasmScalar(code,256,dst))) throw('Wasm');
        "WebAssembly (%d bytes)\n",dst-code;
        for (i=0;i<dst-code;i++) "%02X ",code[i];
        "\n";
        '''+s[b:]
        s=s.replace("Call(code)", "Call(module)")
        return s.replace("      Free(src);","      if (module) Free(module);\n      Free(src);",1)
    assert f.name in ("Lex","PrsTerm")
    return s
