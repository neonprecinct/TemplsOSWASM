"""BackFA/FB real templates and updates retargeted to Wasm stack values."""

import re
from pathlib import Path
from unarybackend import truncation


def selected(f):
    return ((f.path=="Compiler/BackFA.HC" and
             f.name in {"ICCopyTemplate","ICFCvt2","ICFMod","ICFPow","ICFModEqu"}) or
            (f.path=="Compiler/BackFB.HC" and f.name in {"ICFOpEqu","ICFTemplateFun"}))


def lower(f,s):
    pos=re.search(r"#define CN_INST\s+(\d+)",
                  Path("T/Compiler/BackFA.HC").read_text("latin1"))[1]
    s=s.replace("CN_INST",pos)
    if f.name=="ICCopyTemplate":
        return template(s)
    if f.name=="ICFCvt2":
        return convert(s)
    if f.name in ("ICFModEqu","ICFOpEqu"):
        return update(s,f.name=="ICFModEqu")
    if f.name=="ICFPow":
        # SYS_POW is resolved by the service ABI at compile time. Both
        # standalone and live modules use the same Wasm function import,
        # eliminating address patching and import relocations.
        assert 'HashFind("SYS_POW"' in s
        s=s[s.index("  ICMov("):s.index("  if (cc->flags&CCF_AOT_COMPILE)")]+"""
  ICU32(tmpi,0x00420042);
  ICU32(tmpi,0x00420042);
  ICU16(tmpi,0x0010);
"""+s[s.index("  tmpi->ic_flags&=~ICF_CODE_FINAL;"):s.rindex("  ICMov(")]
    else:
        # Result values stay on the operand stack for the consumer. A
        # linked real producer also avoids reloading the argument.
        s=s[s.index("  Bool dont_push_float,"):s.index(";",s.index("  ICCopyTemplate("))+1]
    s,n=re.subn(r"ICMov\([^;]+?tmpi->arg([12])\.type,[^;]+;",
                r"ICU16(tmpi,0x20+(tmpi->arg\1.reg<<8));",s)
    assert n=={"ICFPow":2,"ICFMod":4,"ICFTemplateFun":1}[f.name]
    return """{
  if (tmpi->arg1.reg>=128 || tmpi->arg2.reg>=128) throw('WasmArg');
"""+s+"\n}"


def variant(op,mode):
    # The input and output may be a typed f64 from a linked neighbor
    # or a bit-preserving i64 at the ordinary HolyC expression boundary.
    push=mode&1
    pop=mode&2
    if op in ("SIN","MOD"):
        # Sin through ATan and FMod use the ordinary checked service ID
        # supplied by the caller. Pad the remaining ABI arguments.
        return ([0xBD] if push else [])+[0x42,0]*(4 if op=="MOD" else 5)+[0x10,0]+([0xBF] if pop else [])
    if op=="SQR":
        # Keep only one evaluation of the argument. 126 is the same
        # expression scratch local used for scalar conversion.
        code=([0xBD] if push else [])+[0x22,126,0xBF,0x20,126,0xBF,0xA2]
    else:
        code=([] if push else [0xBF])+[0x99 if op=="ABS" else 0x9F]
    return code+([] if pop else [0xBD])


