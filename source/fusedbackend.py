"""V5.03's fused pointer updates. Checked memory services replace data moves."""

import re
from stepbackend import CHECK, arithmetic

# The fixed-arity service call consumes seven i64s. The caller supplies
# a two-byte positive SLEB service number in arg2.disp. Width and signedness
# are derived from the class field selected by the original routine.
def access(addr,store):
    body="""{
      width=8;
      if (t>=RT_I8 && t<RT_I64) {
        width=1<<((t-RT_I8)>>1);
        if (!(t&RTF_UNSIGNED))
          width=-width;
      }
      ICU24(tmpi,0x8042+((id&127)<<8)+((id>>7)<<16));
      ICU16(tmpi,0x20+("""+addr+"""<<8));
      ICU16(tmpi,0x42+((width&127)<<8));
"""
    if store:
        # local.get value, i64.const '=', two unused arguments.
        # Reuse the converted value's private local for the service result
        # so a rejected store cannot report the would-be value as written.
        return body+"""      ICU16(tmpi,0x20+(tmpi->arg2.reg<<8));
      ICU16(tmpi,0x3D42);
      ICU32(tmpi,0x00420042);
      ICU16(tmpi,0x0010);
      ICU16(tmpi,0x21+(tmpi->arg2.reg<<8));
    }"""
    return body+"""      ICU32(tmpi,0x00420042);
      ICU32(tmpi,0x00420042);
      ICU16(tmpi,0x0010);
      ICU16(tmpi,0x21+(tmpi->res.reg<<8));
    }"""


def lower(s,store):
    # Keep the source branches, argument type selection, original order
    # of the moves and the tests for steps wider than one byte. The caller
    # handled the load of an indirect pointer once. Its disp is a Wasm local.
    start=s.index("  CHashClass *tmpc1=")
    s=s[start:].replace("  I64 r;\n","")
    assert s.count("ICSlashOp(")==2 and s.count("ICAddSubEctImm(")==2
    s="""  I64 r,width,id=tmpi->arg2.disp,t=tmpi->arg1_type_pointed_to;
"""+CHECK+"""  if (id<64 || id>=8192 || tmpi->arg2.reg>=128 ||
      tmpi->res.disp<0 || tmpi->res.disp>=128) throw('WasmArg');
"""+s
    # Collapse each pair of move + operand selection into one assignment.
    s,n=re.subn(r'ICMov\([^;]+;\s*r=[^;]+;', "r=tmpi->arg1.disp;",s)
    assert n==(1 if store else 2)
    if store:
        # The result of *p++=x is the converted right operand. The
        # indirect arm begins with loading the current pointer value.
        copy="""{
      ICU16(tmpi,0x20+(tmpi->arg2.reg<<8));
      ICU16(tmpi,0x21+(tmpi->res.reg<<8));
    }"""
        moves=[access("r",True),copy,"r=tmpi->arg1.disp;","",access("r",True),copy]
    else:
        # The indirect arm steps the pointer before loading through its
        # saved value. The direct arm reads first. Retain that distinction.
        save="""ICU16(tmpi,0x20+(r<<8));
    ICU16(tmpi,0x21+(tmpi->res.disp<<8));"""
        moves=[access("r",False),save,access("tmpi->res.disp",False)]
    s=re.sub(r'ICMov\([^;]+;',lambda m:moves.pop(0),s)
    assert not moves
    return arithmetic(s,None)
