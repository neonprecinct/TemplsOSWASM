"""Construct the native HolyC build inventory directly from the ISO tree.

Port.c builds a bootstrap emitter. link.cjs runs that emitter on each definition,
then links the resulting Wasm bodies to the same module's service entry point.
No binary code from the disc is an input to the instruction encoder.
"""

from pathlib import Path
import consoleport
import driverep
import opticaljobs
import isojobs
from survey import scan, mask, ignore
import json, re, struct, subprocess
from collections import Counter

scalar = {
    "U0": 1,
    "I0": 1,
    "I64": 2,
    "U8": 20,
    "I8": 21,
    "U16": 22,
    "I16": 23,
    "U32": 24,
    "I32": 25,
    "U64": 26,
    "Bool": 27,
    "CDC": 28,
    "F64": 37,
    "Complex": 38,
    "CD2": 38,
    "CD3": 39,
    "CD3I32": 40,
    "CD2I32": 41,
    "CD3I64": 42,
    "CD2I64": 43,
    "CDate": 44,
    "CColorROPU32": 45,
    "CColorROPU16": 46,
}
base_types = list(scalar)


def quote(s):
    return (
        '"'
        + "".join(
            chr(c) if 32 <= c < 127 and c not in (34, 92) else f"\\{c:03o}"
            for c in s.encode("latin1")
        )
        + '"'
    )


def callback_field(field, ty):
    """Match the callback ABI in callbacks.h without changing packed offsets."""
    if "callback" not in field:
        return ty
    result, tokens = field["callback"]
    if result not in ("U0", "I0", "Bool", "F64", "U8*") and not re.fullmatch(r"[UI](8|16|32|64)", result):
        return ty
    args = " ".join(tokens).split(",") if tokens else []
    if len(args) > 6:
        return ty
    mask = 0
    for i, arg in enumerate(args):
        match = re.fullmatch(r"(\w+)\s*((?:\*\s*)*)(?:\w+)?", arg.strip())
        if not match:
            return ty
        base, stars = match.groups()
        if not stars and base not in scalar:
            return ty
        if base == "F64" and not stars:
            mask |= 1 << i
    flags = 0x800 if result == "U8*" else 0x200 if result == "F64" else 0x400 if result in ("U0", "I0") else 0
    # A second star is a pointer to a callback slot.
    return 0x4000 + flags + (mask << 3) + len(args) + 65536 * (field["type"].count("*") - 1)


def constant(text, constants, real=False):
    s = text.strip()
    if not s:
        return None
    if real and s in ("F64_MIN", "F64_MAX"):
        header = Path("T/Kernel/KernelA.HH").read_text("latin1")
        return int(re.search(r"(?m)^#define\s+" + s + r"\s+\((0x[0-9A-F]+)\(F64\)\)",header)[1],16)
    if s in constants:
        value = constants[s]
    elif re.fullmatch(r"\w+(?:\s*\|\s*\w+)+",s):
        flags=[constants.get(word.strip()) for word in s.split("|")]
        if not all(isinstance(v,int) for v in flags):return None
        value=0
        for flag in flags:value|=flag
    elif shift := re.fullmatch(r"(0x[0-9a-fA-F]+|[0-9]+)\s*<<\s*(\w+)", s):
        bits = constants.get(shift[2])
        if bits is None and shift[2].isdigit():
            bits = int(shift[2])
        if not isinstance(bits,int) or not 0 <= bits < 64:
            return None
        value = int(shift[1], 0) << bits
    elif s == "~1":
        value = ~1
    elif s in ("FALSE", "NULL", "OFF"):
        value = 0
    elif s in ("TRUE", "ON"):
        value = 1
    elif s == "'\\n'":
        value = 10
    elif re.fullmatch(r"'.{1,8}'", s):
        value = int.from_bytes(s[1:-1].encode("latin1"), "little")
    elif s in ("\xe3", "-\xe3", "2*\xe3"):
        value = 3.141592653589793 * (-1 if s[0] == "-" else 2 if s[0] == "2" else 1)
    else:
        try:
            value = int(s, 0)
        except ValueError:
            try:
                value = float(s)
            except ValueError:
                return None
    if real:
        return int.from_bytes(struct.pack("<d", value), "little")
    return int(value) & ((1 << 64) - 1)


LAST_CLASS = object()


def bible_path():
    make = Path("T/Adam/DolDoc/MakeDoc.HC").read_text("latin1")
    return re.search(r'(?m)^#define BIBLE_FILENAME\s+("[^"]+")', make)[1]


def public_prototypes():
    """Read kernel and compiler externs with their original default expressions."""
    from survey import Fun, paired
    headers = {}
    for section, file in (("Kernel", "KernelC.HH"), ("Compiler", "CompilerB.HH")):
        path = f"{section}/{file}"
        text = Path("T", path).read_text("latin1")
        masked = mask(text)
        pairs = paired(masked)
        for m in re.finditer(r"\bextern\s+(\w+\s+\**(\w+)\s*\()", masked):
            end = pairs.get(m.end() - 1)
            if end is None:
                continue
            head = text[m.start(1):end + 1]
            if "=" in head:
                headers[section, m[2]] = Fun(path, m[2], 0, head, "")
    return headers


def inherited_defaults(f, headers, signature, prototype, constants, types):
    # Merge only missing call-site defaults, never change a body's ABI.
    # In particular CompilerB declares CInit(Bool), but CMain defines CInit().
    decl = headers.get((f.path.split("/")[0], f.name))
    if not decl or not signature or not all(prototype):
        return signature
    shape = []
    public = parameters(decl, constants, types, shape)
    if not public or shape != prototype or public[6] != signature[6]:
        return signature
    argc, flags, defaults, result, values, head, variadic = signature
    added = public[2] & ~defaults
    for i in range(argc):
        if added & (1 << i):
            values[i] = public[4][i]
    return argc, flags, defaults | added, result, values, head, variadic


