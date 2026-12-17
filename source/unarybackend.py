"""Retarget the V5.03 unary and numeric-conversion family to Wasm."""

import re
from pathlib import Path


def selected(f):
    return ((f.path=="Compiler/BackLib.HC" and f.name=="ICSlashOp") or
            (f.path=="Compiler/BackB.HC" and
             f.name in {"ICUnaries","ICToUpper","ICToI64","ICToF64"}) or
            (f.path=="Compiler/BackFA.HC" and
             f.name in {"ICFCvt","ICFUnaryMinus","CmpNoteFloatOp","CmpSetFloatOpPushPop"}))


def lower(f,s):
    if f.name=="ICSlashOp":
        import groupbackend
        return groupbackend.lower(s)
    if f.name=="ICUnaries":
        # BackB receives the operand already in its Wasm local. The
        # result remains on the value stack for the enclosing expression.
        assert s.count("ICMov(")==2 and s.count("ICSlashOp(")==1
        call=re.search(r"ICSlashOp\([^;]+;",s)[0]
        return """{
  if(op!=IC_COM && op!=IC_UNARY_MINUS)throw('WasmArg');
  """+call.replace("REG_RAX","tmpi->arg1.reg")+"""
}"""
    # These constants are private to BackFA, absent from public headers.
    defs=re.findall(r"^#define\s+(CN_\w+)\s+(\d+)",Path("T/Compiler/BackFA.HC").read_text("latin1"),re.M)
    for key,value in defs:
        s=re.sub(r"\b"+key+r"\b",value,s)
    if f.name=="CmpSetFloatOpPushPop":
        return s
    if f.name=="CmpNoteFloatOp":
        # The first operand's actual Wasm local replaces the old fixed
        # result register. Retain the V5.03 pass-7 producer/consumer link.
        return s.replace("!=REG_R8","!=tmpi->arg1.reg")
    if f.name in ("ICToI64","ICToF64"):
        # Preserve the two original ICFCvt requests, including their
        # direction and CN_INST site. Use a local for the scratch result.
        return s.replace("ICFCvt(cc,tmpi,REG_RAX,", "ICFCvt(cc,tmpi,tmpi->res.reg,")
    if f.name=="ICFCvt":
        return convert(s)
    if f.name=="ICFUnaryMinus":
        return negate(s)
    # Both original routines load the operand once. The Wasm local is
    # ready, and a result on the operand stack needs no final move.
    s=s[s.index("{"):]
    s,n=re.subn(r"ICMov\([^;]+;", "ICU16(tmpi,0x20+(tmpi->arg1.reg<<8));",s,count=1)
    assert n==1
    s=s.replace("{","{\n  if (tmpi->arg1.reg>=128) throw('WasmArg');",1)
    if f.name=="ICToUpper":
        # Subtract 32 iff (U64)(ch-'a') < 26, using Wasm select.
        return s[:s.index("  ICU32(")]+"""  ICU24(tmpi,0x7D2042);
  ICU16(tmpi,0x20+(tmpi->arg1.reg<<8));
  ICU16(tmpi,0x20+(tmpi->arg1.reg<<8));
  ICU32(tmpi,0x7D00E142);
  ICU32(tmpi,0x1B541A42);
}"""
    raise AssertionError(f.name)


def truncation():
    # Share the scalar compiler's finite/range guard. Emit these exact
    # Wasm bytes via the source byte sinks, specializing the scratch local.
    text=Path("lexwasm.h").read_text()
    body=text.split("#define CHECKED_TRUNC64(slot)",1)[1].split("static void",1)[0]
    ops=body.replace("\\","").split(",")
    assert len(ops)==27
    lines=[]
    while ops:
        n=4 if len(ops)>=4 else 2 if len(ops)>1 else 1
        chunk=ops[:n]
        del ops[:n]
        value=0
        expr=[]
        for i,op in enumerate(chunk):
            if op.strip()=="slot":
                expr.append(f"(r1<<{i*8})")
            else:
                value|=int(op,0)<<(i*8)
        expr.append(hex(value))
        lines.append(f"    ICU{8*n}(tmpi,{'+'.join(expr)});")
    return "\n".join(lines)


def convert(s):
    # The V5.03 direction chooses integer vs real conversion. An incoming
    # linked producer leaves a typed F64 on the Wasm stack. Otherwise
    # operands live in the standard i64-shaped locals.
    a=s.index("  CmpSetFloatOpPushPop(")
    b=s.index("    if (!(t2.raw_type",a)
    c=s.index("  if (to_int)\n    CmpNoteFloatOp",b)
    d=s.index("  if (dont_pop_float)",c)
    return """{
  Bool dont_push_float,dont_pop_float;
  if (r1<0 || r1>=128 || r2<0 || r2>=128) throw('WasmArg');
  if (to_int && t2.raw_type!=RT_F64 || !to_int && t2.raw_type==RT_F64) {
    ICU16(tmpi,0x20+(r2<<8));
    return;
  }
"""+s[a:b]+"""    ICU16(tmpi,0x20+(r2<<8));
  } else if (to_int)
    ICU8(tmpi,0xBD);
"""+s[c:d]+"""  if (to_int) {
"""+truncation()+"""
  } else {
    if (t2.raw_type==RT_U64) ICU8(tmpi,0xBA);
    else ICU8(tmpi,0xB9);
    if (!dont_pop_float) ICU8(tmpi,0xBD);
  }
}"""


def negate(s):
    # A literal can be encoded directly as F64 bits, preserving -0 and
    # NaN payloads. Other expressions have already been evaluated once.
    a=s.index("  CmpSetFloatOpPushPop(")
    b=s.index("    if (arg1->type.raw_type",a)
    c=s.index("      if (arg1->type&MDF_IMM)",b)
    d=s.index("  CmpNoteFloatOp(",c)
    e=s.index("  if (dont_pop_float)",d)
    return """{
  CICArg *arg1=&tmpi->arg1;
  Bool dont_push_float,dont_pop_float;
  if (arg1->reg>=128) throw('WasmArg');
"""+s[a:b]+s[c:s.index("\n",c)]+"""
        ICU8(tmpi,0x44);
        ICU64(tmpi,arg1->disp);
      } else
        ICU24(tmpi,0xBF0020+(arg1->reg<<8));
  }
  ICU8(tmpi,0x9A);
"""+s[d:e]+"""  if (!dont_pop_float) ICU8(tmpi,0xBD);
}"""
