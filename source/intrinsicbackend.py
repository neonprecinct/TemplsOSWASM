"""V5.03 BackC integer intrinsics retargeted to Wasm local operands."""

import re

NAMES=("ICMinMax","ICSqr","ICModU64","ICSwap")


def selected(f):
    return f.path=="Compiler/BackC.HC" and f.name in NAMES


def line(s,text):
    at=s.index(text)
    return s[at:s.index("\n",at)]


def minmax(s):
    # Preserve BackC's choice of the comparison operands and its
    # accumulator alias check. Immediate operands have been materialized
    # once in locals. Only a conflicting source needs a scratch copy.
    a=s.index("  if (tmpi->arg2.type==MDF_REG+RT_I64")
    outer=s[a:s.index("    if (r1>7)",a)]
    outer=re.sub(r"tmpi->arg2.reg!=\w+", "tmpi->arg2.reg!=tmpi->res.reg",outer)
    second=line(s,"    if (tmpi->arg1.reg==")
    second=re.sub(r"tmpi->arg1.reg==\w+", "tmpi->arg1.reg==tmpi->res.reg",second)
    second=second.replace("MDG_REG_DISP_SIB","MDF_REG")
    inner=s[s.index("      if (tmpi->arg1.type==MDF_REG+RT_I64"):]
    inner=inner[:inner.index("if (r1>7)")].rstrip()
    return """{
  I64 r1,r2;
  if (op<IC_MIN_I64 || op>IC_MAX_U64 || tmpi->arg1.reg>=128 ||
      tmpi->arg2.reg>=128 || tmpi->res.disp<0 || tmpi->res.disp>=128)
    throw('WasmArg');
"""+outer+"""    r2=tmpi->arg1.reg;
  } else {
"""+second+"""
      r1=tmpi->res.disp;
      ICU16(tmpi,0x20+(tmpi->arg2.reg<<8));
      ICU16(tmpi,0x21+(r1<<8));
      r2=tmpi->arg1.reg;
    } else {
      r2=tmpi->arg2.reg;
"""+inner+"""
      } else {
        r1=tmpi->res.disp;
        ICU16(tmpi,0x20+(tmpi->arg1.reg<<8));
        ICU16(tmpi,0x21+(r1<<8));
      }
    }
  }
  ICU16(tmpi,0x20+(r1<<8));
  ICU16(tmpi,0x20+(r2<<8));
  ICU16(tmpi,0x20+(r1<<8));
  ICU16(tmpi,0x20+(r2<<8));
  ICU8(tmpi,0x53+op-IC_MIN_I64);
  ICU8(tmpi,0x1B);
}"""


def square(s):
    # Both signed and unsigned low halves use the same Wasm i64.mul.
    body=s[s.index("  ICMov("):]
    assert body.count("ICMov(")==1 and body.count("ICSlashOp(")==1
    return """{
  if (op!=IC_SQR_I64 && op!=IC_SQR_U64)throw('WasmArg');
""" + body[body.index("  ICSlashOp("):].replace("REG_RAX","tmpi->arg1.reg")


