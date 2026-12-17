"""BackA register arithmetic and scalar update selectors for Wasm locals."""

NAMES = ("ICAddEct", "ICSub", "ICMulEqu", "ICDivEqu", "ICShiftEqu", "ICAddSubEctEqu")


def line(src, prefix, start=0):
    at = src.index(prefix,start)
    return src[at:src.index("\n",at)]


def binary(src, sub):
    # The destination is a Wasm local. Retain BackA's swap decision,
    # but both operands have already been materialized by the producer.
    # Only their local indices change places, never the live values.
    first=src.index("  Bool swap=FALSE;")
    order=src[first:src.index("    SwapI64(&t2",first)]
    if sub:
        # Use the requested output index instead of a fixed accumulator.
        order=order.replace(line(src,"  if (r3!="),"  if (r3!=res_reg) {")
    assert "SwapI64(&r2,&r3);" in src
    assert "r3!=res_reg" in order
    result="""{
  I64 tmp,res_reg=r1;
  if (r1<0 || r1>=128 || r2<0 || r2>=128 || r3<0 || r3>=128 ||
      !(t2&MDF_REG) || !(t3&MDF_REG)) throw('WasmArg');
""" + order + """
    tmp=r2;
    r2=r3;
    r3=tmp;
  }
"""
    if sub:
        # If the original right operand is already the result local,
        # BackA negates it and adds. Otherwise the swap places lhs in r3.
        return result + line(src,"    if (!swap) {") + """
      ICU16(tmpi,0x42);
      ICU16(tmpi,0x20+(r3<<8));
      ICU8(tmpi,0x7D);
      ICU16(tmpi,0x20+(r2<<8));
      ICU8(tmpi,0x7C);
    } else {
      ICU16(tmpi,0x20+(r3<<8));
      ICU16(tmpi,0x20+(r2<<8));
      ICU8(tmpi,0x7D);
    }
}"""
    return result + """
  ICU16(tmpi,0x20+(r3<<8));
  ICU16(tmpi,0x20+(r2<<8));
  switch (op) {
    case IC_ADD: ICU8(tmpi,0x7C); break;
    case IC_AND: ICU8(tmpi,0x83); break;
    case IC_OR:  ICU8(tmpi,0x84); break;
    case IC_XOR: ICU8(tmpi,0x85); break;
    default: throw('WasmArg');
  }
}"""


def update(src,name):
    # By-value operands reference their local directly. Indirect operands
    # retain the address local for the checked write and place the loaded
    # scalar in the scratch local named by disp. The common epilogue owns
    # type narrowing, writeback, and the value of the assignment expression.
    byval = line(src,"if (tmpi->ic_flags & ICF_BY_VAL) {")
    if name=="ICDivEqu":
        # The quotient/remainder distinction is made for both addressing
        # modes in the source. Delegate signedness to the regular selectors.
        select=line(src,"    if (is_mod)")
        assert src.count(select)>=2
        branch=select+"""
      ICMod(tmpi,rip);
    else
      ICDiv(tmpi,rip);
"""
        return "{\n  "+byval+"\n"+branch+"""  } else {
    if (tmpi->arg1.disp<0 || tmpi->arg1.disp>=128) throw('WasmArg');
    tmpi->arg1.reg=tmpi->arg1.disp;
"""+branch+"  }\n}"
    if name=="ICMulEqu":
        start=src.index("  if (!(tmpi->ic_class->raw_type&RTF_UNSIGNED)")
        test=src[start:src.index("      else",start)]
        assert "I32_MIN<=i<=I32_MAX" in test and "r=tmpi->arg1.reg;" in test
        # One-byte Wasm immediate instead of a fixed-width immediate.
        return """{
  I64 i=tmpi->arg2.disp,r;
"""+test.replace("I32_MIN<=i<=I32_MAX","-64<=i && i<=63")+"""
      else
        r=tmpi->arg1.disp;
    } else
      r=tmpi->arg1.disp;
    if (r<0 || r>=128) throw('WasmArg');
    ICU16(tmpi,0x20+(r<<8));
    ICU16(tmpi,0x42+((i&127)<<8));
    ICU8(tmpi,0x7E);
  } else {
    if (!(tmpi->ic_flags & ICF_BY_VAL)) {
      if (tmpi->arg1.disp<0 || tmpi->arg1.disp>=128) throw('WasmArg');
      tmpi->arg1.reg=tmpi->arg1.disp;
    }
    ICMul(tmpi,rip);
  }
}"""
    if name=="ICShiftEqu":
        start=src.index("  I64 res_reg;")
        test=src[start:src.index("    if (!(t3&MDF_IMM))",start)]
        assert "is=us;" in test and byval in test
        return "{\n"+test+line(src,"    if (t2&MDF_REG)")+"\n"+line(src,"      res_reg=r2;")+"""
    else
      res_reg=d2;
  } else
    res_reg=d2;
  ICShift(tmpi,t1,r1,d1,MDF_REG+type_pointed_to,res_reg,0,
          t3,r3,d3,us,is,rip);
}"""
    assert name=="ICAddSubEctEqu"
    start=src.index("  if (tmpi->ic_flags & ICF_BY_VAL)")
    direct=src[start:src.index("      if (t1.mode)",start)]
    assert "if (t3&MDF_IMM)" in direct and "ICAddSubEctImm(" in direct
    # Indirect low-32 constants may use the immediate form. Larger
    # values are available in the already evaluated right-hand local.
    indirect=line(src,"      if (!d3.u32[1])")
    return """{
  I64 res_reg;
"""+direct+"""
      return;
    }
    res_reg=r2;
  } else {
    res_reg=d2;
    if (t3&MDF_IMM) {
"""+indirect+"""
        ICAddSubEctImm(tmpi,MDF_REG+type_pointed_to,res_reg,0,
                       MDF_REG+type_pointed_to,res_reg,0,d3,op,rip);
        return;
      }
    }
  }
  if (op==IC_SUB)
    ICSub(tmpi,t1,r1,d1,MDF_REG+type_pointed_to,res_reg,0,
          MDF_REG+type_pointed_to,r3,d3,rip);
  else
    ICAddEct(tmpi,t1,r1,d1,MDF_REG+type_pointed_to,res_reg,0,
             MDF_REG+type_pointed_to,r3,d3,op,rip);
}"""


def lower(f,source):
    if f.name in ("ICAddEct","ICSub"):
        return binary(source,f.name=="ICSub")
    return update(source,f.name)
