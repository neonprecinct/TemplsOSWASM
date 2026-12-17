"""Lower TempleOS 5.03 strings to the single-module Wasm32 ABI.

Assembly routines and intrinsics are separately implemented in stringlib.h.
Only routines using their actual HolyC bodies are counted as source ports.
"""

import json


def lower_strings():
    body, ports, defs, calls, defaults = [], {}, [], [], []
    A, B, SC, PR, DS = (
        "Kernel/" + s for s in ("StrA", "StrB", "StrScan", "StrPrint", "BlkDev/DskStrA")
    )

    def source(unit, name):
        ports.setdefault(unit, []).append(name)
        return "static " + fn(unit, name)

    def add(text):
        body.append(text)

    def emit(name, n, expr, optional=(), void=False):
        i = 400 + len(defs)
        defs.append(f'{{"{name}",{i},{n},{n+len(optional)},{int(void)}}},')
        calls.append(
            f"case {i}: " + (expr if expr.startswith("{") else f"return {expr};")
        )
        for j, val in enumerate(optional, n):
            if val:
                defaults.append(
                    f"if(built[j].id=={i} && n=={j}){{integer({val});n++;}}"
                )

    # Keep data byte-for-byte as 16 U32 values per character class.
    kernel = Path("T/Kernel/KernelA.HH").read_text("latin1")
    constants = re.findall(
        r"^#define\s+((?:CH_|SUF_|SFF_|LMF_|PRTF_)\w+|STR_LEN|CDIR_FILENAME_LEN|RS_ATTR_COMPRESSED|RS_ATTR_CONTIGUOUS)\s+(0x[\da-fA-F]+|\d+)\b",
        kernel,
        re.M,
    )
    names = [f'{{"{k}",{v}}},' for k, v in constants]
    names.append('{"SFG_WHOLE_LABELS",6},')
    save("stringlibnames", "\n".join(names) + "\n")
    maps = re.findall(r"(char_bmp_\w+)\[16\]=\s*(\{[^}]+\})", src(A))
    assert len(maps) == 17
    save(
        "stringlibmaps",
        "\n".join(
            f"#define {k} {v}"
            for k, v in constants
            if not k.startswith("CH_") or k in ("CH_SPACE", "CH_SHIFT_SPACE")
        )
        + "\nstatic const U32 strMaps[][16]={\n"
        + ",\n".join(val for name, val in maps)
        + "\n};\n",
    )
    # Defaults in mounted HolyC use the very same read-only character
    # table as an explicit argument. Derive both orders from Kernel/StrA.
    save("stringmapnames", ",\n".join('"' + name + '"' for name, _ in maps))
    indexes = {k: i for i, (k, v) in enumerate(maps)}

    def bitmaps(text):
        return re.sub(
            r"Bt\((char_bmp_\w+),",
            lambda m: "bitmapBit(strMaps[" + str(indexes[m[1]]) + "],",
            text,
        )

    add(source(A, "LstSub"))
    add(source(A, "LstMatch").replace("flags=0", "flags"))
    add(source(A, "Spaces2Tabs"))
    s = bitmaps(source(A, "StrUtil"))
    s = re.sub(r"'(.)'<=ch<='(.)'", r"'\1'<=ch && ch<='\2'", s)
    add(s)
    # Skip the after-label test on a rejected prefix, since it no longer
    # points at the match. This keeps the read within the terminating NUL.
    s = bitmaps(source(A, "StrFind")).replace("flags=0", "flags")
    s = s.replace(
        "if (haystack_str && flags & SFF_WHOLE_LABELS_AFTER",
        "if (!cont && haystack_str && flags & SFF_WHOLE_LABELS_AFTER",
    )
    add(s)
    s = (
        source(B, "Tabs2Spaces")
        .replace("StrLen(src)<<1+2", "(StrLen(src)<<1)+2")
        .replace("MAlloc(l),*tmp;", "MAlloc(l,NULL),*tmp; if(!dst)return NULL;")
    )
    s = s.replace(
        "tmp=MAlloc(l<<1);", "tmp=MAlloc(l<<1,NULL); if(!tmp){Free(dst);return NULL;}"
    ).replace("MemCpy(", "memcpy(")
    add(s)
    s = source(B, "ScaleIndent").replace(
        "col=Round(indent_scale_factor*col);",
        """F64 scaled=indent_scale_factor*col;
  if(!(scaled>=0 && scaled<=0x7fffffff))return NULL;
  col=(I64)__builtin_nearbyint(scaled);""",
    )
    s = s.replace(
        "col/8+col&7+1);", "col/8+(col&7)+1,NULL); if(!dst)return NULL;"
    ).replace("StrCpy(dst2,src)", "StrCpy((char*)dst2,(char*)src)")
    add(s)
    s = source(B, "MStrUtil").replace("scale_factor=0", "scale_factor")
    s = (
        s.replace("StrNew(src)", "StrNew(src,NULL)")
        .replace("StrNew(dst)", "StrNew(dst,NULL)")
        .replace("StrUtil(dst,flags);", "if(!dst)return NULL;\n  StrUtil(dst,flags);")
        .replace("dst=tmp;", "dst=tmp; if(!dst)return NULL;")
    )
    add(s)
    s = (
        source(B, "ScanFlags")
        .replace(
            "MAlloc(StrLen(src)+1);", "MAlloc(StrLen(src)+1,NULL); if(!buf)return;"
        )
        .replace("LstMatch(buf,lst)", "LstMatch(buf,lst,0)")
    )
    s = (
        s.replace("LBts(_dst_flags,i)", "bitChange((U32)_dst_flags,i,1)")
        .replace("LBtr(_dst_flags,i)", "bitChange((U32)_dst_flags,i,2)")
        .replace("throw('ScanFlag');", "strFail();return;")
    )
    add(s)
    s = (
        source(B, "StrPrintFlags")
        .replace("Bsf(flags)", "__builtin_ctzll(flags)")
        .replace("Btr(&flags,i);", "flags&=(U64)flags-1;")
    )
    add(
        s.replace(
            'CatPrint(dst,"+%z",i,lst);',
            "if(!strFlagAppend(dst,LstSub(i,lst)))return NULL;",
        )
    )

    s = (
        bitmaps(source(SC, "Str2I64"))
        .replace("radix=10,U8 **_end_ptr=NULL", "radix,U8 **_end_ptr")
        .replace("I64 ch,res=0", "I64 ch; U64 res=0")
    )
    s = re.sub(r"('0'|'A'|2)<=(ch|radix)<=", r"\1<=\2 && \2<=", s)
    add(s)
    s = bitmaps(source(SC, "Str2F64")).replace("_end_ptr=NULL", "_end_ptr")
    s = s.replace("I64 i,j,k,ch;", "U64 i; I64 j,k,ch;").replace(
        "j=j*10+ch-'0';", "j=j>1000000000?1000000000:j*10+ch-'0';"
    )
    s = (
        s.replace('src-1,"inf",3', 'src-1,(U8*)"inf",3')
        .replace("d=\xec;", "d=__builtin_inf();")
        .replace("*src=='\xec'", "ch==0xec")
    )
    add(s)
    s = (
        source(SC, "Str2Date")
        .replace("CDate res=0", "CDate res={0}")
        .replace("SUF_TO_UPPER)", "SUF_TO_UPPER,0)")
        .replace("*v=StrNew(src)", "*v=src?StrNew(src,NULL):NULL")
        .replace("*ptr=src;", "*ptr=src;\n  if(!v){Free(src);return res;}")
    )
    s = (
        s.replace('StrNCmp(ptr,"', 'StrNCmp(ptr,(U8*)"')
        .replace('StrFirstRem(ptr,"/",v)', 'StrFirstRem((char*)ptr,"/",(char*)v)')
        .replace("StrOcc(ptr,", "StrOcc((char*)ptr,")
    )
    s = (
        s.replace("Str2I64(ptr,,", "Str2I64(ptr,10,")
        .replace("Str2I64(v)", "Str2I64(v,10,NULL)")
        .replace("Str2I64(ptr)", "(U32)Str2I64(ptr,10,NULL)")
    )
    s = s.replace("ds.year<100", "(U64)ds.year<100").replace(
        "res=Struct2Date(&ds);",
        "if(ds.mon<1||ds.mon>12||ds.day_of_mon<1||ds.day_of_mon>31||(U64)ds.year>9999){Free(src);Free(v);return res;}\n    res=Struct2Date(&ds);",
    )
    s = (
        s.replace("res+=Now+local_time_offset;", "res.raw+=fileNow();")
        .replace("Now+local_time_offset", "(CDate){.raw=fileNow()}")
        .replace("return res-local_time_offset;", "return res;")
    )
    add(s)
    # Guest varargs are eight-byte slots even for pointers. Preserve the
    # source scanner's delimiter, width, precision, and assignment logic.
    s = source(SC, "StrScan").replace("U8 *fmt,...)", "U8 *fmt,I64 argc,I64 *argv)")
    s = (
        s.replace("U8 *buf,*ptr,**pptr;", "U8 *buf=NULL,*ptr,*end=src+StrLen(src);")
        .replace("*i_ptr", "i_ptr")
        .replace("F64 *d_ptr;", "I64 d_ptr;")
    )
    s = s.replace("throw('Scan');", "goto failure;").replace(
        "'0'<=*fmt<='9'", "'0'<=*fmt && *fmt<='9'"
    )
    s = s.replace("len=len*10+", "if(len>0x7fffffff)goto failure;else len=len*10+")
    s = s.replace(
        "dec_len=dec_len*10+",
        "if(dec_len>0x7fffffff)goto failure;else dec_len=dec_len*10+",
    )
    s = s.replace("ch=*fmt++;", "ch=*fmt++; if(!ch)goto failure;")
    s = s.replace(
        "buf=MAlloc(len+1);",
        "if(len<0||len>end-src)goto failure;\n        buf=MAlloc(len+1,NULL); if(!buf)goto failure;",
    )
    s = s.replace(
        "src++;\n\tfmt++;", "if(src==end)goto failure;\n\tsrc++;\n\tfmt++;"
    ).replace(
        "} else\n      src++;",
        "} else if(src<end)\n      src++;\n    else goto failure;",
    )
    s = s.replace(
        "pptr=argv[cur_arg++];\n\t    StrCpy(*pptr,buf);",
        "if(!scanPutString(argv[cur_arg++],buf,len))goto failure;",
    )
    s = s.replace(
        "\t    ptr=argv[cur_arg++];",
        "\t    ptr=checked(argv[cur_arg++],1,1); if(!ptr)goto failure;",
    )
    s = s.replace(
        "i_ptr=LstMatch(buf,argv[cur_arg++]);",
        "memoryAccess(MEM_UPDATE,i_ptr,8,LstMatch(buf,checkedList(argv[cur_arg++]),0),'=',0);",
    )
    s = s.replace(
        "i_ptr=DefineMatch(buf,argv[cur_arg++]);",
        "memoryAccess(MEM_UPDATE,i_ptr,8,DefineMatch(buf,(U8*)literal(argv[cur_arg++]),0),'=',0);",
    )
    for token, expr in [
        ("Str2I64(buf)", "Str2I64(buf,10,NULL)"),
        ("Str2I64(buf,16)", "Str2I64(buf,16,NULL)"),
        ("Str2I64(buf,2)", "Str2I64(buf,2,NULL)"),
        ("Str2Date(buf)", "Str2Date(buf).raw"),
    ]:
        s = s.replace(
            "i_ptr=" + token + ";", f"memoryAccess(MEM_UPDATE,i_ptr,8,{expr},'=',0);"
        )
    s = s.replace(
        "*d_ptr=Str2F64(buf);",
        "memoryAccess(MEM_UPDATE,d_ptr,8,realBits(Str2F64(buf,NULL)),'=',0);",
    )
    s = s.replace(
        "Free(buf);", "Free(buf);buf=NULL; if(memoryFault)return NULL;"
    ).replace("return src;", "return src;\nfailure: Free(buf);strFail();return NULL;")
    add(s)

    # File-name strings reuse the ported DskStrA primitives.
    s = (
        source(DS, "ExtChg")
        .replace("U8 *", "char *")
        .replace("res=MAlloc(", "res=(char*)MAlloc(")
        .replace(
            "StrLen(extension)+1);", "StrLen(extension)+1,NULL);if(!res)return NULL;"
        )
    )
    add(
        s.replace("FileExtRem(res);", "FileExtRem(res,NULL);").replace(
            'CatPrint(res,".%s",extension)', "addSuffix(res,extension)"
        )
    )
    add(source(DS, "FileAttr").replace("U8 *", "char *").replace("attr=0", "attr"))
    add(bitmaps(source(DS, "FileNameChk")))
    s = (
        source(DS, "ToggleZorNotZ")
        .replace("IsDotZ(name)", "IsDotZ((char*)name)")
        .replace("StrNew(name);", "StrNew(name,NULL);if(!res)return NULL;")
    )
    add(
        s.replace(
            'res=MStrPrint("%s.Z",name);',
            '{res=MAlloc(StrLen(name)+3,NULL);if(!res)return NULL;StrCpy((char*)res,(char*)name);addSuffix((char*)res,"Z");}',
        )
    )
    s = (
        source(PR, "SPutChar")
        .replace(
            "buf=MAlloc(i<<1+1);",
            "buf=MAlloc((i<<1)+1,NULL);if(!buf){strFail();return;}",
        )
        .replace("MemCpy(", "memcpy(")
    )
    add(s)
    for name in ["MPrintQ", "MPrintq"]:
        s = (
            bitmaps(source(PR, name))
            .replace("MAlloc(STR_LEN);", "MAlloc(STR_LEN,NULL);if(!buf)return NULL;")
            .replace("'$$'", "'$'")
        )
        s = s.replace(
            'StrPrint(buf2,"\\\\x%02X",ch);',
            r"buf2[0]='\\';buf2[1]='x';*StrPrintHex(buf2+2,ch,2)=0;",
        )
        s = s.replace(chr(92) + chr(96), chr(96))
        s = (
            s.replace("i=i<<4+ch1", "i=(i<<4)+ch1")
            .replace("start:", "")
            .replace("end:", "after_escape:")
        )
        if name == "MPrintq":
            s = s.replace(
                "break;\n\t      case", "goto after_escape;\n\t      case"
            ).replace(
                "break;\n\t    after_escape:", "goto after_escape;\n\t    after_escape:"
            )
        add(
            s.replace(
                "return buf;", "if(memoryFault){Free(buf);return NULL;}\n  return buf;"
            )
        )
    for name, pattern in [("MPrintTime", "00:00:00"), ("MPrintDate", "00/00/00")]:
        s = source(PR, name).replace("cdt+local_time_offset", "cdt")
        fields = re.search(r'MStrPrint\("[^"]+",(.*)\);', s)[1].split(",")
        s = (
            s[: s.index("  return MStrPrint")]
            + f'  U8 *p=StrNew((U8*)"{pattern}",NULL); if(!p)return NULL;\n'
        )
        for i, x in enumerate(fields):
            s += f"  digits((char*)p+{i*3},{x},2,10);\n"
        add(s + "  return p;\n}")
    save("stringlib", "\n".join(body) + "\n")
    Path("string-ports.json").write_text(
        json.dumps({k: " ".join(v) for k, v in ports.items()}, indent=2) + "\n"
    )

    # svc passes six slots, defaulting omitted trailing arguments to zero.
    emit("Str2I64", 1, "numberFromString(a,b,c,FALSE)", (10, 0))
    emit("Str2F64", 1, "numberFromString(a,0,b,TRUE)", (0,))
    emit("Str2Date", 1, "Str2Date((U8*)literal(a)).raw")
    emit("StrScan", 2, "scanCall(a,b,(I64[]){c,d,e,f})", (0,) * 4)
    emit("ScaleIndent", 2, "(U32)ScaleIndent((U8*)literal(a),strReal(b))")
    emit("MStrUtil", 2, "(U32)MStrUtil((U8*)literal(a),b,strReal(c))", (0,))
    emit("StrUtil", 2, "{U8*p=modifiedString(a);return p?(U32)StrUtil(p,b):0;}")
    emit("Tabs2Spaces", 1, "(U32)Tabs2Spaces((U8*)literal(a))")
    emit(
        "Spaces2Tabs",
        2,
        """{U8*s=(U8*)literal(b);
      if(memoryFault)return 0;
      I64 n=StrLen(s)+1;
      U8*p=checked(a,n,1);
      if(!p||(a!=b&&overlaps(a,n,b,n)))return strFail();
      return Spaces2Tabs(p,s);}""",
    )
    emit("StrICmp", 2, "StrICmp((U8*)literal(a),(U8*)literal(b))")
    emit("StrNCmp", 3, "strCounted(a,b,c,FALSE)")
    emit("StrNICmp", 3, "strCounted(a,b,c,TRUE)")
    for name in ("StrMatch", "StrIMatch", "StrFind"):
        tail = ",c" if name == "StrFind" else ""
        emit(
            name,
            2,
            f"(a&&b)?(U32){name}((U8*)literal(a),(U8*)literal(b){tail}):0",
            (0,) if tail else (),
        )
    for j, mode in enumerate(("First", "Last")):
        emit("Str" + mode + "Occ", 2, f"(U32)Str{mode}Occ(literal(a),literal(b))")
        emit("Str" + mode + "Rem", 2, f"removeToken(a,b,c,{j})", (0,))
    emit("StrPrintHex", 3, "{U8*p=checked(a,c,1);return p?(U32)StrPrintHex(p,b,c):0;}")
    emit("LstMatch", 2, "LstMatch((U8*)literal(a),checkedList(b),c)", (0,))
    emit("LstSub", 2, "(U32)LstSub(a,checkedList(b))")
    emit("ScanFlags", 3, "flagCall(a,b,c,TRUE)", void=True)
    emit("StrPrintFlags", 3, "flagCall(a,b,c,FALSE)")
    for name in ["MPrintQ", "MPrintq"]:
        emit(name, 2, f"(U32){name}((U8*)literal(a),b)")
    for name in ["MPrintTime", "MPrintDate"]:
        emit(name, 1, f"(U32){name}((CDate){{.raw=a}})")
    emit("FileExtDot", 1, "(U32)FileExtDot(literal(a))")
    emit("FileExtRem", 1, "removeToken(a,0,b,2)", (0,))
    emit("FileNameChk", 1, "FileNameChk((U8*)literal(a))")
    emit("FileAttr", 1, "FileAttr(literal(a),b)", (0,))
    emit("ToggleZorNotZ", 1, "(U32)ToggleZorNotZ((U8*)literal(a))")
    emit("ExtChg", 2, "(U32)ExtChg(literal(a),literal(b))")
    emit(
        "ExtDft",
        2,
        """{char *src=literal(a),*ext=literal(b);
      char *p=(char*)MAlloc(StrLen(src)+StrLen(ext)+2,NULL);
      if(p)ExtDft(p,src,ext);
      return (U32)p;}""",
    )
    emit("Bt", 2, "bitChange(a,b,0)")
    for locked in ["", "L"]:
        for op, suffix in enumerate("src", 1):
            emit(locked + "Bt" + suffix, 2, f"bitChange(a,b,{op})")
        emit(locked + "BEqu", 3, "bitChange(a,b,c?1:2)")
    emit("BFieldExtU32", 3, "bitField(a,b,c,0,FALSE)")
    emit("BFieldOrU32", 3, "bitField(a,b,32,c,TRUE)", void=True)
    for kind, w in zip(["U8", "U16", "U32", "I64"], [1, 2, 4, 8]):
        emit("MemSet" + kind, 3, f"typedFill(a,b,c,{w})")
        emit("Swap" + kind, 2, f"typedExchange(a,b,{w},TRUE)", void=True)
        for locked in ["", "L"]:
            emit(locked + "Xchg" + kind, 2, f"typedExchange(a,b,{w},FALSE)")
    for name, index in indexes.items():
        emit(name, 0, f"(U32)strMaps[{index}]")
    assert len(defs) <= 200
    for name, lines in [("defs", defs), ("calls", calls), ("defaults", defaults)]:
        save("stringlib" + name, "\n".join(lines) + "\n")


lower_strings()