# A service takes seven i64s. Emit its compact two-byte SLEB id followed
# by the local arguments and zero padding. Service numbers are supplied
# by the ABI bridge, never inferred from a guest function pointer.
def service(id_expr,operands):
    lines=["id="+id_expr+";",
           "if (id<64 || id>8191) throw('WasmArg');",
           "ICU24(tmpi,0x8042+((id&127)<<8)+((id>>7)<<16));"]
    for arg in operands:
        if arg=="width":
            lines.append("ICU16(tmpi,0x42+(width<<8));")
        elif arg=="=":
            lines.append("ICU16(tmpi,0x3D42);")
        else:
            lines.append("ICU16(tmpi,0x20+("+arg+"<<8));")
    left=6-len(operands)
    lines.extend(["ICU32(tmpi,0x00420042);"]*(left//2))
    if left%2:
        lines.append("ICU16(tmpi,0x0042);")
    lines.append("ICU16(tmpi,0x0010);")
    return "\n    ".join(lines)


def mod(s):
    # The quotient replaces *q, while the remainder is the result. Preserve
    # the direct divisor selection. An overlap uses an independent scratch
    # local. The caller wraps this fragment in its zero-divisor guard.
    cond=s[s.index("  if (tmpi->arg1.reg!="):s.index("    t1=tmpi->arg1.type;")]
    cond=re.sub(r"tmpi->arg1.reg!=\w+ && tmpi->arg1.reg!=\w+",
                "tmpi->arg1.reg!=q && tmpi->arg1.reg!=tmpi->res.reg",cond)
    cond=cond.replace("MDG_REG_DISP_SIB","MDF_REG")
    assert "tmpi->arg1.type.raw_type>=RT_I64" in cond
    return """{
  I64 r1,q=tmpi->arg2.reg,x=tmpi->res.reg,width=8,id;
  if (q>=128 || x>=128 || tmpi->arg1.reg>=128 ||
      tmpi->arg1.disp<0 || tmpi->arg1.disp>=128) throw('WasmArg');
"""+cond+line(s,"    r1=tmpi->arg1.reg;")+"""
  } else {
    r1=tmpi->arg1.disp;
    ICU16(tmpi,0x20+(tmpi->arg1.reg<<8));
    ICU16(tmpi,0x21+(r1<<8));
  }
  if (tmpi->ic_flags & ICF_BY_VAL)
    x=q;
  else {
    """+service("rip2",["q","q","width"])+"""
    ICU8(tmpi,0x1A);
    """+service("tmpi->ic_data",["q","width"])+"""
    ICU16(tmpi,0x21+(x<<8));
  }
  ICU16(tmpi,0x20+(x<<8));
  ICU16(tmpi,0x20+(r1<<8));
  ICU8(tmpi,0x82);
  ICU16(tmpi,0x20+(x<<8));
  ICU16(tmpi,0x20+(r1<<8));
  ICU8(tmpi,0x80);
  ICU16(tmpi,0x21+(x<<8));
  if (!(tmpi->ic_flags & ICF_BY_VAL)) {
    """+service("tmpi->res.disp",["q","width","x","="])+"""
    ICU8(tmpi,0x1A);
  }
}"""


def swap(s):
    # Retain the register overlap and width dispatch. BackC reads both
    # elements before either store. Validate both writable spans first,
    # since a trap after just one successful write would corrupt one side.
    a=s.index("  if (tmpi->arg1.type&MDF_REG)")
    order=s[a:s.index("  ICMov(",a)]
    order=re.sub(r"REG_RAX","tmpi->arg2.disp",order)
    order=re.sub(r"REG_RBX","tmpi->arg1.disp",order)
    assert "if (r1==r2)" in order and "REG_" not in order
    cases=[]
    for width,code in [(1,"U8"),(2,"U16"),(4,"U32"),(8,"I64")]:
        start=s.index("    case IC_SWAP_"+code+":")
        arm=s[start:s.index("      break;",start)]
        assert arm.count("ICMov(")==4
        cases.append(arm.splitlines()[0]+f" width={width}; break;")
    return """{
  I64 r1,r2,width,id,x=tmpi->res.reg,y=x+1;
  if (y>=128 || tmpi->arg1.reg>=128 || tmpi->arg2.reg>=128 ||
      tmpi->arg1.disp<0 || tmpi->arg1.disp>=128 ||
      tmpi->arg2.disp<0 || tmpi->arg2.disp>=128) throw('WasmArg');
"""+order+"""
  if (r2!=tmpi->arg2.reg) {
    ICU16(tmpi,0x20+(tmpi->arg2.reg<<8));
    ICU16(tmpi,0x21+(r2<<8));
  }
  if (r1!=tmpi->arg1.reg) {
    ICU16(tmpi,0x20+(tmpi->arg1.reg<<8));
    ICU16(tmpi,0x21+(r1<<8));
  }
"""+line(s,"  switch (tmpi->ic_code) {")+"\n"+"\n".join(cases)+"""
    default: throw('WasmArg');
  }
  if (tmpi->ic_flags & ICF_BY_VAL) {
    ICU16(tmpi,0x20+(r1<<8));
    ICU16(tmpi,0x20+(r2<<8));
    ICU16(tmpi,0x21+(tmpi->arg1.reg<<8));
    ICU16(tmpi,0x21+(tmpi->arg2.reg<<8));
  } else {
    """+service("rip2",["r1","r2","width"])+"""
    ICU8(tmpi,0x1A);
    """+service("tmpi->ic_data",["r1","width"])+"""
    ICU16(tmpi,0x21+(x<<8));
    """+service("tmpi->ic_data",["r2","width"])+"""
    ICU16(tmpi,0x21+(y<<8));
    """+service("tmpi->res.disp",["r2","width","x","="])+"""
    ICU8(tmpi,0x1A);
    """+service("tmpi->res.disp",["r1","width","y","="])+"""
    ICU8(tmpi,0x1A);
  }
}"""


def lower(f,s):
    return dict(zip(NAMES,(minmax,square,mod,swap)))[f.name](s)
