"""Retarget V5.03 integer operation selectors to the Wasm operand stack."""

import intupdate

NAMES = intupdate.NAMES + ("ICDiv", "ICMod", "ICShift", "ICAddSubEctImm")


def selected(f):
    return f.path == "Compiler/BackA.HC" and f.name in NAMES


def lower(f, source):
    if f.name in intupdate.NAMES:
        return intupdate.lower(f,source)
    if f.name in ("ICDiv", "ICMod"):
        # Both operations choose unsigned arithmetic from the promoted
        # result class. Reuse the branch, replacing its two instruction
        # sequences with div_s/u or rem_s/u. The enclosing emitter inserts
        # its existing HolyC exception guard before this final opcode.
        choose = source.index("  if (tmpi->ic_class->raw_type&RTF_UNSIGNED) {")
        split = source.index("  } else {", choose)
        opcode = 0x7F if f.name == "ICDiv" else 0x81
        return """{
  if (tmpi->arg1.reg>=128 || tmpi->arg2.reg>=128) throw('WasmArg');
  ICU16(tmpi,0x20+(tmpi->arg1.reg<<8));
  ICU16(tmpi,0x20+(tmpi->arg2.reg<<8));
""" + source[choose:source.index("\n", choose)] + f"""
    ICU8(tmpi,{opcode+1});
""" + source[split:source.index("\n",split)] + f"""
    ICU8(tmpi,{opcode});
  }}
}}"""
    if f.name == "ICShift":
        # Keep the class/flag choice and immediate versus register paths.
        # Wasm shifts consume the low six bits, so any literal count has
        # a one-byte signed LEB representation after masking.
        start = source.index("  if (tmpi->ic_class->raw_type&RTF_UNSIGNED")
        stop = source.index("  if (t1&MDF_REG)",start)
        imm = source.index("  if (t3&MDF_IMM)",stop)
        one = source.index("    if (d3==1)",imm)
        return "{\n" + source[start:stop] + """
  if (r2<0 || r2>=128 || r3<0 || r3>=128 || is<0x86 || is>0x88) throw('WasmArg');
  ICU16(tmpi,0x20+(r2<<8));
""" + source[imm:source.index("\n",imm)] + "\n" + source[one:source.index("\n",one)] + """
      ICU16(tmpi,0x0142);
    else
      ICU16(tmpi,0x42+((d3&63)<<8));
  } else {
    ICU16(tmpi,0x20+(r3<<8));
  }
  ICU8(tmpi,is);
}"""
    assert f.name == "ICAddSubEctImm"
    # Preserve the original normalization of subtracting a constant,
    # its in-place zero identities, and the individual +/-1 fast paths.
    # 'op' is the symbolic HolyC IC number. Map to Wasm only at emission.
    negate=source.index("    d=-d;")
    in_place=source.index("    if (r1==r2)",negate)
    zero=source.index("      if (!d &&",in_place)
    plus=source.index("      else if (d==1 &&",zero)
    minus=source.index("      } else if (d==-1 &&",plus)
    return """{
  I64 i;
  if (r1!=r2 || r2<0 || r2>=128 || !(t1&MDF_REG) || !(t2&MDF_REG))
    throw('WasmArg');
  if (op==IC_SUB) {
    op=IC_ADD;
""" + source[negate:source.index("  if (t1&MDF_REG)",negate)] + """
  ICU16(tmpi,0x20+(r2<<8));
""" + source[zero:source.index("&&",zero)] + """&&
      (op==IC_ADD || op==IC_SUB || op==IC_XOR || op==IC_OR))
    return;
""" + source[plus:source.index("&&",plus)] + """&& op==IC_ADD) {
    ICU16(tmpi,0x0142);
""" + source[minus:source.index("&&",minus)] + """&& op==IC_ADD) {
    ICU16(tmpi,0x7F42);
  } else {
    ICU8(tmpi,0x42);
    while (TRUE) {
      i=d&127;
      d>>=7;
      if ((!d && !(i&64)) || (d==-1 && i&64)) {
        ICU8(tmpi,i);
        break;
      }
      ICU8(tmpi,i|128);
    }
  }
  switch (op) {
    case IC_ADD: ICU8(tmpi,0x7C); break;
    case IC_AND: ICU8(tmpi,0x83); break;
    case IC_OR:  ICU8(tmpi,0x84); break;
    case IC_XOR: ICU8(tmpi,0x85); break;
    default: throw('WasmArg');
  }
}"""
