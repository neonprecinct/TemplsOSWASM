"""V5.03 BackB and BackFB branch selectors for structured Wasm functions."""

from pathlib import Path
import re


def selected(f):
    return ((f.path=="Compiler/BackB.HC" and
             f.name in {"ICCmpAndBranch","ICTestAndBranch","ICFlagBranch"}) or
            (f.path=="Compiler/BackFB.HC" and f.name=="ICFCmpAndBranch"))


def lower(f,s):
    lowered = {"ICFlagBranch":branch,"ICTestAndBranch":test,"ICCmpAndBranch":compare,
            "ICFCmpAndBranch":real}[f.name](s)
    # Wasm uses integer branch depths. The ISO stores its labels in
    # CCodeMisc.addr, typed as a pointer for the original target.
    if f.name=="ICFlagBranch":
        return lowered.replace("lb->addr", "lb->addr(I64)")
    if f.name=="ICCmpAndBranch":
        return lowered.replace("I32_MIN<=j<=I32_MAX", "I32_MIN<=j && j<=I32_MAX")
    return lowered


def branch(s):
    # Preserve OptLabelFwd and the V5.03 short/long jump selection.
    # Targets are block indices. rip names the next unclosed block.
    # A forward br_if has an unsigned LEB depth. Back edges re-enter
    # the dispatch loop, which checks the execution budget.
    a=s.index("  lb=OptLabelFwd(")
    b=s.index("    i=lb->addr-",a)
    c=s.index("    if (I8_MIN<=i<=I8_MAX)",b)
    d=s.index("    i=lb->addr-",c)
    e=s.index("  } else {\n    tmpi->ic_flags&=~ICF_SHORT_JMP;",d)
    f=s.index("    i=lb->addr-",e)
    return """{
  I64 i,j;
  Bool short_jmp;
  CCodeMisc *lb;
  tmpi->ic_last_start=tmpi->ic_cnt;
  if (is==IC_BR_ZERO)
    ICU8(tmpi,0x45);
  else if (is!=IC_BR_NOT_ZERO)
    throw('WasmArg');
"""+s[a:b]+"""    i=lb->addr-rip;
"""+s[c:d].replace("I8_MIN<=i<=I8_MAX","i>=0 && i<=I8_MAX")+"""    i=lb->addr-rip;
    if (i<0 || i>127) throw('WasmArg');
    ICU16(tmpi,0x0D+(i<<8));
"""+s[e:f]+"""    i=lb->addr-rip;
    if (i>=0) {
      if (i<128 || i>=16384) throw('WasmArg');
      ICU24(tmpi,0x800D+((i&127)<<8)+((i>>7)<<16));
    } else {
      j=lb->addr+1;
      i=tmpi->res.disp+1;
      if (j<1 || j>=8192 || i<1 || i>=16384 || tmpi->res.reg>=128)
        throw('WasmArg');
      ICU24(tmpi,0x424004);
      if (j<64) ICU8(tmpi,j);
      else ICU16(tmpi,j&127|128|((j>>7)<<8));
      ICU24(tmpi,0x0C0021+(tmpi->res.reg<<8));
      if (i<128) ICU8(tmpi,i);
      else ICU16(tmpi,i&127|128|((i>>7)<<8));
      ICU8(tmpi,0x0B);
    }
  }
}"""


def test(s):
    # A byte literal can be decided at compilation. ICTest implements
    # truth on the other types, including typed F64 NaNs and signed zero.
    a=s.index("  if (!(tmpi->arg1.type&MDF_REG))")
    b=s.index("      i=ICModr1",a)
    c=s.index("  } else\n    ICTest(tmpi,tmpi->arg1.reg);",b)
    d=s.index("  rip+=",c)
    return """{
  if (tmpi->arg1.reg>=128) throw('WasmArg');
"""+s[a:b].replace("MDG_DISP_SIB_RIP","MDF_IMM")+"""      ICU16(tmpi,0x41+((tmpi->arg1.disp!=0)<<8));
    } else
      ICTest(tmpi,tmpi->arg1.reg);
"""+s[c:d]+"""  ICFlagBranch(tmpi,rip,is,buf);
}"""


def compare(s):
    # Keep the immediate exchange and reversed predicates, signed/unsigned
    # selection, and middle operand of a comparison chain. Small signed
    # immediates use SLEB. Larger ones are already in an evaluated local.
    a=s.index("  CICArg *arg1=")
    b=s.index("    if (!has_res",a)
    c=s.index("    if (has_res) {",b)
    d=s.index("      if (!swap) {",c)
    e=s.index("    r1=arg1->reg;\n    r2=arg2->reg;",d)
    g=s.index("    t2=arg2->type;",e)
    return """{
  I64 r1,r2,j,res_reg;
  Bool swap;
"""+s[a:b]+"""    r1=arg1->reg;
    if (r1>=128) throw('WasmArg');
    ICU16(tmpi,0x20+(r1<<8));
    if (!j && (is==0x51 || is==0x52)) {
      ICU8(tmpi,0x50);
      if (is==0x52) ICU8(tmpi,0x45);
      is=0;
    } else {
      ICU8(tmpi,0x42);
      while (j< -64 || j>63) {
        ICU8(tmpi,j&127|128);
        j>>=7;
      }
      ICU8(tmpi,j&127);
    }
"""+s[c:d]+"""      if (!swap) res_reg=arg2->reg;
      else res_reg=r1;
    }
  } else {
"""+s[e:g]+"""    if (r1>=128 || r2>=128) throw('WasmArg');
    ICU16(tmpi,0x20+(r1<<8));
    ICU16(tmpi,0x20+(r2<<8));
    if (has_res) res_reg=r2;
  }
  if (is) {
    if (is<0x51 || is>0x5A) throw('WasmArg');
    ICU8(tmpi,is);
  }
  ICFlagBranch(tmpi,rip,rip2,buf);
  if (has_res) {
    if (res_reg<0 || res_reg>=128) throw('WasmArg');
    ICU32(tmpi,0x70210020+(res_reg<<8));
  }
}"""


def real(s):
    # Retain the alternate ordering and comparison-chain policy. Wasm
    # takes the left operand first. Invert the *Boolean* after comparing
    # rather than exchanging < with >=, which disagree on unordered input.
    a=s.index("  if (tmpi->ic_flags&ICF_ALT_TEMPLATE)")
    b=s.index("  if (cc->flags",a)
    c=s.index("  if (!alt)\n    us=not_us;",b)
    d=s.index("  if (builtin2)",c)
    e=s.index("  CmpNoteFloatOp(",d)
    g=s.index("    if (r2.u8",e)
    pos=re.search(r"#define CN_INST\s+(\d+)",
                  Path("T/Compiler/BackFA.HC").read_text("latin1"))[1]
    return """{
  CICArg *arg1,*arg2;
  Bool alt;
"""+s[a:b]+s[c:d]+"""  if (arg1->reg>=128 || arg2->reg>=128 || us<0x61 || us>0x66)
    throw('WasmArg');
  ICU24(tmpi,0xBF0020+(arg1->reg<<8));
  ICU24(tmpi,0xBF0020+(arg2->reg<<8));
  ICU8(tmpi,us);
"""+s[e:g].replace("CN_INST",pos)+"""    ICU32(tmpi,0x70210020+(tmpi->arg2.reg<<8));
  }
  ICFlagBranch(tmpi,rip,rip2,buf);
}"""