def parameters(f, constants, types, prototype=None):
    head = mask(f.head)
    ret = f.head[: head.index("(")].rstrip()[: -len(f.name)].strip()
    import distrojobs
    if f.path==distrojobs.setupjobs.FILE and f.name in ("InstallDrv","RegularInstallWiz","VMInstallDrv","VMInstallWiz"):
        ret="Bool"  # propagate actual copy or failure to the wizard
    if f.path==distrojobs.TOS and f.name in distrojobs.PREP:
        ret="U8 *"  # caller owns the in-memory B: staging result
    if f.path=="Kernel/MultiProc.HC" and f.name in ("CoreAPSethTask","CoreAPSethInit"):
        ret="I64"  # One cooperative service step returns the number processed.
    if f.path==opticaljobs.FILE and f.name=="ATABlkSel":
        ret="I64"  # Private disk selector returns a byte offset, or -1.
    if f.path==opticaljobs.FILE and f.name in ("ATAPIReadBlks","ATAReadBlks","ATAWriteBlks","ATAPIWriteBlks","ATAPIClose"):
        ret="Bool"  # report bounded slice errors to ATARBlks
    import fatjobs
    if f.path==fatjobs.FAT and f.name=="FAT32Fmt":
        ret="U8 *"
    if f.path==fatjobs.FMT and f.name=="DrvTypeSet":
        ret="CMasterBoot *"
    text = f.head[head.index("(") + 1 : -1]
    if isojobs.extent_source(f):
        ret, text = "I64", isojobs.ARGUMENTS
    import signallectures
    text=signallectures.signature(f.path,text)
    if f.path == "Adam/God/GodBible.HC" and f.name == "BookLines":
        text = text.replace("BIBLE_FILENAME", bible_path())
    if f.path == "Kernel/KTask.HC" and f.name == "CallStkGrow":
        text = text.replace("I64 (*fp_addr)(...)", "U0 *fp_addr")
    # Remove comments before splitting defaults. Quoted strings containing
    # comment markers retain their contents.
    text = ignore.sub(lambda m: " " if m[0].startswith("/") else m[0], text)
    args = []
    # Parentheses in callback prototypes and quoted defaults contain commas.
    depth = start = 0
    for index, ch in enumerate(mask(text)):
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        elif not depth and ch in ",;":
            args.append(text[start:index].strip())
            start = index + 1
    if text.strip():
        args.append(text[start:].strip())
    variadic = bool(args and args[-1] == "...")
    if variadic:
        args.pop()
    if len(args) > 16:
        return None
    params, values, flags, defaults = [], [], 0, 0
    for i, arg in enumerate(args):
        parts = arg.split("=", 1)
        item = parts[0].strip()
        # Parameters of callbacks and task entry points often omit a name.
        if re.fullmatch(r"\w+", item):
            item += f" __p{i}"
        callback = re.fullmatch(
            r"(\w+)\s*(\**)\s*\(\s*\*\s*\w+\s*\)\s*\(([^()]*)\)", item
        )
        if callback:
            if prototype is not None:
                result, stars, inner = callback.groups()
                # Use the same bounded callback ABI as packed fields and
                # declarator(). Unsupported signatures remain unresolved.
                field = {"type": "*", "callback": (result + stars, inner.split())}
                prototype.append(callback_field(field, 0))
            params.append(item)
            k = constant(parts[1], constants) if len(parts) > 1 else None
            if k is not None:
                defaults |= 1 << i
            values.append(k or 0)
            continue
        m = re.fullmatch(
            r"(?:reg\s+|noreg\s+|no_warn\s+)*(\w+)\s+(\**)([\w\x80-\xff]*)", item
        )
        if not m:
            return None
        if prototype is not None:
            prototype.append(types[m[1]]+65536*len(m[2]) if m[1] in types else 0)
        real = m[1] == "F64" and not m[2]
        if real:
            flags |= 1 << i
        params.append(m[1] + " " + m[2] + (m[3] or f"__p{i}"))
        k = constant(parts[1], constants, real) if len(parts) > 1 else None
        # Like graphicsOperand(), map gr.dc to the default drawing handle.
        if len(parts) > 1 and m[1] == "CDC" and m[2] == "*":
            k = {"gr.dc":0, "gr.dc2":1}.get(parts[1].strip(), k)
        # Plain quoted defaults in public ISO declarations. Leave escapes
        # and computed expressions to the full HolyC expression parser.
        if len(parts) > 1 and m[1] == "U8" and m[2] == "*":
            literal = re.fullmatch(r'"([^"\\]*)"', parts[1].strip())
            if literal:
                k = literal[1]
            elif i and parts[1].strip() == "lastclass":
                k = LAST_CLASS
        if k is not None:
            defaults |= 1 << i
        values.append(k if k is not None else 0)
    ret = re.sub(
        r"\b(public|private|argpop|interrupt|static|reg|noreg|no_warn)\b\s*", "", ret
    )
    if not re.fullmatch(r"\w+\s*\**", ret):
        return None
    if prototype is not None:
        key=ret.rstrip("*").strip()
        prototype.insert(0,types[key]+65536*ret.count("*") if key in types else 0)
    # Preserve declared return types for lastclass and pointer arithmetic.
    status = 0 if ret in ("U0", "I0") else 14 if ret == "F64" else 2
    if status == 2:
        target = types.get(ret.rstrip("*").strip())
        if target:
            status = target + 65536 * ret.count("*")
    return (
        len(args),
        flags,
        defaults,
        status,
        values or [0],
        f"{ret} {f.name}(" + ",".join(params + (["..."] if variadic else [])) + ")",
        variadic,
    )


import wasmbackend
import oldrecord


