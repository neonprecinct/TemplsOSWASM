"""Port Kernel/StrPrint.HC's format parser and number emitters to Wasm.

The in-memory strings use direct pointers inside the module. The adapter
validates eight-byte HolyC arguments, including pointers embedded in varargs.
"""

import json


def lower_format():
    unit = "Kernel/StrPrint"
    ports = []

    def iso(name):
        ports.append(name)
        return "static " + fn(unit, name)

    def block(text, start, end):
        i = text.index(start)
        j = text.index(end, i)
        return text[i:j]

    source = src(unit)
    result = [block(source, "#define TMP_BUF_LEN", "U8 *StrPrintJoin")]
    for suffix in ["pos", "neg"]:
        name = "sys_" + suffix + "_pows_lets"
        value = re.search(name + r'="([^"]+)"', source)[1]
        result.append(
            f"static const U8 {name}[]={{" + ",".join(map(str, map(ord, value))) + "};"
        )
    # The ISO formatter uses a guest-writable temporary. The direct
    # bootstrap fallback runs before the symbol table is available.
    f = fn("Kernel/FunSeg", "StrPrintFunSeg")
    s = (
        "static "
        + f[: f.index("  I64 offset;")]
        + """  if (addr && getWorld(world.dbg[0]+OFF_dbg_fun_seg_cache,8)) {
    U8 *label=CAlloc(TMP_BUF_LEN,Fs);
    if (label) {
      isoRoutine("StrPrintFunSeg",(U32)label,addr,field_len,flags,0,0);
      memcpy(buf,label,TMP_BUF_LEN);
      buf[TMP_BUF_LEN-1]=0;
      Free(label);
      return;
    }
  }
"""
        + f[f.rindex("  if (flags&PRTF_COMMA)") :]
    )
    s = s.replace('StrCpy(buf,".")', 'StrCpy((char*)buf,".")')
    s = s.replace(
        'StrPrint(buf,"%*tX",field_len,addr)', "addressText(buf,addr,field_len)"
    )
    s = s.replace('StrPrint(buf,"%X",addr)', "addressText(buf,addr,0)")
    result.append(s)
    s = iso("OutStr")
    s = s.replace("  I64 i,j;", "  I64 i,j; if(memoryFault)return;")
    s = s.replace(
        "  if (flags&PRTF_LEFT_JUSTIFY)",
        """  if (i>FORMAT_LIMIT-(*_dst-*_buf) || len>FORMAT_LIMIT-(*_dst-*_buf)) {
    memoryFault=1;
    return;
  }
  if (flags&PRTF_LEFT_JUSTIFY)""",
    )
    result.append(s)

    s = iso("StrPrintJoin")
    setup = """  if (!fmt||memoryFault)return NULL;
  U8 *caller=dst;
  buf=MAlloc(STR_LEN,NULL);
  if(!buf)return NULL;
  _buf=&buf;
  dst=buf;
  _dst=&dst;

"""
    s = s[: s.index("  if (!fmt)")] + setup + s[s.index("  while (ch = *fmt++)") :]
    s = s.replace("  CDoc *doc;", "").replace(",old_flags,", ",")
    s = s.replace("throw('StrPrint');", "goto badFormat;").replace("'$$'", "'$'")
    s = s.replace("'0'<=*fmt<='9'", "'0'<=*fmt && *fmt<='9'")
    for var in ["len", "dec_len", "aux_fmt_num"]:
        s = s.replace(
            var + "=" + var + "*10+",
            f"if({var}>FORMAT_LIMIT)goto badFormat;else {var}={var}*10+",
        )
    s = s.replace(
        "      sp_arg:",
        """      sp_arg:
      if(memoryFault || !*fmt || len>FORMAT_LIMIT || dec_len>FORMAT_LIMIT ||
         aux_fmt_num>FORMAT_LIMIT || aux_fmt_num < -FORMAT_LIMIT)goto badFormat;
      if(len<0)len=0;
      if(dec_len<0)dec_len=0;""",
    )

    # Replace HolyC switch start:/end: blocks with ordinary C labels.
    for label in ["advanceFlag", "ownedString", "borrowedString", "repeatChars"]:
        i, part = s.split("start:", 1)
        part, j = part.split("end:", 1)
        s = i + part.replace("break;", "goto " + label + ";") + label + ":" + j
    s = s.replace(
        block(s, "  if (flags&PRTF_DOLLAR) {", "    goto ownedString;"),
        """  ptr=formatFile(argv[cur_arg++],flags&PRTF_DOLLAR);
        """,
    )
    for name in ["MPrintQ", "MPrintq", "Define"]:
        s = s.replace(
            name + "(argv[cur_arg++]", name + "((U8*)literal(argv[cur_arg++])"
        )
    for name in ["MPrintDate", "MPrintTime"]:
        s = s.replace(
            name + "(argv[cur_arg++])", name + "((CDate){.raw=argv[cur_arg++]})"
        )
    s = s.replace("ptr=argv[cur_arg++];", "ptr=(U8*)literal(argv[cur_arg++]);")
    s = s.replace(
        "LstSub(argv[cur_arg],argv[cur_arg+1])",
        "LstSub(argv[cur_arg],checkedList(argv[cur_arg+1]))",
    )
    s = s.replace(
        "DefineSub(argv[cur_arg],argv[cur_arg+1])",
        "DefineSub(argv[cur_arg],(U8*)literal(argv[cur_arg+1]))",
    )
    s = s.replace(
        "tmp_buf[0](I64)=argv[cur_arg++];", "memcpy(tmp_buf,&argv[cur_arg++],8);"
    )
    s = s.replace(
        "while (aux_fmt_num-->0)",
        "if(aux_fmt_num>0 && len>FORMAT_LIMIT/aux_fmt_num)goto badFormat;\n          while (!memoryFault && aux_fmt_num-->0)",
    )
    s = s.replace(
        block(s, "  if (!IsRaw || !_buf) {", "  cur_arg++;\n"),
        """  addressLink(tmp_buf2,tmp_buf,argv[cur_arg]);
          OutStr(tmp_buf2,_buf,_dst,len,flags);
        """,
    )
    # HolyC bitwise operators bind more tightly than addition.
    s = (
        s.replace("m(I64)", "(I64)m")
        .replace("m&15 +'0'", "(m&15)+'0'")
        .replace("m&1 +'0'", "(m&1)+'0'")
    )
    s = s.replace("ModU64(&m,", "formatMod(&m,")
    s = s.replace(
        "d=argv[cur_arg++](F64);",
        """d=realValue(argv[cur_arg++]);
          if(__builtin_isnan(d)){OutStr((U8*)"NaN",_buf,_dst,len,flags);break;}""",
    )
    s = s.replace("d==\xec", "__builtin_isinf(d)").replace("'\xec'", "0xec")
    s = s.replace("n=Log10(d);", "n=d?(I64)Log10(d):0;")
    s = s.replace("Floor(Log10(d))", "__builtin_floor(Log10(d))")
    s = s.replace("d/=Pow10I64(n);", "d=unscale10(d,n);")
    s = s.replace(
        "m=Round(d);",
        "if(!(d>=0 && d<0x1p64))goto badFormat;\n          m=(U64)__builtin_nearbyint(d);",
    )
    s = s.replace("-24<=n<=24", "n>=-24 && n<=24")
    s = s.replace(
        "i=aux_fmt_num/3;", "i=aux_fmt_num/3; if(i < -8 || i>8)goto badFormat;"
    )
    s = s.replace(
        "  while (ch = *fmt++) {", "  while (!memoryFault && (ch = *fmt++)) {"
    )
    s = s.replace(
        "  return buf;",
        """  if(memoryFault)goto badFormat;
  if(caller){
    I64 used=dst-buf;
    if(!checked((U32)caller,used,1))goto badFormat;
    memcpy(caller,buf,used);
    Free(buf);
    return caller;
  }
  return buf;
badFormat:
  Free(buf);
  memoryFault=1;
  return NULL;""",
    )
    result.append(s)
    # PrintErr and PrintWarn use the linked variadic HolyC procedures.
    for name in ["StrPrint", "CatPrint", "Print", "MStrPrint"]:
        s = iso(name).replace("U8 *fmt,...)", "U8 *fmt,I64 argc,I64 *argv)")
        s = s.replace(
            "res=StrNew(buf);", "if(!buf)return NULL;\n  res=StrNew(buf,NULL);"
        )
        s = s.replace(
            "  StrPrintJoin(dst,fmt,argc,argv);",
            "  if(!StrPrintJoin(dst,fmt,argc,argv))return NULL;",
        )
        s = s.replace("  PutS(buf);", "  if(buf)outputString(buf);")
        result.append(s)
    save("formatlib", "\n".join(result).replace("SPutChar(", "formatPut(") + "\n")
    defs, calls = [], []
    for i, name in ((1050, "MStrPrint"), (1051, "StrPrint"),
                    (1052, "CatPrint"), (1055, "StrPrintJoin")):
        dest = name in ["StrPrint", "CatPrint"]
        lo, hi = (4, 4) if name == "StrPrintJoin" else (2, 6) if dest else (1, 6)
        defs.append(f'{{"{name}",{i},{lo},{hi},0}},')
        if dest:
            check = "modifiedString(a)" if name == "CatPrint" else "checked(a,1,1)"
            expr = (
                "{U8*p="
                + check
                + ";return p?(U32)"
                + name
                + "(p,(U8*)literal(b),4,args+1):0;}"
            )
            if name == "StrPrint":
                expr = expr.replace(
                    "{U8*p=",
                    "{if(!a)return (U32)StrPrint(NULL,(U8*)literal(b),4,args+1);U8*p=",
                )
        elif name == "MStrPrint":
            expr = "return (U32)MStrPrint((U8*)literal(a),5,args);"
        else:
            expr = "return printJoinGuest(a,b,c,d);"
        calls.append(f"case {i}: " + expr)
    save("formatlibdefs", "\n".join(defs) + "\n")
    calls.append("case 1056: return printVector(a,b);")
    save("formatlibcalls", "\n".join(calls) + "\n")
    Path("format-ports.json").write_text(
        json.dumps({unit: " ".join(ports), "Kernel/FunSeg": "StrPrintFunSeg"}, indent=2)
        + "\n"
    )


lower_format()