def template(s):
    # Keep ICCopyTemplate's push/pop decisions, copy and compiler note.
    # Replace the source tables by short, newly authored Wasm sequences.
    # No native template image or address ever enters the guest module.
    a=s.index("  if (!off_the_record)")
    b=s.index("  MemCpy(",a)
    c=s.index("  tmpi->ic_cnt+=i;",b)
    head=s[a:b]
    variants={"_dont_push2":1,"_dont_push_pop":3,"_dont_push":1,"_dont_pop":2,"":0}
    head,n=re.subn(r"ptr=cmp_templates(\w*)\[op\];\s*i=[^;]+;",
                   lambda m:"mode="+str(variants[m[1]])+";",head)
    assert n==5
    head=head.replace("if (!i)","if (mode<0)")
    # SignI64 is an off-the-record integer template. Save the input
    # once and return (x>0)-(x<0) extended from i32 to a signed i64.
    sign=bytes([0x22,126,0x42,0,0x55,0x20,126,0x42,0,0x53,0x6B,0xAC])
    cases=["    case CMP_TEMPLATE_SIGN_I64:",
           "      if (!off_the_record || mode || tmpi->ic_code!=IC_SIGN_I64) throw('WasmArg');",
           f"      bytes[0]=0x{int.from_bytes(sign[:8],'little'):X};",
           f"      bytes[1]=0x{int.from_bytes(sign[8:],'little'):X}; i={len(sign)}; break;"]
    # IC_STRLEN enters with the service and checked string argument
    # already on the operand stack. Supply the remaining ABI fields.
    length=bytes([0x42,0]*5+[0x10,0])
    cases+=["    case CMP_TEMPLATE_STRLEN:",
            "      if (!off_the_record || mode || tmpi->ic_code!=IC_STRLEN) throw('WasmArg');",
            f"      bytes[0]=0x{int.from_bytes(length[:8],'little'):X};",
            f"      bytes[1]=0x{int.from_bytes(length[8:],'little'):X}; i={len(length)}; break;"]
    for op in ("MOD","SQR","ABS","SQRT","SIN"):
        label="SIN...CMP_TEMPLATE_ATAN" if op=="SIN" else op
        cases.append("    case CMP_TEMPLATE_"+label+":\n      switch (mode) {")
        for mode in range(4):
            payload=bytes(variant(op,mode))
            assert len(payload)<=16
            values=[]
            for j in range(0,len(payload),8):
                word=int.from_bytes(payload[j:j+8],"little")
                values.append(f"bytes[{j//8}]=0x{word:X};")
            cases.append(f"        case {mode}: {' '.join(values)} i={len(payload)}; break;")
        cases.append("      }\n      break;")
    return """{
  Bool dont_push_float,dont_pop_float,alt;
  U64 bytes[2];
  U8 *ptr=bytes;
  I64 i=0,mode=-1;
"""+head+"""  switch (op) {
"""+"\n".join(cases)+"""
    default: throw('WasmArg');
  }
  if (!i || tmpi->ic_cnt+i>IC_BODY_SIZE) throw('WasmArg');
"""+s[b:c]+s[c:]


def convert(s):
    # Non-linkable conversion in a compound update. Accept the loaded
    # operand's local, or a result already left on the operand stack.
    a=s.index("  if (to_int) {")
    b=s.index("    op1=",a)
    c=s.index("  cc->last_dont_pushable")
    return """{
  if (r1<0 || r1>=128 || r2<0 || r2>=128) throw('WasmArg');
"""+s[a:b]+truncation()+"""
  } else {
    ICU16(tmpi,0x20+(r2<<8));
    if (t2.raw_type==RT_U64) ICU8(tmpi,0xBA);
    else ICU8(tmpi,0xB9);
    ICU8(tmpi,0xBD);
  }
"""+s[c:]


def update(s,mod):
    # Memory and global operands were captured into a separate local by
    # the checked load path. Keep the V5.03 direct/indirect split and
    # convert back to integer *before* typed narrowing and writeback.
    a=s.index("  CmpSetFloatOpPushPop(")
    b=s.index("  if (tmpi->ic_flags & ICF_BY_VAL)",a)
    c=s.index("\n",b)
    check=re.search(r"if \(tmpi->arg1_type_pointed_to!=RT_F64\)",s)[0]
    get=s[a:c]+"""
    target=tmpi->arg1.reg;
  } else
    target=tmpi->arg1.disp;
  if (target<0 || target>=128 || tmpi->arg2.reg>=128 || dont_push_float)
    throw('WasmArg');
  """+check+"""
    ICFCvt2(cc,tmpi,tmpi->res.reg,tmpi->arg1.type,target,0,FALSE,rip);
  else
    ICU16(tmpi,0x20+(target<<8));
"""
    if mod:
        body="  ICU16(tmpi,0x20+(tmpi->arg2.reg<<8));\n  "
        body+=re.search(r"ICCopyTemplate\([^;]+;",s)[0]
    else:
        # The Wasm binary operator consumes (target, rhs) in that order.
        # Use the native Wasm sub/div here without reversing the values.
        assert s.count("switch (op.u8[0])")==2
        note=re.search(r"CmpNoteFloatOp\([^;]+;",s)[0]
        body="""  ICU8(tmpi,0xBF);
  ICU24(tmpi,0xBF0020+(tmpi->arg2.reg<<8));
  switch (op) {
    case IC_ADD: op=0xA0; break;
    case IC_SUB: op=0xA1; break;
    case IC_MUL: op=0xA2; break;
    case IC_DIV: op=0xA3; break;
    default: throw('WasmArg');
  }
  ICU8(tmpi,op);
  ICU8(tmpi,0xBD);
  """+note
    return """{
  I64 target;
  Bool dont_push_float,dont_pop_float;
"""+get+body+"\n  "+check+"""
    ICFCvt2(cc,tmpi,tmpi->res.reg,MDF_REG+RT_F64,target,0,TRUE,rip);
}"""
