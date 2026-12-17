"""Retarget V5.03 Boolean selectors to structured Wasm operations."""

import re

def selected(f):
    return ((f.path=="Compiler/BackB.HC" and f.name in
             ("ICNot","ICToBool","ICAndAnd","ICOrOr","ICXorXor")) or
            (f.path=="Compiler/BackLib.HC" and f.name in ("ICTest","ICZero")))


def local(s,zero):
    # Original short vs extended register selection. Wasm local indices use
    # ULEB128, so 128 is the first index with a second operand byte.
    assert "if (r>7) {" in s and "r&=7;" in s
    head=s[s.index("  if (r>7) {"):].splitlines()[0].replace("r>7","r>127")
    opcode="0x21" if zero else "0x20"
    setup="  ICU16(tmpi,0x0042);\n" if zero else ""
    body="""{
  I64 high;
  if (r<0 || r>=16384) throw('WasmArg');
"""+setup+head+"""
    high=r>>7;
    r&=127;
    ICU24(tmpi,"""+opcode+"""+0x8000+(r<<8)+(high<<16));
  } else
    ICU16(tmpi,"""+opcode+"""+(r<<8));
"""
    if zero:
        return body+"}"
    # Test a bit-preserved F64 against zero, including -0 and NaNs.
    # The alternate source local always carries the left operand.
    return body.replace("I64 high;","""I64 high,t=tmpi->arg1.type.raw_type;
  if (r==tmpi->arg2.reg) t=tmpi->arg2.type.raw_type;""")+"""
  if (t==RT_F64) {
    ICU32(tmpi,0xBF0042BF);
    ICU8(tmpi,0x62);
  } else
    ICU16(tmpi,0x4550);
}"""


CHECK = """
  if (tmpi->arg1.reg>=128 || tmpi->arg2.reg>=128 || tmpi->res.reg>=128 ||
      tmpi->res.disp<0 || tmpi->res.disp>=128) throw('WasmArg');
"""


def unary(s,negate):
    if negate:
        # A byte literal can be tested at compile time. Other operands
        # have already been read, including checked one-byte memory loads.
        start=s.index("  if (tmpi->arg1.type.raw_type<=RT_U8")
        cond=s[start:s.index("\n",start)].replace("MDG_DISP_SIB_RIP","MDF_IMM")
        return "{"+CHECK+cond+"""
    ICU16(tmpi,0x41+((!tmpi->arg1.disp)<<8));
  } else {
    ICTest(tmpi,tmpi->arg1.reg);
    ICU8(tmpi,0x45);
  }
  ICU8(tmpi,0xAD);
}"""
    start=s.index("  if (tmpi->arg1.type&MDF_REG)")
    lead=s[start:s.index("    ICMov(",start)]
    test=s[s.index("  ICTest(tmpi,r);"):].splitlines()[0]
    return "{\n  I64 r;"+CHECK+lead+"""
    r=tmpi->res.disp;
    ICU16(tmpi,0x20+(tmpi->arg1.reg<<8));
    ICU16(tmpi,0x21+(r<<8));
  }
"""+test+"""
  ICU8(tmpi,0xAD);
}"""


def binary(s,name):
    # Preserve the original first-operand overlap test and move to a
    # distinct temporary before initializing the destination. The other
    # operand's *evaluation* belongs in the conditional arm. ic_last_start
    # gives the packed emitter its insertion point in the generated body.
    start=s.index("  if (!(tmpi->arg1.type&MDF_REG)")
    lead=s[start:s.index("    ICMov(",start)]
    lead=re.sub(r"tmpi->arg1.reg==\w+", "tmpi->arg1.reg==tmpi->res.reg", lead)
    end=s.index("    r2=tmpi->arg1.reg;")
    tail=s[s.rindex("  } else",start,end):end+len("    r2=tmpi->arg1.reg;")]
    body="{\n  I64 r2;"+CHECK+lead+"""
    r2=tmpi->res.disp;
    ICU16(tmpi,0x20+(tmpi->arg1.reg<<8));
    ICU16(tmpi,0x21+(r2<<8));
"""+tail+"\n"
    if name=="ICAndAnd":
        assert "ICZero(" in s and "ICTest(tmpi,r2);" in s
        body+="""  ICZero(tmpi,tmpi->res.reg);
  ICTest(tmpi,r2);
  ICU16(tmpi,0x4004);
"""
    elif name=="ICOrOr":
        # Initialize to true and evaluate the right operand only if false.
        body+="""  ICU16(tmpi,0x0142);
  ICU16(tmpi,0x21+(tmpi->res.reg<<8));
  ICTest(tmpi,r2);
  ICU24(tmpi,0x400445);
"""
    else:
        assert name=="ICXorXor" and "ICTest(tmpi,r2);" in s
        body+="  ICTest(tmpi,r2);\n"
    body+="""  tmpi->ic_last_start=tmpi->ic_cnt;
  ICTest(tmpi,tmpi->arg2.reg);
"""
    if name=="ICXorXor":
        body+="  ICU8(tmpi,0x73);\n"
    body+="""  ICU8(tmpi,0xAD);
  ICU16(tmpi,0x21+(tmpi->res.reg<<8));
"""
    if name!="ICXorXor":
        body+="  ICU8(tmpi,0x0B);\n"
    return body+"}"


def lower(f,s):
    if f.name in ("ICZero","ICTest"):
        return local(s,f.name=="ICZero")
    if f.name in ("ICNot","ICToBool"):
        return unary(s,f.name=="ICNot")
    return binary(s,f.name)