def source_body(f):
    import keyjobs
    import gueststate
    import formjobs
    import jobport, windowdrive, screenport
    text=windowdrive.adapt(f,jobport.adapt(f,gueststate.adapt(f, formjobs.lower(f, keyjobs.lower(f)))))
    import workerport, compilerstmt
    import acport, portableunits
    text=wasmbackend.lower(f,text)
    text=portableunits.adapt(f,text)
    if f.path=="Kernel/StrA.HC" and f.name=="PutHex":
        # Address the trailing byte through an explicit HolyC pointer.
        text=text.replace("*StrPrintHex(buf,num,width)=0;",
            "if (width<0) return; U8 *end=StrPrintHex(buf,num,width); *end=0;")
    text=oldrecord.adapt(f,text)
    text=acport.adapt(f,screenport.adapt(f,text))
    text=compilerstmt.adapt(f,workerport.adapt(f, consoleport.adapt(f,text)))
    import commjobs
    text=commjobs.adapt(f,text)
    import jukes, modulejobs
    text=modulejobs.adapt(f,jukes.adapt(f,text))
    text=isojobs.adapt(f,text)
    import distrojobs
    text=distrojobs.adapt(f,text)
    if f.path=="Adam/AHash.HC" and f.name=="MapFileLoad":
        import accountunits
        text=accountunits.map_loader(text)
    import homekeys
    text=homekeys.adapt(f,text,bible_path() if f.path in ("HomeKeyPlugIns.HC",homekeys.ACCOUNT_KEYS) else None)
    import docdefines
    text=docdefines.adapt(f,text)
    import heapreports
    text=heapreports.adapt(f,text)
    import graphicsedit, bootport
    text=bootport.clock_tasks(f,text)
    text=bootport.keyboard(f,bootport.adapt(f,graphicsedit.adapt(f,text)))
    if f.path == "Adam/Gr/GrDC.HC" and f.name == "DocGR":
        # GRRead rejected a malformed or missing record. A null CDC
        # otherwise selects the current screen for graphics primitives.
        text = text.replace("  CSprite *elems=DC2Sprite(dc);",
                            "  if(!dc)return;\n  CSprite *elems=DC2Sprite(dc);")
    if f.path == "Adam/AMathODE.HC":
        if f.name == "ODENew":
            # Bound the twelve scratch arrays before computing byte counts.
            text = text.replace("  I64 s=n*sizeof(F64);", """  if(n<0 || n>I64_MAX/96)return NULL;
  I64 s=n*sizeof(F64);""").replace("  ode->t_scale", "  if(!ode)return NULL;\n  ode->t_scale")
            text = text.replace("  ODERstPtrs(ode);", """  if(!ode->state || !ode->array_base){
    Free(ode->state);Free(ode->array_base);Free(ode);return NULL;
  }
  ODERstPtrs(ode);""")
        if f.name == "ODEPause":
            # A nested call cannot yield to its caller. Reject before changing
            # the pause bit, so ODEDel cannot tear down a running derivative.
            text = text[:text.index("  res=LBEqu")] + """  if(Bt(&ode->flags,ODEf_BUSY)||ode->mp_not_done_flags)throw('ODEBusy');
  res=LBEqu(&ode->flags,ODEf_PAUSED,val);
  return res;
}"""
        if f.name == "ODEState2Internal":
            # Reallocation must leave the existing workspace usable on failure.
            text = text.replace("  F64 *old_array_base;", "  F64 *old_array_base,*new_array;")
            text = text.replace("""    ode->n_internal=ode->n+6*mass_cnt;
    ode->array_base=MAlloc(12*ode->n_internal*sizeof(F64),ode->mem_task);""",
                            """    new_array=MAlloc(12*(ode->n+6*mass_cnt)*sizeof(F64),ode->mem_task);
    if(!new_array)throw('ODEMem');
    ode->n_internal=ode->n+6*mass_cnt;
    ode->array_base=new_array;""")
        if f.name == "ODERK4OneStep":
            # The first stage writes ode->DstateDt. The original then reads
            # tmp3, an unrelated uninitialized vector, for stages two and four.
            text = text.replace("DstateDt=ode->tmp3;", "DstateDt=ode->DstateDt;")
        if f.name in ("ODECashKarp", "ODERK5OneStep"):
            # Expand the ISO's local floating coefficient expressions at
            # build time. They are absent from the integer constant table.
            module = Path("T/Adam/AMathODE.HC").read_text("latin1")
            coefficients = dict(re.findall(
                r"^#define[ \t]+(ODE[a-d]+[0-9]+|SAFETY|PGROW|PSHRNK|ERRCON)[ \t]+(.+)$",
                module, re.M))
            text = re.sub(r"\b\w+\b", lambda m:coefficients.get(m[0],m[0]), text)
        if f.name == "ODEsUpdate":
            # Browser callbacks run on one thread. ODECallDerivative owns
            # the busy flag while invoking the guest callback, and rejects
            # nested updates. There is no MP derivative queue to wake.
            text = text.replace("ode->flags|=ODEF_BUSY;",
                                "if(ode->mp_derive)throw('ODEMP');"
                                "if(ode->flags&ODEF_BUSY)throw('ODEBusy');")
            text = text.replace("ode->flags&=~ODEF_BUSY;", "")
            text = re.sub(r"if \(ode->mp_derive\)\s+ODEMP(?:Wake|Sleep)\(ode\);", "", text)
            # The verified X-Caliber callback opts in with bit 16. Bound
            # only that system. Other ODEs (including stiff springs) must
            # preserve the original number of integration steps.
            # A suspended browser tab must not scale both the next frame's
            # catch-up interval and its CPU allowance with the wall gap.
            # Slip excess elapsed time into base_t, just as the ISO does on
            # timeout. A frozen host clock also needs a finite step budget.
            for before, after in (
                ("  I64 i;", "  I64 i,steps;"),
                ("d=1.0/winmgr.fps;", "d=1.0/winmgr.fps;if((task->next_ode->flags&0x10000)&&d>0.05)d=0.05;"),
                ("d-=ode->base_t+t_initial;", "d-=ode->base_t+t_initial;"
                 "if(ode->flags&0x10000){if(d>0.05){ode->base_t+=d-0.05;d=0.05;}if(d<1e-9)d=0.0;}"),
                ("while (ode->t<t_desired)", "steps=0;while (ode->t<t_desired)"),
                ("if (tS>timeout_time)", "if (tS>timeout_time || ((ode->flags&0x10000) && (++steps>=8 || ode->n_internal>768)))"),
            ):
                assert text.count(before)==1, before
                text = text.replace(before, after)
        if f.name == "ODECallDerivative":
            # The single-threaded solver accepts one ordinary callback. Do
            # not silently skip a request for the unavailable MP worker queue.
            text = text.replace("  CMass *tmpm;", """  CMass *tmpm;
  U0 (*fp)(CMathODE *o,F64 t,F64 *s,F64 *d)=ode->derive;
  if(ode->mp_derive)throw('ODEMP');
  if((ode->flags&ODEF_BUSY)||ode->mp_not_done_flags)throw('ODEBusy');
  ode->flags|=ODEF_BUSY;
  try {""")
            text = text.replace("    if (ode->mp_derive)\n      ODECallMPDerivative(ode,t,state,DstateDt);", "")
            text = text.replace("(*ode->derive)(", "fp(")
            text = text[:text.rindex("}")] + """  } catch {ode->flags&=~ODEF_BUSY;}
  ode->flags&=~ODEF_BUSY;
}"""
    if f.path == "Adam/Opt/Utils/Diff.HC" and f.name == "Diff":
        # The compact DocRead represents a blank line by a lone newline.
        # Diff indexes text entries. Give each blank line an empty text
        # entry so it participates in matching and survives a splice.
        text = text.replace("  CDocEntry *doc_e,", "  CDocEntry *blank,*doc_e,")
        for doc in ("doc1", "doc2"):
            first = f"  while (doc_e!={doc}) {{"
            text = text.replace(first, first + f"""
    if (doc_e->type_u8==DOCT_NEW_LINE &&
        (doc_e->last=={doc} || doc_e->last->type_u8==DOCT_NEW_LINE)) {{
      blank=DocEntryNewBase({doc},DOCT_TEXT,DOCEF_TAG,0,doc_e->y,0);
      if (!blank) throw('DiffMem');
      blank->tag=StrNew("");
      QueIns(blank,doc_e->last);
      doc_e=blank;
    }}""", 1)
    if f.path == "Adam/Opt/Utils/Diff.HC" and f.name == "PopUpDiffMenu":
        # The modal viewport lays controls out in document order. Keep
        # all six ISO actions and put each at the start of a visible line.
        text = re.sub(r"\$\$CM\+LX,[\d,]+\$\$", r"\\n", text)
    if f.path.startswith("Apps/Psalmody/"):
        import psalmjobs
        text=psalmjobs.adapt(f,text)
    if f.path.startswith("Apps/Budget/"):
        import budgetjobs
        text=budgetjobs.adapt(f,text)
    if f.path == "Adam/DolDoc/DocEd.HC" and f.name == "Ed":
        # Both help paths allocate a temporary document, even on a
        # noninteractive validity check. Release it in both branches.
        text = text.replace("\tDocDel(doc);\n      }", "      }\n      DocDel(doc);")
    if f.path == "Adam/DolDoc/DocLink.HC" and f.name == "EdLinkCvt":
        # Keep file, document, source, help, definition and Bible links.
        # Physical address links are outside this module's address space.
        import helpjobs
        extra = helpjobs.link_cases(text, bible_path())
        text = (
            (
                text[: text.index("  CHashSrcSym")]
                + "  CHashSrcSym *tmph; if (!link_st||!*link_st)return -1;\n"
                + text[
                    text.index("  st=StrNew(link_st);") : text.index("    switch (res=")
                ]
                + """    res=DefineMatch(st,"ST_LINK_TYPES",LMF_IGNORE_CASE);
""" + extra + """    if(res==LK_FILE_LINE || res==LK_PLAIN_LINE || res==LK_DOC_LINE) {
"""
                + text[
                    text.index(
                        "if (ptr=StrLastOcc", text.index("case LK_DOC_LINE:")
                    ) : text.index("break;", text.index("case LK_DOC_LINE:"))
                ]
                + "} else if(res==LK_FILE_ANCHOR || res==LK_DOC_ANCHOR) {"
                + text[
                    text.index(
                        "if (ptr=StrLastOcc", text.index("case LK_DOC_ANCHOR:")
                    ) : text.index("break;", text.index("case LK_DOC_ANCHOR:"))
                ]
                + "} else if(res==LK_FILE_FIND || res==LK_PLAIN_FIND || res==LK_DOC_FIND) {"
                + text[
                    text.index(
                        "if (ptr=StrLastOcc", text.index("case LK_DOC_FIND:")
                    ) : text.index("break;", text.index("case LK_DOC_FIND:"))
                ]
                + "} else if (res!=LK_FILE && res!=LK_PLAIN && res!=LK_DOC) res=-1;\n"
                + text[text.index("  } else\n    filename2=st;") :]
            )
            .replace("if (res>=0) {", "if (res>=0 && res!=LK_MAN_PAGE) {")
            .replace("LK_DOC<=res<=LK_DOC_LINE", "LK_DOC<=res && res<=LK_DOC_LINE")
        )
    if f.path == "Adam/DolDoc/DocLink.HC" and f.name == "DocLinkFile":
        text = (
            text[: text.index("    switch (EdLinkCvt")]
            + """    I64 kind=EdLinkCvt(link_st,&filename);
    if(filename && ((kind>=LK_FILE && kind<=LK_FILE_LINE) ||
        (kind>=LK_PLAIN && kind<=LK_PLAIN_LINE))) {
"""
            + text[text.index("st=FileNameAbs") : text.index("break;")]
            + "    } else if(kind==LK_BIBLE_FIND)res=StrNew("+bible_path()+",mem_task);\n"
            + text[text.index("    Free(filename);") :]
        )
    if f.path == "Adam/Opt/Utils/DocUtils.HC" and f.name == "DocOptEntry":
        # Guest DolDoc retains the exact dollar command after its CDocEntry.
        # Optimize only the syntax we can serialize losslessly. FI: elision
        # and .Z shortening can only shrink the original allocation.
        text = text.replace(
            "  if (doc_e->de_flags&DOCEF_LINK",
            r"""
  U8 *raw,*before;
  if(doc_e->type_u8!=DOCT_LINK || !doc_e->tag || MSize(doc_e)<=sizeof(CDocEntry))return 0;
  raw=doc_e+1;
  if(doc_e->aux_str)
    before=MStrPrint("LK,\"%s\",A=\"%s\"",doc_e->tag,doc_e->aux_str);
  else
    before=MStrPrint("LK,\"%s\"",doc_e->tag);
  if(!before)return 0;
  i=StrCmp(before,raw);
  Free(before);
  if(i)return 0;
  if (doc_e->de_flags&DOCEF_LINK""",
        )
        text = text.replace("if (FileFind(st))", "if (st && FileFind(st))")
        text = text.replace(
            "  return res;",
            r"""
  if(res) {
    if(doc_e->aux_str)
      StrPrint(raw,"LK,\"%s\",A=\"%s\"",doc_e->tag,doc_e->aux_str);
    else
      StrPrint(raw,"LK,\"%s\"",doc_e->tag);
    doc_e->max_col=StrLen(doc_e->tag);
  }
  return res;""",
        )
    if f.path == "Adam/Opt/Utils/DocUtils.HC" and f.name == "DocOptDoc":
        text = text.replace(
            "  Bool unlock=DocLock(doc);",
            "  if(!doc)return 0;Bool unlock=DocLock(doc);",
        )
        init = Path("T/Adam/DolDoc/DocInit.HC").read_text("latin1")
        check = init.split("doldoc.type_flags_chk_dup[0]=", 1)[1].split(";", 1)[0]
        text = text.replace(
            "Bt(doldoc.type_flags_chk_dup,doc_e->type_u8)",
            "((" + check + ")&(1<<doc_e->type_u8))",
        )
        text = text.replace(
            "doc_e_last->type&~0xFF00==doc_e->type&~0xFF00",
            "(doc_e_last->type&~0xFF00)==(doc_e->type&~0xFF00)",
        )
        # DocTmpAttr caches inherited styles in de_flags. Ignore only
        # those transient bits when comparing consecutive directives.
        text = text.replace(
            "doc_e_last->de_flags==doc_e->de_flags",
            "!((doc_e_last->de_flags^doc_e->de_flags)&~(DOCG_BL_IV_UL|DOCEF_WORD_WRAP|DOCEF_HIGHLIGHT))",
        )
    if f.path == "Adam/Opt/Utils/DocUtils.HC" and f.name == "DocOptFile":
        # Skip files that the guest document reader cannot round-trip intact.
        text = text.replace(
            "  if (res=DocOptDoc",
            """
  U8 *old,*saved;
  if(!doc)return 0;
  old=FileRead(filename);
  saved=DocSave(doc);
  res=old && saved && !StrCmp(old,saved);
  Free(old); Free(saved);
  if(!res) {DocDel(doc);return 0;}
  if (res=DocOptDoc""",
        ).replace("    DocWrite(doc);", "    if(!DocWrite(doc))res=0;")
    if f.path == "Adam/DolDoc/DocFind.HC" and f.name == "EdFindReplace":
        # The modal form and per-match prompt use the same AOT wait
        # stack as the enclosing DocEd. Guard guest allocations on failure.
        text = text.replace(
            "  if (doc->find_replace->pmt)",
            "  if(!doc || !doc->find_replace)return -1;\n  if (doc->find_replace->pmt)",
            1,
        )
        text = text.replace(
            "dst2=dst;",
            """if(!dst) {
            doc_e->max_col=dlen;
            DocEntryDel(doc,doc_marker);
            if(unlock)DocUnlock(doc);
            return -1;
          }
          dst2=dst;""",
        )
    if (
        f.path == "Adam/DolDoc/DocForm.HC" and f.name in ("DocFormFwd", "DocFormBwd")
    ) or (
        f.path == "Adam/DolDoc/DocChar.HC"
        and f.name in ("EdCursorLeft", "EdCursorRight", "EdLineUp", "EdLineDown")
    ):
        from docmasks import cursor_masks

        form, invis = cursor_masks()
        for item in ("doc_e", "doc_ce"):
            text = text.replace(
                f"Bt(doldoc.type_flags_form,{item}->type_u8)",
                f"({form}&(1<<{item}->type_u8))",
            )
        text = text.replace(
            "Bt(doldoc.type_flags_nontag_invis,doc_ce2->type_u8)",
            "((" + invis + ")&(1<<doc_ce2->type_u8))",
        )
        text = text.replace("doldoc.dft_de_flags[DOCT_TEXT]", "DOCEF_TAG")
        # The EOF recovery branch in DocFormFwd is also entered at EOF.
        if f.name == "DocFormFwd":
            text = text.replace("    if (doc_e==doc) goto ff_recover;\n", "")
            text = text.replace("    while (!", "    while (doc_e==doc || !", 1)
            text = text.replace(
                "      doc_e=doc_e->next;", "      if(doc_e!=doc)doc_e=doc_e->next;", 1
            )
            text = text.replace("ff_recover:", "")
        # Do not cut a text run if the task heap cannot own the new suffix.
        text = text.replace(
            "doc_ne=DocEntryNewTag(doc,doc_ce,dst);",
            "doc_ne=DocEntryNewTag(doc,doc_ce,dst);if(!doc_ne){if(unlock)DocUnlock(doc);return;}",
        )
    if f.path == "Adam/DolDoc/DocChar.HC" and f.name == "EdCharIns":
        # Use the ordinary text path with its DolDoc dollar buffer. The
        # guest editor has no data forms, hex views or executable widgets.
        dollar = text[
            text.index("  if (doc->flags & DOCF_IN_DOLLAR)") : text.index(
                "    ic_cont:"
            )
        ]
        dollar = dollar.replace("goto ic_done;", "return;").replace(
            "goto ic_cont;", "ch=36;"
        )
        newline = text[
            text.index(
                "  if (ch=='\\n') {", text.index("ic_not_overstrike:")
            ) : text.index(
                "    if (doc->flags&DOCF_FORM &&", text.index("ic_not_overstrike:")
            )
        ]
        tab = text[
            text.index("      doc_ne=DocEntryNewBase(doc,DOCT_TAB") : text.index(
                "    }\n  } else {\n    if (Bt(char_bmp_displayable",
                text.index("ic_not_overstrike:"),
            )
        ]
        insert = text[
            text.index("dst=st=MAlloc(doc_ce->max_col+2") : text.index("ic_done:")
        ]
        insert = insert.replace("doldoc.dft_de_flags[DOCT_TEXT]", "DOCEF_TAG")
        insert = insert.replace("src=doc_ce->tag;", "if(!st)return;src=doc_ce->tag;")
        insert = insert.replace(
            "doc_ne->type=DOCT_TEXT", "if(!doc_ne)return;doc_ne->type=DOCT_TEXT"
        )
        text = (
            """{
  U8 *st,*src,*dst;
  CDocEntry *doc_ce=doc->cur_entry,*doc_ne;
  I64 i;
  if(ch<0||ch>255)return;
"""
            + dollar
            + newline
            + tab
            + """
  } else {
    if(Bt(char_bmp_displayable,ch)){
      // The browser does not run a merge pass between keystrokes.
      // Extend a trailing text run to keep conversions linear in length.
      if(doc_ce==doc && doc_ce->last!=doc && IsEditableText(doc_ce->last)){
        doc_ne=doc_ce->last;
        i=doc_ne->max_col;
        if(i<0 || i>1048576 || MSize(doc_ne->tag)<=i)return;
        if(MSize(doc_ne->tag)<=i+1){
          st=MAlloc((i+2)*2,doc->mem_task);
          if(!st)return;
          MemCpy(st,doc_ne->tag,i);
          Free(doc_ne->tag);
          doc_ne->tag=st;
        }
        doc_ne->tag[i]=ch;
        doc_ne->tag[i+1]=0;
        doc_ne->max_col=i+1;
        return;
      }
      if(IsEditableText(doc_ce)){
        if(doc->cur_col<0||doc->cur_col>doc_ce->max_col||StrLen(doc_ce->tag)!=doc_ce->max_col)return;
        if((doc->flags&DOCF_OVERSTRIKE)&&doc->cur_col<doc_ce->max_col){
          doc_ce->tag[doc->cur_col++]=ch;
          return;
        }
        """
            + insert
            + "}"
        )
        # A doubled dollar becomes one literal character.
        text = text.replace("  if (ch=='$$' &&", "  else if (ch=='$$' &&")
    if f.path == "Adam/DolDoc/DocPutKey.HC" and f.name == "DocPutKey":
        # The text-document insert point is independent of browser key
        # focus. Keep the ISO text and backspace paths; skip popup,
        # undo, form and macro dispatch. Resolve key help through PutKey.
        head = text[: text.index("  if (doc->user_put_key")]
        back = text[
            text.index(
                "doc_ce=doc->cur_entry;",
                text.index(
                    "case CH_BACKSPACE: //<CTRL-H>", text.index("case CH_CTRLG:")
                ),
            ) : text.index("\n\t    }\n\t  }\n\t  break;\n\tcase CH_CTRLI:")
        ]
        text = (
            head
            + """
  if(sc&SCF_KEY_DESC){PutKey(ch,sc);return;}
  if(ch<0||ch>255||sc&SCF_ALT)return;
  unlock=DocLock(doc);
  if(Bt(char_bmp_printable,ch)&&!(sc&SCF_CTRL)||ch=='\\n'){
    i=doc->dollar_buf_ptr;
    EdCharIns(ch,sc,doc);
    if(doc==Fs->put_doc && !(doc->flags&DOCF_IN_DOLLAR) && i<=1)PutChars(ch);
  }else if(ch==CH_BACKSPACE && !(sc&SCF_SHIFT)){
    """
            + back
            + """
  }else if(!ch){
    switch(sc&255){
      case SC_HOME: DocTop(doc); break;
      case SC_END: DocBottom(doc); break;
      case SC_DELETE: EdCharDel(doc); break;
      case SC_CURSOR_LEFT:
        doc_ce=doc->cur_entry;
        if(doc->cur_col>doc_ce->min_col)doc->cur_col--;
        else if(doc_ce->last!=doc){
          doc_ce=doc->cur_entry=doc_ce->last;
          doc->cur_col=doc_ce->max_col;
          if(doc->cur_col>doc_ce->min_col)doc->cur_col--;
        }
        break;
      case SC_CURSOR_RIGHT:
        doc_ce=doc->cur_entry;
        if(doc_ce!=doc){
          doc->cur_col++;
          if(doc->cur_col>=doc_ce->max_col){
            doc_ce=doc->cur_entry=doc_ce->next;
            doc->cur_col=doc_ce->min_col;
          }
        }
        break;
    }
  }
  if(unlock)DocUnlock(doc);
}"""
        )
    if f.path == "Adam/DolDoc/DocChar.HC" and f.name == "EdCharDel":
        # Maintain the cached length immediately between layout passes.
        text = text.replace(
            "    DocRemSoftNewLines(doc,doc->cur_entry);",
            "    doc_ce->max_col=StrLen(doc_ce->tag);\n    DocRemSoftNewLines(doc,doc->cur_entry);",
        )
    if f.path == "Adam/Opt/Utils/ToTXT.HC" and f.name == "ToTXT":
        text = text.replace(
            "  doc_out=Doc2TXT(doc_in);",
            "  if(!doc_in){SettingsPop;Free(in_name);Free(out_name);return;}\n  doc_out=Doc2TXT(doc_in);",
        )
    if f.path == "Adam/God/GodBible.HC" and f.name in ("BibleVerse", "BibleLine2Verse"):
        text = text.replace("BIBLE_FILENAME", bible_path())
        text = text.replace(
            "    DocGoToLine(doc,line);",
            "    if(!doc)return NULL;DocGoToLine(doc,line);",
        )
        text = text.replace(
            "      DocGoToLine(doc_in,i);",
            "      if(!doc_in){ Free(st);Free(st2);return; } DocGoToLine(doc_in,i);",
        )
        text = text.replace(
            '    i=DefineMatch(st,"ST_BIBLE_BOOKS"',
            "    if(StrLen(st2)>=sizeof(CEdFindText.find_text)){Free(st);Free(st2);return;}\n"
            '    i=DefineMatch(st,"ST_BIBLE_BOOKS"',
        )
    if f.path == "Adam/God/GodBible.HC" and f.name == "BookLines":
        text = text.replace(
            "    DocGoToLine(doc_in,start);",
            "    if(!doc_in)return;\n    DocGoToLine(doc_in,start);",
        )
    if f.path == "Adam/Gr/SpriteMesh.HC" and f.name == "MeshTriNew":
        # The page runs one logical processor (mp_cnt == 1). The ISO
        # round-robin assignment therefore needs no persistent counter.
        text = text.replace("static I64 cpu_num=0;", "I64 cpu_num=0;")
    if f.path == "Adam/Opt/Utils/Find.HC" and f.name == "Find":
        # A synchronous popup cannot wait on the browser event loop.
        # Keep the ISO search path and the explicit replace-all option.
        text = text.replace(
            "  LBEqu(&fuf_flags,FUf_REPLACE,replace_text);",
            r"""
  if(!needle_str || !*needle_str)return 0;
  if(replace_text && !(fuf_flags&FUF_ALL)){
    "Replacement requires +a (all matches). No files changed.\n";
    return 0;
  }
  LBEqu(&fuf_flags,FUf_REPLACE,replace_text!=NULL);""",
        )
    if f.path == "Adam/Opt/Utils/Find.HC" and f.name == "FindFile":
        # A headless plain-text document has no screen layout. Count
        # logical lines directly and skip documents that failed to load.
        # DocRead refuses files with binary resources and very large
        # documents. For read-only searches, scan their textual portion
        # in complete lines. Never save the temporary document.
        text = text.replace(
            "  CDocEntry *doc_e;",
            r"""  CDocEntry *doc_e;
  I64 search_line=0,saved_ch;
  U8 *search_data=NULL,*part,*limit,*stop;
  if(!needle_str || !*needle_str || (Bt(_fuf_flags,FUf_REPLACE) &&
      (!replace_text || !Bt(_fuf_flags,FUf_ALL)))){if(doc)DocDel(doc);return 0;}
  if(!doc){
    if(replace_text){
      "Skipped %s (document unavailable for writing).\n",haystack_filename;
      return 0;
    }
    search_data=FileRead(haystack_filename);
    if(!search_data)return 0;
    part=search_data;
    limit=part+StrLen(part);
  }
  do {
    if(search_data){
      doc=DocNew;
      if(!doc)break;
      doc->flags|=DOCF_PLAIN_TEXT_TABS|DOCF_NO_CURSOR;
      stop=limit;
      if(limit-part>5000){
        stop=part+5000;
        while(stop<limit && stop-part<262144 && *stop!='\n')stop++;
        if(stop<limit)stop++;
      }
      if(stop-part>=262144){
        "Line exceeds document buffer in %s.\n",haystack_filename;
        DocDel(doc);
        break;
      }
      saved_ch=*stop;
      *stop=0;
      DocLoad(doc,part,stop-part);
      *stop=saved_ch;
      part=stop;
    }""",
        )
        text = text.replace(
            "  DocDel(doc);\n  return cnt;",
            """  DocDel(doc);
  }while(search_data && part<limit);
  Free(search_data);
  return cnt;""",
        )
        text = text.replace(
            r'" %s\n",doc_e->tag;', r'if(cur_l)DocPrint(cur_l," %s\n",doc_e->tag);'
        )
        text = text.replace(
            r'"%12s,%04d*%s\n",haystack_filename,doc_e->y+1,dst2;',
            r'if(cur_l&&!IsSilent)DocPrint(cur_l,"%12s,%04d*%s\n",haystack_filename,doc_e->y+1,dst2);',
        )
        text = text.replace(
            "    if (doc_e->type_u8==DOCT_TEXT) {",
            """    doc_e->y=search_line;
    if(doc_e->type_u8==DOCT_NEW_LINE)search_line++;
    if (doc_e->type_u8==DOCT_TEXT) {""",
        )
        text = text.replace(
            "if (first_on_line || Bt(_fuf_flags,FUf_REPLACE))",
            "if (!IsSilent && (first_on_line || Bt(_fuf_flags,FUf_REPLACE)))",
        )
        # Keep the original replace-all allocation, copying and update.
        # Omit the synchronous PopUpFindMenu and Ed branches.
        p = text.index("if (Bt(_fuf_flags,FUf_ALL))")
        q = text.index("dlen=StrLen(doc_e->tag);", p)
        r = text.index("write_this_file=TRUE;", q) + len("write_this_file=TRUE;")
        t = text.index("Free(name_buf);", text.index("write_this_file=FALSE;", r))
        text = text[:p] + text[q:r] + "\n          } else src++;\n          " + text[t:]
        text = text.replace(
            "dst2=dst;", "if(!dst){Free(name_buf);DocDel(doc);return 0;}dst2=dst;"
        )
        text = text.replace(
            "    DocWrite(doc);",
            r'    if(!DocWrite(doc)){"Write failed: %s\n",haystack_filename;DocDel(doc);return 0;}',
        )
    if f.path == "Kernel/KTask.HC" and f.name == "Kill":
        # Only idle peer terminals can be reaped synchronously here. The
        # browser event loop has no other CPU to poll, or CPU break signal.
        text = (
            text[: text.index("    if (just_break)")]
            + "    if (just_break || task==Fs) return FALSE;\n"
            + text[
                text.index("      if (task!=sys_winmgr_task)") : text.index(
                    "for (i=0;i<mp_cnt;i++)"
                )
            ]
            + "return EndPeerTask(task);\n      }\n  }\n  return FALSE;\n}"
        )
    if f.path == "Kernel/KExcept.HC":
        if f.name == "SysTry":
            # The lexical labels are data only. Preserve the V5.03 save
            # operation for logical caller handles, without processor state.
            text = ("{" + text[text.index("  CExcept *tmpt="):text.index("  tmpt->rsp=")]
                    .replace("MAlloc(sizeof(CExcept));","CAlloc(sizeof(CExcept)); if(!tmpt)throw('TryMem');")
                    + text[text.index("  SaveExceptRegs("):])
        if f.name == "SysUntry":
            text = text.replace("  QueRem(tmpt);",
                 "  if(!tmpt || tmpt==&Fs->next_except)return;\n  QueRem(tmpt);")
        if f.name == "throw":
            # Retain guest task exception state. Stack/register restoration
            # belongs to the emitter and requires no CPU context.
            text = (
                "{"
                + text[text.index("  I64 i;"):text.index("  Fs->except_rbp=")]
                + text[
                    text.index("  Fs->catch_except=FALSE;") : text.index(
                        "  if (!no_log)"
                    )
                ]
                + " RaiseException; }"
            )
        if f.name == "PutExcept":
            # The page does not provide machine return addresses.
            text = (
                text[: text.index('  "%P:')]
                + r'  "\n";'
                + text[text.index("  Fs->catch_except=") :]
            )
    if f.path == "Compiler/CInit.HC" and f.name == "CmpFillTables":
        # No guest register allocator or physical register maps on Wasm.
        text = (
            text[: text.index("  cmp.to_reg_vars_map=")]
            + text[text.index("  cmp.dual_U16_tokens1=") :]
        )
    if f.path in (
        "Kernel/BlkDev/DskDrv.HC",
        "Kernel/BlkDev/DskBlkDev.HC",
    ) and f.name in ("DrvLock", "DrvUnlock", "BlkDevLock", "BlkDevUnlock"):
        # The guest cannot yield from a native lock. Refuse contention
        # without spinning the browser and preserve the original owner.
        text = text.replace("  DrvChk(dv);", "  if (!DrvChk(dv,FALSE)) return FALSE;")
        text = text.replace(
            "  BlkDevChk(bd);", "  if (!BlkDevChk(bd,FALSE)) return FALSE;"
        )
        text = text.replace(
            "  BlkDevLock(dv->bd);",
            "  if (!BlkDevLock(dv->bd) && dv->bd->owning_task!=Fs) return FALSE;",
        )
        text = text.replace("while (LBts(", "if (LBts(").replace(
            "      Yield;", "      return FALSE;"
        )
        text = text.replace("    Yield; //Prevent deadlock", "")
    if f.path == "Compiler/CExcept.HC":
        # The guest compiler exposes a packed file cursor. Keep the
        # source handler, with its raw text path and without debug CPU state.
        if f.name == "LexPutToken":
            text = text.replace(
                "Bt(char_bmp_displayable,cc->token)", "32<=cc->token<127"
            ).replace("'' cc->token;", "PutChars(cc->token);")
        elif f.name == "LexPutLine":
            text = (
                text[: text.index("  if (cc->lex_include_stk->flags")]
                + "  {"
                + text[text.index("    ptr=start;") :]
            )
            text = text.replace("'' ch;", "PutChars(ch);").replace(
                "'\\n';", "PutChars('\\n');"
            )
        elif f.name == "LexPutPos":
            text = (
                text[: text.index("  FixSet(")]
                + text[text.index('    "%s,%d "') : text.index("  else {")]
                + text[text.index("  LexPutLine(") :]
            )
        elif f.name == "LexExcept":
            text = (
                "{"
                + text[text.index("  if (str) PrintErr") : text.index("  if (!IsRaw)")]
                + text[text.index("  LexPutPos(") : text.index("  FlushMsgs;")]
                + text[text.index("  throw(") :]
            )
        elif f.name == "LexWarn":
            text = (
                text[: text.index("  if (cc->htc.fun)")]
                + text[text.index("    LexPutPos(cc);") :]
            )
    if f.path == "Kernel/KDate.HC":
        if f.name == "NowDateTimeStruct":
            # The browser clock is a full date, not a two-digit RTC year.
            # Keep KDate's packed destination, day conversion and clamps.
            # Reuse Date2Struct's extraction with nearest 100us rounding
            # (the source's +1 would carry the last instant into hour 24).
            date = Path("T/Kernel/KDate.HC").read_text("latin1")
            fields = date[date.index("  _ds->sec10000=ModU64"):date.index("I64 FirstDayOfMon")]
            text = ("{\n  I64 k; CDate sample=PortClockDate,day=0;\n"
                    + text[text.index("  MemSet(_ds"):text.index("  PUSHFD")]
                    + """  day.date=sample.date;
  Date2Struct(_ds,day);
  k=(sample.time*864000000+0x80000000)>>32;
  if(k>=864000000)k=863999999;
""" + fields[:fields.index("}")] + text[text.index("  if (_ds->mon>12)"):])
        # December rolls into month one. Test the index before reading the
        # next entry. Preserve HolyC's left-associative shift precedence.
        text = text.replace("ds.mon=0;", "ds.mon=1;")
        text = re.sub(
            r"date>=(mon_start_days[12]\[k\+1\]) && k<11", r"k<11 && date>=\1", text
        )
        text = text.replace("<<21/(15*15*3*625)", "*2097152/(15*15*3*625)")
        text = text.replace(
            "k=(625*15*15*3*cdt.time)>>21+1;", "k=((625*15*15*3*cdt.time)>>21)+1;"
        )

    if f.path.startswith("Compiler/"):
        import frontend
        text = frontend.adapt(f, text)
    if f.path == "Compiler/PrsVar.HC" and f.name == "PrsArrayDims":
        # The dimension chain starts at dim, already a CArrayDim pointer.
        # &dim points at the 8-byte parameter slot, not the 24-byte record.
        text = text.replace("tmpad1=&dim;", "tmpad1=dim;")

    if f.path == "Adam/DolDoc/DocRecalc.HC" and f.name == "DocWordWrapDel":
        # The editor splits an editable span at the caret. DocRecalc
        # clears the first entry's transient highlighting before visiting
        # its neighbor. Ignore only that derived bit when rejoining text
        # so DocHighlight still sees complete identifiers after a move.
        text = text.replace(
            "doc_e->de_flags==doc_e2->de_flags",
            "!((doc_e->de_flags^doc_e2->de_flags)&~DOCEF_HIGHLIGHT)",
        )
    if f.path == "Adam/DolDoc/DocRecalc.HC" and f.name == "DocRecalc":
        # s usually aliases the current entry. Carry settings through a
        # cursor or other temporary entry without reading a freed block.
        text = text.replace("CDocSettings *s;", "CDocSettings *s,kept_settings;")
        text = text.replace(
            "DocEntryDel(doc,doc_e);",
            """MemCpy(&kept_settings,s,sizeof(CDocSettings));
          s=&kept_settings;
          DocEntryDel(doc,doc_e);""",
        )
    if f.path == "Adam/DolDoc/DocRecalc.HC" and f.name == "DocTmpAttr":
        text = text.replace("&& *doc_e->tag=='<'", "&& doc_e->tag && *doc_e->tag=='<'")
    if f.path == "Adam/DolDoc/DocEd.HC" and f.name == "DocEd":
        # The editor can suspend and resume linked layout in its own
        # HolyC frame. Preserve the original document height across filters
        # because their temporary view can contain just a handful of rows.
        text = text.replace("doc->win_task=Fs;", """doc->win_task=Fs;
  CDocEntry *run_at,*best_entry;
  I64 best_col;
  Bool bulk_layout=(doc->flags&DOCF_FORM)!=0 || doc->max_y>Fs->win_height*4;""", 1)
        # The linear pass skips DocWordWrapDel. Rejoin a split token
        # around the active caret through the same ISO routine before
        # dispatching a long source file to that pass.
        text = text.replace("DocRecalc(doc);", """
  if (bulk_layout && !(doc->flags&DOCF_FORM)) {
    run_at=doc->cur_entry;
    while (run_at->last!=doc && run_at->last->type_u8==DOCT_TEXT &&
           run_at->last->de_flags&DOCEF_HIGHLIGHT)
      run_at=run_at->last;
    if (run_at!=doc && run_at->type_u8==DOCT_TEXT && run_at->de_flags&DOCEF_HIGHLIGHT &&
        run_at->next!=doc && run_at->next->type_u8==DOCT_TEXT) {
      best_entry=NULL;
      best_col=0;
      DocWordWrapDel(doc,run_at,TRUE,TRUE,Fs->win_left,Fs->win_right,&best_entry,&best_col);
    }
  }
  if (!bulk_layout || !PortDocBulkLayout(doc)) DocRecalc(doc,RECALCF_HAS_CURSOR);""")
    if f.path == "Adam/DolDoc/DocRecalcLib.HC" and f.name in ("DocTop","DocBottom"):
        # The interactive terminal has no second WinMgr pass after
        # moving the cursor. Apply its cursor scroll flag now.
        text=text.replace("  DocRecalc(doc);","  DocRecalc(doc,RECALCF_HAS_CURSOR);")
    if f.name == "DocLock" and f.path == "Adam/DolDoc/DocNew.HC":
        # Single-threaded guest code cannot busy wait on another task.
        text = text.replace(
            "while (LBts(&doc->locked_flags,DOClf_LOCKED))\n      Yield;",
            "if (LBts(&doc->locked_flags,DOClf_LOCKED)) return FALSE;",
        )
    if f.name == "BreakUnlock" and f.path == "Kernel/KExcept.HC":
        # A deferred break marks the target task. Never rewrite a CPU RIP.
        text = text.replace(
            "task->rip=&Break;", "LBts(&task->task_flags,TASKf_PENDING_BREAK);"
        )
    text = re.sub(r"(?m)^[ \t]*PAUSE[ \t]*$", ";", text)
    text = re.sub(r"\b(?:reg|noreg|no_warn)\s+(?=\*|\w)", "", text)
    # Single-threaded task transitions are serialized by the page event loop.
    text = re.sub(r"(?m)^[ \t]*(PUSHFD|POPFD|CLI|STI)[ \t]*(?://[^\n]*)?$", "", text)
    text = re.sub(r"(?m)^[ \t]*#(?:help_index|help_file)[ \t]+[^\n]*", "", text)
    text = re.sub(r"(?<!\$)\$(?:WW|FG|BG|HL),[0-9]+\$(?!\$)", "", text)
    return text


