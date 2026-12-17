"""Retarget BackB/BackC bit operations, preserving V5.03's one-bit rewrites."""

import re

MASKS={"ICAndEqu":("IC_BTR","IC_AND"),"ICOrEqu":("IC_BTS","IC_OR"),
       "ICXorEqu":("IC_BTC","IC_XOR")}


def selected(f):
    return ((f.path=="Compiler/BackC.HC" and f.name in MASKS) or
            (f.path=="Compiler/BackB.HC" and f.name=="ICBitOps"))


def update(s,name):
    # Keep all three complete V5.03 bodies, including the inverse mask,
    # Bsf/Bsr single-bit test, unused-result test and Or's size threshold.
    # Only the operation arguments change, to symbolic IC codes.
    bit,regular=MASKS[name]
    s,n=re.subn(r"(ICBitOps\(tmpi,&tmpi->arg2,&tmpi->arg1,tmpi,)[^;]+?,rip2\);",
                r"\1"+bit+","+bit+",rip2);",s)
    assert n==1
    s,n=re.subn(r"(tmpi->arg2.disp,)[^,;]+,rip2\);",r"\1"+regular+",rip2);",s)
    assert n==1
    return s[s.index("{"):]


def lower(f,s):
    if f.name in MASKS:
        return update(s,f.name)
    # Preserve direct vs indirect selection and both copies of the
    # index-local / immediate fallback. Indirect disp is the local holding
    # a checked load, not an address accessible to the generated module.
    start=s.index("  Bool res_not_used=")
    end=s.index("  if (!res_not_used)",start)
    lead=s[start:end]
    lead=lead[:lead.index("  I64 r1,")]+"""  I64 r1,r2,mask=tmpi->res.disp;
  if (mask<0 || mask>=128 || arg1->reg>=128 || arg2->reg>=128)
    throw('WasmArg');
"""+lead[lead.index("  if (tmpi->ic_flags & ICF_BY_VAL)"):]
    a=lead.index("    t2=arg2->type")
    b=lead.index("    if (arg1->type",a)
    c=lead.index("    t2=MDF_DISP",b)
    d=lead.index("    if (arg1->type",c)
    assert lead[b:c].startswith("    if (arg1->type&MDF_REG")
    lead=lead[:a]+"    r2=arg2->reg;\n"+lead[b:c]+"""    r2=arg2->disp;
    if (r2<0 || r2>=128) throw('WasmArg');
"""+lead[d:]
    lead,n=re.subn(r"arg1->reg!=\w+\|\|res_not_used","arg1->reg!=tmpi->res.reg||res_not_used",lead)
    assert n==2
    lead,n=re.subn(r"ICMov\([^;]+;\s*r1=\w+;", """r1=mask;
      ICU16(tmpi,0x20+(arg1->reg<<8));
      ICU16(tmpi,0x21+(r1<<8));""",lead)
    assert n==2
    # An immediate shift count from 0 through 63 is a single signed LEB
    # byte. The old bit remains below the new value for Bts/Btr/Btc.
    # Equ rewrites need only the updated value for normal writeback.
    at=s.index("  if (arg1->type&MDF_IMM && arg1->disp<64) {",end)
    test=s[at:s.index("\n",at)]
    return "{\n"+lead+"""
  if (r2==mask || arg1->type&MDF_IMM && arg1->disp<0)
    throw('WasmArg');
  ICU16(tmpi,0x0142);
"""+test+"""
    ICU16(tmpi,0x42+(arg1->disp<<8));
    op=op_imm;
  } else
    ICU16(tmpi,0x20+(r1<<8));
  ICU8(tmpi,0x86);
  ICU16(tmpi,0x21+(mask<<8));
  if (tmpi->ic_flags&ICF_LOCK && op!=IC_BT) {
    if (op<IC_LBTS || op>IC_LBTC) throw('WasmArg');
    op=op-IC_LBTS+IC_BTS;
  }
  if (!res_not_used) {
    ICU16(tmpi,0x20+(r2<<8));
    ICU16(tmpi,0x20+(mask<<8));
    ICU32(tmpi,0xAD455083);
  }
  if (op!=IC_BT) {
    ICU16(tmpi,0x20+(r2<<8));
    ICU16(tmpi,0x20+(mask<<8));
    switch (op) {
      case IC_BTS: ICU8(tmpi,0x84); break;
      case IC_BTR: ICU24(tmpi,0x857F42); ICU8(tmpi,0x83); break;
      case IC_BTC: ICU8(tmpi,0x85); break;
      default: throw('WasmArg');
    }
  }
}"""
