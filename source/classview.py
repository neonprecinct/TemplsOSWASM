"""Build the source-visible CHashClass and CMemberLst catalog from the ISO."""

from pathlib import Path
import re
from layouts import load_catalog


def emit(layouts, constants, head, cases):
    # Internal types already have live CHashClass entries, indexed in the
    # same order as internal_types_table. Keep those pointer identities.
    internal = re.findall(
        r'\{RT_\w+,\d+,"(\w+)"\}', Path("T/Compiler/CInit.HC").read_text("latin1")
    )
    assert len(internal) == constants["INTERNAL_TYPES_NUM"]
    db = load_catalog()
    records, _ = db.collect()
    names = sorted(records)
    assert records == layouts
    index = {k: -i - 1 for i, k in enumerate(internal)}
    index.update({name: i for i, name in enumerate(names)})
    classes = []
    members = []
    dims = []
    aliases = dict(
        (n, t.rstrip("i"))
        for t, n in re.findall(
            r"(?m)^(?:public\s+)?([IU](?:8|16|32|64)i?)\s+(?:class|union)\s+(\w+)",
            Path("T/Kernel/KernelA.HH").read_text("latin1"),
        )
    )
    for name in names:
        record = records[name]
        parent = db.classes[name].base
        base = records[parent]["fields"] if parent else {}
        first = len(members)
        # MemberAdd appends in declaration order and inserts larger names
        # on the left. Generate the links now for the ISO MemberFind routine.
        for key, field in record["fields"].items():
            if field is base.get(key):
                continue
            target = field["type"].rstrip("*")
            stars = field["type"].count("*")
            assert stars <= constants["PTR_STARS_NUM"]
            node = len(members)
            if node > first:
                i = first
                while True:
                    side = 6 if key > members[i][0] else 7
                    if members[i][side] < 0:
                        members[i][side] = node
                        break
                    i = members[i][side]
            shape = db.shapes[name, key]
            start, total = len(dims), 1
            for extent in reversed(shape):
                dims.append((extent, total))
                total *= extent
            # Keep the opaque U0* storage type in the public member
            # view and record the actual callback result for ABI checks.
            result, indirection = 0, -1
            if "callback" in field:
                ret = field["callback"][0]
                result, indirection = index[ret.rstrip("*")], ret.count("*")
            members.append([key, index[target], stars, field["offset"],
                            db.extents[name, key], total, -1, -1, start, len(dims),
                            result, indirection])
        raw = constants.get("RT_" + aliases.get(name, name), constants["RT_PTR"])
        classes.append([name, record["size"], first, len(members),
                        index[parent] if parent else -1, raw, int(name in aliases)])
    # OpCodes.DD is also the HolyC keyword registry. Expose only its
    # KEYWORD declarations as packed CHashGeneric records for PrsKeyWord.
    keywords = sorted((name, int(number)) for name, number in re.findall(
        r"(?m)^KEYWORD[ \t]+(\w+)[ \t]+([0-9]+);",
        Path("T/Compiler/OpCodes.DD").read_text("latin1")))
    # Only the portable subset with implemented Wasm semantics is visible.
    # PrsFunCall reads the original argument chain and Ff_INTERNAL flag.
    portable = set("""
        FS GS BSF BSR BT BTS BTR BTC LBTS LBTR LBTC TOUPPER STRLEN
        QUE_INIT QUE_INS QUE_INS_REV QUE_REM
        ATAN ABS ABS_I64 COS MAX_I64 MAX_U64 MIN_I64 MIN_U64 MOD_U64
        SIGN_I64 SIN SQR SQR_I64 SQR_U64 SQRT SWAP_I64 SWAP_U16 SWAP_U32
        SWAP_U8 TAN TO_BOOL TO_F64 TO_I64
    """.split())
    text = Path("T/Kernel/KernelB.HH").read_text("latin1")
    intrinsics, arguments = [], []
    for op, result, ptr, name, params in re.findall(
        r"(?m)^public _intern IC_(\w+)\s+(\w+)\s+(\**)(\w+)\(([^()]*)\);", text
    ):
        if op not in portable:
            continue
        portable.remove(op)
        first = len(arguments)
        for param in params.split(",") if params else ():
            typ, stars, tag = re.fullmatch(r"(\w+)\s+(\**)(\w+)", param.strip()).groups()
            arguments.append((tag, index[typ], len(stars), 0, 0))
        intrinsics.append((name, "IC_"+op, index[result], len(ptr), first, len(arguments)-first))
    assert not portable
    # The ISO parser handles externs (including default arguments) using
    # the same CHashFun layout. Limit the bridge to checked synchronous
    # services, with exact signatures supplied by KernelB and KernelC.
    external = set("""
        StrOcc StrCmp StrCpy StrFind StrFirstOcc StrFirstRem StrICmp
        StrIMatch StrLastOcc StrLastRem StrMatch StrNCmp StrNICmp
        StrUtil Tabs2Spaces Spaces2Tabs WildMatch MStrUtil ScaleIndent
        LstMatch LstSub Str2I64 Str2F64
        StrNew AStrNew MAlloc CAlloc AMAlloc ACAlloc Free MSize MSize2 MAllocIdent AMAllocIdent
        MemCmp MemCpy MemSet MemSetI64 MemSetU16 MemSetU32 MemSetU8
        FileRead FileWrite FileNameChk FileNameAbs ExtDft Print PutChars
        HashTableDel HashTableNew HashAdd HashAddAfter HashSrcFileSet HashTypeNum HashFind HashSingleTableFind MemberFind MemberMetaFind MemberMetaData
        CmpCtrlNew CmpCtrlDel CmpCtrlSize Lex LexGetChar LexSkipEol LexFirstRem
        LexPush LexPopRestore LexPopNoRestore LexExpression2Bin LexExpression
        LexExpressionI64 LexExpressionF64 Call ExePutS2 StreamPrint GetOption
        MStrPrint DocNew DocDel DocPrint DocWrite DocPutLine DocSize DocLoad DocBinsValidate Doc2PlainText Cd QSortI64 QSort
        Arg Ceil Exp Floor Ln Log10 Log2 Pow Pow10 Round Sign Trunc
        ClampI64 Clamp Max Min Pow10I64 Rand RandU16 RandU32 RandU64 RandI16 RandI32 RandI64
        BEqu LBEqu BFieldExtU32 BFieldOrU32 throw DefineLstLoad DefineMatch
        FixSet IsRaw PutFileLink AdamErr PrintWarn PrintErr Raw Caller FlushMsgs Dbg
        QueDel LinkedLstDel LinkedLstSize HashDel
        QueVectU8New QueVectU8Put QueVectU8Get QueVectU8Del
        LastFun StrPrintJoin DirFile DirCur IsDbgMode RawDr GetStr
        ExeCmdLine ExtChg
    """.split())
    text += "\n" + Path("T/Kernel/KernelC.HH").read_text("latin1")
    text += "\n" + Path("T/Compiler/CompilerB.HH").read_text("latin1")
    # CmdLinePmt uses the kernel's private RawDr declaration.
    rawdr, = re.findall(r"(?m)^extern U0 RawDr\(CTask \*task=NULL\);", text)
    text += "\npublic " + rawdr
    # The saved compiler gets the same checked Wasm instruction listing
    # service as the interactive compiler, with explicit input types.
    import compilerunits
    for name,signature in compilerunits.SAVED_SERVICES.items():
        external.add(name)
        text += "\npublic extern " + signature + ";"
    # CExcept passes both DocPutLine arguments as declared in CExts.
    # Adam's implementation additionally allows an omitted doc argument.
    ext = Path("T/Compiler/CExts.HC").read_text("latin1")
    decl, = re.findall(r"(?m)^import (CDocEntry \*DocPutLine\([^()]*\));", ext)
    assert "public " + decl.replace("*doc,", "*doc=NULL,") in Path("T/Adam/DolDoc/DocPutS.HC").read_text("latin1")
    text += "\npublic extern " + decl + ";"
    # Lex.HC consumes DolDoc declarations from CExts. A missing or
    # incompatible source signature must not resolve to a service.
    for name, unit in (("DocSize","DocNew"), ("DocLoad","DocFile"),
                       ("DocBinsValidate","DocBin"), ("Doc2PlainText","DocPlain")):
        decl, = re.findall(rf"(?m)^import (\w+ \**{name}\([^()]*\));", ext)
        definition=Path(f"T/Adam/DolDoc/{unit}.HC").read_text("latin1")
        assert re.search(r"(?m)^(?:public )?"+re.escape(decl)+r"$",definition), decl
        text += "\npublic extern " + decl + ";"
    # These public routines are declared at their definitions in Adam.
    for source in ("DocNew","DocFile","DocPutS"):
        doc = Path(f"T/Adam/DolDoc/{source}.HC").read_text("latin1")
        for signature in re.findall(r"(?m)^public (\w+ \**Doc(?:New|Del|Write|Print)\([^()]*\))",doc):
            text += "\npublic extern " + signature + ";"
    # A comparator is a single callback word at the checked Wasm boundary.
    # Require the precise original signature before lowering this parameter.
    text, n = re.subn(r"(public extern U0 QSortI64\(I64 \*base,I64 num,\s*)"
                      r"I64 \(\*fp_compare\)\(I64 e1,I64 e2\)", r"\1U0 *fp_compare", text)
    assert n==1
    text, n = re.subn(r"(public extern U0 QSort\(U8 \*base,I64 num,\s*I64 width,\s*)"
                      r"I64 \(\*fp_compare\)\(U8 \*e1,U8 \*e2\)", r"\1U0 *fp_compare", text)
    assert n==1
    for result, ptr, name, params in re.findall(
        r"(?m)^public (?:_extern \w+|extern)\s+(\w+)\s+(\**)(\w+)\(([^()]*)\);", text
    ):
        if name not in external:
            continue
        external.remove(name)
        first = len(arguments)
        variadic = params.endswith(",...")
        for param in params.removesuffix(",...").split(",") if params else ():
            typ, stars, tag, default = re.fullmatch(
                r"(\w+)\s+(\**)(\w+)(?:=(NULL|FALSE|\d+))?", param.strip()
            ).groups()
            value = int(default) if default and default not in ("NULL","FALSE") else 0
            arguments.append((tag, index[typ], len(stars), int(default is not None), value))
        intrinsics.append((name, -2 if variadic else -1, index[result], len(ptr), first, len(arguments)-first))
        if variadic:
            # PrsDotDotDot appends two MLF_DOT_DOT_DOT members after
            # the fixed argument count, including an argv[127] extent.
            arguments.extend((tag, index["I64"], 0, 0, 0) for tag in ("argc", "argv"))
    assert not external, external
    # Trusted build declarations, available only inside a source-checked
    # compiler project pass. Ordinary CCmpCtrl lookup is unchanged.
    public={row[0] for row in intrinsics}
    private={}
    body="\n".join(x['body'] for x in cases if x['file'].startswith('Compiler/'))
    needed=set(re.findall(r'\b[A-Za-z_]\w*',body))
    candidates=[(x['id']+1,x['body'].split('{',1)[0].strip()) for x in cases
                if x['name'] in needed and x['file'].startswith(('Kernel/','Compiler/')) and x['body']]
    candidates.extend((-1,t) for t in (
        'U0 HashAddAfter(CHash *tmph,CHash *pred,CHashTable *table)',
        'I64 PortWasmJoin(CCmpCtrl *cc,I64 phase,I64 header=0,I64 bytes=0)',
        'I64 PortWasmGroup(CCmpCtrl *cc,I64 phase)',
        'I64 PortWasmLine(I64 cc,I64 line,I64 flags=0)',
        'I64 PortFunHeader(I64 name,I64 file,I64 mode=0)',
        'I64 PortBodySize(I64 n=0)',
        'I64 PortProject(I64 path,I64 target,I64 mode,I64 arg=0,I64 flags=0)',
        'I64 PortStream(CCmpCtrl *cc,I64 mode)',
        'I64 PortEmitIC(CCmpCtrl *cc,I64 arg,I64 flags)',
        'I64 PortWasmName(I64 n)',
        'I64 PortParseStmt(CCmpCtrl *cc,I64 *ty,I64 flags)',
    ))
    for entry,decl in candidates:
        m=re.fullmatch(r'(\w+)\s+(\**)\s*(\w+)\(([^()]*)\)',decl)
        if not m: continue
        result,ptr,name,params=m.groups()
        if name in public or name in private or result not in index: continue
        var=params.endswith(',...')
        args=[]
        for param in params.removesuffix(',...').split(',') if params else ():
            val=re.fullmatch(r'(\w+)\s+(\**)(\w+)(=0)?',param.strip())
            if not val or val[1] not in index: break
            args.append((val[3],index[val[1]],len(val[2]),int(bool(val[4])),0))
        else:
            if len(args)>16:continue
            private[name]=entry
            first=len(arguments)
            arguments.extend(args)
            intrinsics.append((name,-2 if var else -1,index[result],len(ptr),first,len(args)))
            if var:arguments.extend((tag,index['I64'],0,0,0) for tag in ('argc','argv'))
    intrinsics.sort()
    intrinsics=[(*row,private.get(row[0],0)) for row in intrinsics]
    head.append(f"#define GUEST_VARARGS_FLAG {1 << constants['Ff_DOT_DOT_DOT']}")
    head.append(f"#define GUEST_ARGV_FLAG {constants['MLF_DOT_DOT_DOT']}")
    head.append(f" U8 argv_dim[{records['CArrayDim']['size']}];")
    head.append("#define GUEST_EXTERNAL_SLOTS 48")
    head.append(" U8 external_refs[GUEST_EXTERNAL_SLOTS][8];")
    head.append(f" U8 internal_funs[{len(intrinsics)}][{records['CHashFun']['size']}];")
    head.append(f" U8 internal_args[{len(arguments)}][{records['CMemberLst']['size']}];")
    head.append(f"#define GUEST_INTRINSIC_TYPE {constants['HTT_FUN']}")
    head.append(f"#define GUEST_INTRINSIC_FLAG {1 << constants['Ff_INTERNAL']}")
    head.append(f"#define GUEST_EXTERN_FLAG {1 << constants['Cf_EXTERN']}")
    head.append(f"#define GUEST_DEFAULT_FLAG {constants['MLF_DFT_AVAILABLE']}")
    for name, field in records["CHashFun"]["fields"].items():
        head.append(f"#define OFF_meta_fun_{name} {field['offset']}")
    head.append(f"#define GUEST_GLOBAL_SIZE {records['CHashGlblVar']['size']}")
    head.append(f"#define GUEST_DIM_SIZE {records['CArrayDim']['size']}")
    head.append(f"#define GUEST_GLOBAL_ARRAY {constants['GVF_ARRAY']}")
    head.append(f"#define GUEST_GLOBAL_IMPORT {constants['GVF_IMPORT']}")
    head.append(f"#define GUEST_GLOBAL_FUN {constants['GVF_FUN']}")
    head.append(f"#define GUEST_KEYWORD_TYPE {constants['HTT_KEYWORD']}")
    head.append(f" U8 keyword_records[{len(keywords)}][{records['CHashGeneric']['size']}];")
    for prefix, key in (("gv", "CHashGlblVar"), ("kw", "CHashGeneric"), ("mm", "CMemberLst"), ("dim", "CArrayDim")):
        for name, field in records[key]["fields"].items():
            head.append(f"#define OFF_meta_{prefix}_{name} {field['offset']}")
    head.append(f"#define GUEST_CLASS_TYPE {constants['HTT_CLASS']}")
    head.append(f" U8 class_records[{len(classes)}][PTR_STARS_NUM+1][{records['CHashClass']['size']}];")
    head.append(f" U8 member_records[{len(members)}][{records['CMemberLst']['size']}];")
    head.append(f" U8 member_dims[{len(dims)}][{records['CArrayDim']['size']}];")
    lines = ["static const struct {I64 cnt, total;} guestDimData[]={"]
    lines += [f" {{{n},{total}}}," for n, total in dims]
    lines.append("};")
    for key, data, fields in [
        ("Class", classes, "size,first,end,base,raw,forward"),
        ("Keyword", keywords, "number"),
        ("Internal", intrinsics, "op,result,stars,first,argc,project"),
        ("Argument", arguments, "type,stars,optional,value"),
        ("Member", members, "type,stars,offset,size,count,left,right,dim0,dim1,callbackResult,callbackStars")
    ]:
        width = 1 + max(len(row[0]) for row in data)
        head.append(f" U8 {key}Names[{len(data)}][{width}];")
        lines.append(f"typedef struct {{const char *name; int {fields};}} Guest{key}Meta;")
        lines.append(f"static const Guest{key}Meta guest{key}Data[]={{")
        for name, *values in data:
            name = "".join(ch if ch.isascii() else f"\\{ord(ch):03o}" for ch in name)
            lines.append(' {"' + name + '",' + ",".join(map(str, values)) + "},")
        lines.append("};")
    # System names in _extern and instruction numbers in _intern select
    # already implemented HolyC symbols. No instruction encodings or host
    # addresses are present. Unsupported names stay unresolved at use.
    imports = []
    for path in ("Kernel/KernelB", "Kernel/KernelC", "Compiler/CompilerB"):
        unit = Path("T", path + ".HH").read_text("latin1")
        unit = re.sub(r"//[^\n]*|/\*.*?\*/", " ", unit, flags=re.S)
        for kind, symbol, result, ptr, name, tail in re.findall(
                r"\b(_extern|_intern)\s+(\w+)\s+(\w+)\s+(\**)(\w+)\s*([^;]*);", unit):
            opcode = constants[symbol] if kind == "_intern" else -1
            args = []
            if tail.startswith("(") and tail.endswith(")"):
                args = [x.strip() for x in tail[1:-1].split(",") if x.strip()]
            variadic = int(bool(args) and args[-1] == "...")
            if variadic:
                args.pop()
            count = len(args) if tail.startswith("(") else -1
            params = []
            for arg in args:
                m = re.fullmatch(r"(\w+)\s+(\**)(?:\w+)(?:\s*=.*)?", arg, re.S)
                params.append("".join(m.groups()) if m else "")
            types = ",".join(f'"{t}"' for t in [result+ptr]+params)
            imports.append(f'{{"{symbol}","{name}",{opcode},{count},{variadic},{{{types}}}}},')
    Path("importmap.inc").write_text("\n".join(imports)+"\n")
    return lines