def emit_file(name, lines):
    Path(name + ".inc").write_text("\n".join(lines) + "\n", encoding="ascii")


def prepare():
    import modulejobs
    items = [f for f in scan() if f.kind == "HolyC"]
    from layouts import extract_layouts
    import criticalsource

    criticalsource.emit(items,quote,emit_file)
    layouts, constants = extract_layouts()
    constants = dict(constants)
    # Preserve quoted replacement text verbatim for LexIncludeStr. This
    # leaves escape handling, nested names and adjacent strings to V5.03.
    header = Path("T/Kernel/KernelA.HH").read_text("latin1").replace("\\\n", "")
    stream_defs = re.findall(r"(?m)^#define\s+(__DATE__|__TIME__|__CMD_LINE__)\s+(#exe[^\n]+)", header)
    assert len(stream_defs) == 3
    emit_file("sysexe", [f"{{{quote(k)},{quote(body)},{len(body)+1}}}," for k,body in stream_defs])
    strings = {"BIBLE_FILENAME": bible_path()}
    for f in ["Kernel/KernelA.HH", "Compiler/CompilerA.HH", "Adam/Gr/Gr.HH"]:
        raw = Path("T", f).read_text("latin1")
        for key, text in re.findall(
            r'(?m)^#define[ \t]+(\w+)[ \t]+((?:\w+[ \t]+)?"(?:[^"\\\n]|\\.)*")[ \t]*(?://[^\n]*)?$',
            raw,
        ):
            if len(key) < 48 and (text.startswith('"') or text.split()[0] in strings):
                strings[key] = text
        for k, v in re.findall(
            r"(?m)^#define[ \t]+(\w+)[ \t]+(-?(?:0x[\da-fA-F]+|\d+))\s*(?://[^\n]*)?$",
            raw,
        ):
            try:
                constants.setdefault(k, int(v, 0))
            except ValueError:
                pass
    constants.update(
        {
            "I64_MAX": (1 << 63) - 1,
            "I64_MIN": -(1 << 63),
            "U64_MAX": (1 << 64) - 1,
            "GR_SCALE": 1 << 32,
            "QUE_VECT_U8_CNT": 512,
        }
    )
    defs = [
        f"{{{quote(key)},0x{int(val)&((1<<64)-1):X}ULL}},"
        for key, val in sorted(constants.items())
        if len(key) <= 47 and isinstance(val, int)
    ]
    emit_file("sysconstants", defs)
    emit_file(
        "sysstrings",
        [
            f"{{{quote(key)},{quote(text)},{len(text) + 1}}},"
            for key, text in sorted(strings.items())
        ],
    )
    # Forward class names may appear in pointers even without a known body.
    klass = set(layouts)
    for f in items:
        klass.update(
            re.findall(r"\b(C[A-Z][a-zA-Z0-9_]+)\b(?=\s+\*)", mask(f.head + f.body))
        )
    klass = sorted(k for k in klass if k not in scalar and len(k) < 48)
    ids = {**scalar, **{k: 256 + i for i, k in enumerate(klass)}}
    import world

    classes, fields = [], []
    from applocal import extra_layouts, class_prefix

    shadowed = {}
    extra = extra_layouts(shadowed=shadowed)
    scopes = {file: k + 1 for k, file in enumerate(sorted(extra))}
    all_records = [
        (0, name, layouts.get(name, {"size": 0, "fields": {}}), ids) for name in klass
    ]
    localdefs = []
    scope_types = {}
    for file, scope in scopes.items():
        records, defs = extra[file]
        local_ids = {
            **ids,
            **{k: 256 + len(all_records) + i for i, k in enumerate(sorted(records))},
        }
        scope_types[file] = local_ids
        all_records.extend(
            (scope, name, records[name], local_ids) for name in sorted(records)
        )
        for name, val in sorted(defs.items()):
            if isinstance(val, int) and len(name) <= 47:
                localdefs.append(f"{{{quote(name)},{scope},0x{val&((1<<64)-1):X}ULL}},")
    import budgetjobs
    budgetjobs.units(scopes,quote)
    import psalmjobs
    psalmjobs.units(scopes,quote)
    import portableunits
    portableunits.units(scopes,quote,items)
    import graphicsedit
    graphicsedit.library("Apps/GrModels/Load.HC", items, scopes, quote)
    import commjobs
    commjobs.units(scopes,quote)
    import distrojobs
    distrojobs.units(scopes,quote)
    import docdefines
    docdefines.unit(quote)
    import tour
    tour.units(quote)
    import appglobals
    apps = appglobals.Section(items, layouts, constants, extra, scope_types, scopes)
    emit_file("syslocal", localdefs)
    import formjobs
    formjobs.emit(all_records, layouts, quote)
    # A V5.03 "U16 class" has both a value type and packed fields.
    bases = {
        name: scalar[base]
        for base, name in re.findall(
            r"(?m)^(?:public\s+)?([IU](?:8|16|32|64))\s+class\s+(\w+)",
            Path("T/Kernel/KernelA.HH").read_text("latin1"),
        )
    }
    class_names = {i: name for name, i in scalar.items()}
    class_names[1] = "U0"
    emit_file("sysclassnames", [f"[{i}]={quote(n)}," for i, n in class_names.items()])
    # Keep the scalar IDs in value positions. For size and offset,
    # use the packed members from the same KernelA catalog.
    views = []
    measured = [(-1, name, layouts[name], ids) for name in sorted(scalar.keys() & layouts.keys())]
    for scope, name, r, local_ids in all_records + measured:
        start = len(fields)
        for key, field in r.get("members", r["fields"].items()):
            target = field["type"].replace(" ", "")
            ty = local_ids.get(target.rstrip("*"), 0)
            if not ty:
                continue
            ty += 65536 * target.count("*")
            ty = callback_field(field, ty)
            fields.append(f'{{{quote(key)},{ty},{field["offset"]},{field["count"]}}},')
        if scope == -1:
            views.append(f'{{{quote(name)},{scalar[name]},{r["size"]},{start},{len(fields)}}},')
            continue
        classes.append(
            f'{{{quote(name)},{int(r["size"])},{start},{len(fields)},{scope},{0 if scope else bases.get(name,0)}}},'
        )
    emit_file("sysclasses", classes)
    emit_file("sysviews", views)
    emit_file("sysfields", fields + ["{NULL,0,0,0}"])
    import packedcontext
    headers = public_prototypes()
    signatures, cases, default_text = [], [], {}
    # Intern default vectors. Most signatures have only zero default bits.
    default_vectors = {}
    bits = []
    for i, f in enumerate(items):
        from collections import ChainMap
        scope_constants=ChainMap(extra[f.path][1],constants) if f.path in extra else constants
        # The service ABI coalesces most scalar types to I64. An extern
        # declaration must still match the original type and pointer depth.
        prototype=[]
        sig = parameters(f, scope_constants, scope_types.get(f.path, ids), prototype)
        sig = inherited_defaults(f, headers, sig, prototype, scope_constants, scope_types.get(f.path, ids))
        shape = ("(const U32[]){"+",".join(map(str,prototype))+"}"
                 if sig and all(prototype) else "NULL")
        body = None
        group = f.path.split("/")[0]
        core = group in ("Kernel", "Compiler", "Adam") or (
            f.path=="Misc/OSTestSuite.HC" and f.name=="OSTestSuite") or (
            f.path=="HomeSys.HC" and f.name in ("SrvStartUp","UserStartUp")) or (
            f.path=="HomeKeyPlugIns.HC" and f.name in ("TimeIns","MyPutKey")) or (
            f.path=="Demo/AcctExample/HomeKeyPlugIns.HC" and f.name in ("FileLinkIns","DirLinksIns"))
        import jukes
        core = core or jukes.public(f) or (f.path,f.name) in (commjobs.CHECK,commjobs.PICK) or distrojobs.public(f)
        row = dict(id=i, file=f.path, line=f.line, name=f.name, core=core)
        variadic = False
        if sig is None:
            row["error"] = "unsupported signature"
            n, flags, defaults, status, values = -1, 0, 0, 0, [0]
        else:
            n, flags, defaults, status, values, h, variadic = sig
            # A recursive procedure that opens a modal menu needs one
            # suspended frame per depth. Bind its recursive calls through
            # its own linked slot, keeping the original signature and body.
            if (f.path, f.name) in (("Demo/Graphics/Hanoi.HC", "MoveDisks"),
                                     ("Adam/Opt/Utils/Diff.HC", "DiffSub"),
                                     ("Adam/Opt/Utils/Merge.HC", "Merge2")):
                h = h.replace(f.name + "(", "__frame_" + f.name + "(", 1)
            body = class_prefix(shadowed, f.path, f.line) + h + "\n" + apps.lower(f, source_body(f))
            body = packedcontext.aot(f,body,layouts["CDC"])
            if re.search(
                r"\b(asm|noasm)\s*\{|\b(?:IRET|INVLPG|PUSHAD|POPAD|HLT|RDTSC|WRMSR|RDMSR)\b",
                mask(body),
            ):
                row["error"] = "assembly excluded"
                body = None
            # The Mem32 shared view has no controller registers. Do not
            # link V5.03 routines that use it as a physical MMIO base.
            if body and "uncached_alias" in body and re.search(
                    r"\bdev\s*\.\s*uncached_alias\s*\+", mask(body)):
                row["error"] = "physical device address excluded"
                body = None
            if len(h) > 2048 or len(f.name) > 47:
                body = None
                row["error"] = "signature too long"
        # PC-specific code belongs to the replaced platform, including
        # the old compiler backend, debugger, binary loader and disassembler.
        if (
            f.path.startswith(
                (
                    "Compiler/Back",
                    "Compiler/Asm",
                    "Compiler/UAsm",
                    "Compiler/Templates",
                    "Compiler/OptPass789A.HC",
                    "Kernel/BlkDev/DskATA",
                    "Kernel/BlkDev/DskAHCI",
                    "Adam/Opt/Boot/BootMHDIns.HC",
                )
            )
            or (f.path=="Kernel/KLoad.HC" and not modulejobs.selected(f))
            or (f.path=="Kernel/KDbg.HC" and f.name not in consoleport.DIAGNOSTICS)
            or (f.name.startswith(("VGA", "Vga")) and (f.path,f.name) not in (("Kernel/Display.HC","VGAFlush"),("Demo/Lectures/GraphicsCPULoad.HC","VGAPattern")))
        ):
            # The byte sinks in BackLib and AsmLib have no architecture
            # dependencies. CmpJoin uses them for the Wasm module prefix.
            import asmdataport, datarefs
            portable = ((f.path==oldrecord.FILE and f.name in oldrecord.PORTABLE) or
                        (f.path==datarefs.FILE and f.name in datarefs.ROUTINES) or
                        (f.path=="Compiler/Asm.HC" and f.name in asmdataport.DATA) or (f.path=="Kernel/BlkDev/DskATA.HC" and f.name in ("ATARBlks","ATAWBlks","ATAReadBlks","ATAWriteBlks")) or
                        (f.path=="Compiler/UAsm.HC" and f.name in ("U","Un","Ui","UAsmHashLoad","InstEntriesCompare","InstEntryFind")) or
                        (f.path=="Compiler/AsmInit.HC" and f.name in ("AsmHashLoad","AsmPrsInsFlags")) or
                        wasmbackend.selected(f) or (f.path=="Compiler/BackLib.HC" and f.name in
                         ("ICU8","ICU16","ICU24","ICU32","ICU64")) or
                        (f.path==opticaljobs.FILE and f.name in opticaljobs.TRANSFERS) or
                        (f.path==opticaljobs.PROBE and f.name in opticaljobs.DISCOVERY) or
                        (f.path==driverep.FILE and f.name in driverep.REPORTS) or
                        (f.path=="Compiler/AsmLib.HC" and f.name in
                         ("AOTStoreCodeU8","AOTStoreCodeU32","AOTStoreCodeU64","AOTStoreCodeU8At","AsmLineLst","AsmLexExpression")))
            if not portable:
                body = None
                row["error"] = "platform-specific body excluded"
        text_mask = class_mask = 0
        for j, value in enumerate(values):
            if value is LAST_CLASS:
                class_mask |= 1 << j
                values[j] = 0
            elif isinstance(value, str):
                text_mask |= 1 << j
                values[j] = default_text.setdefault(value, len(default_text))
        key = tuple(values + [0] * (16 - len(values)))
        if key not in default_vectors:
            default_vectors[key] = len(bits)
            bits.extend(key)
        dat = default_vectors[key]
        # Retain the original source identity for audit and tracing. Publish
        # only the new data-reader signature under a distinct command name.
        entry = isojobs.READER if isojobs.extent_source(f) else f.name
        if entry != f.name:
            body = body.replace(f.name + "(", entry + "(", 1)
            row["entry"] = entry
        signatures.append(
            f"{{{quote(entry)},{quote(f.path)},{int(core)},{scopes.get(f.path,0)},{n},{flags},{defaults},{status},nativeDefaultBits+{dat},{text_mask},{class_mask},{int(variadic)},{shape}}},"
        )
        row["body"] = body
        cases.append(row)
    # Resolve same-named local procedures at build time without making
    # either unit's internal names globally visible to the prompt.
    import homekeys
    account_key, = (i for i,f in enumerate(items)
                    if f.path == homekeys.ACCOUNT_KEYS and f.name == "MyPutKey")
    emit_file("sysbindings", [f'{{"PortAccountKey",{account_key}}},']+packedcontext.bindings(items))
    world.emit(layouts, constants, ids, apps, cases)
    emit_file("sysdefaults", [quote(text) + "," for text in default_text])
    emit_file("sysdefaultbits", [f"0x{x:X}ULL," for x in bits])
    # Bind the two verified single-mesh loops by source identity. User
    # functions with the same name keep their own compiled implementation.
    mesh_ids=[]
    for macro,source,name in (("BLEND","Adam/Gr/GrSpritePlot.HC","SpriteInterpolate"),
                              ("ROTATE","Adam/Gr/SpriteEd.HC","SpriteTransform")):
        target, = (i for i,f in enumerate(items) if f.path==source and f.name==name)
        mesh_ids.append(f"#define ID_SPRITE_{macro} (NATIVE_ID+{target})")
    extent, = (i for i,f in enumerate(items) if isojobs.extent_source(f))
    emit_file("isoids", [f"#define ID_DVD_EXTENT (NATIVE_ID+{extent})"])
    emit_file("meshids",mesh_ids)
    emit_file("syssignatures", signatures)
    import helpjobs
    helpjobs.emit(items,constants,quote)
    emit_file("sourcelinks", [quote(f"FL:T:/{x.path},{x.line}")+"," for x in items])
    return cases


def link(cases, output):
    subprocess.run(
        ["node", "link.cjs", str(output)],
        input=json.dumps(cases).encode(),
        check=True,
    )
