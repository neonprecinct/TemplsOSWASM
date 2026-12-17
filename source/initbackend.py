"""Retarget the two configurable inputs to BackC's automatic storage fill."""

import re


def selected(f):
    return f.path=="Compiler/BackC.HC" and f.name=="ICLocalVarInit"


def lower(s):
    # This selector is entirely instruction emissions. Preserve its two
    # variable operands, replacing native frame writes by Wasm local
    # constants or arguments of the checked frame allocation service.
    count=re.search(r"ICU32\(tmpi,(tmpi->ic_data)\);",s)[1]
    value=re.search(r"ICU16\(tmpi,(sys_var_init_val)<<8",s)[1]
    return """{
  I64 bytes="""+count+""",pattern="""+value+""",v;
  if (bytes<=0 || bytes>=0x400000) throw('WasmArg');
  if (tmpi->arg1.type&MDF_REG) {
    if (bytes>8) throw('WasmArg');
    v=0;
    while (bytes--) v=v<<8|pattern;
  } else {
    // Byte count, frame mark, no argument copy, then fill value.
    if (tmpi->arg1.reg>=128) throw('WasmArg');
    ICU8(tmpi,0x42);
    while (bytes>63) {
      ICU8(tmpi,bytes&127|128);
      bytes>>=7;
    }
    ICU8(tmpi,bytes);
    ICU16(tmpi,0x20+(tmpi->arg1.reg<<8));
    ICU16(tmpi,0x0042);
    v=pattern;
  }
  ICU8(tmpi,0x42);
  while (v< -64 || v>63) {
    ICU8(tmpi,v&127|128);
    v>>=7;
  }
  ICU8(tmpi,v&127);
}"""
