"""Use the BackLib data stack and move selectors with Wasm values."""

NAMES=("ICPush","ICPop","ICPushRegs","ICPopRegs","ICMov","ICDeref")


def selected(f):
    return f.path=="Compiler/BackLib.HC" and f.name in NAMES


def lower(f,s):
    if f.name=="ICDeref":
        # Keep the ISO width selection and direct/indirect split. An
        # indirect address uses the packed backend's address temporary.
        return s.replace("REG_RCX","119")
    if f.name=="ICMov":
        return move(s)
    pop=f.name.startswith("ICPop")
    if f.name.endswith("Regs"):
        # Preserve low-to-high pushes and reverse-order pops over the
        # live mask. The register mask is one full 64-bit guest word.
        assert "if (Bt(&mask,i))" in s
        s=s.replace("REG_REGS_NUM","64")
        a=s.index("      if (i>7)")
        b=s.index("\n    }",a)
        call="ICPop" if pop else "ICPush"
        return s[:a]+"      "+call+"(tmpi,MDF_REG+RT_I64,i,0,0);"+s[b:]
    return stack(s,pop)


def stack(s,pop):
    start=s.index("  switch (Bsr(t1))")
    # Register operands are ULEB128 Wasm local indices. Preserve the
    # short/extended split with the Wasm boundary in place of 7.
    a=s.index("      if (r1>7)",start)
    opcode="0x21" if pop else "0x20"
    head="""{
  I64 high;
  if (tmpi->ic_cnt>IC_BODY_SIZE-11) throw('WasmArg');
"""+s[start:a]+"""      if (r1<0 || r1>=16384) throw('WasmArg');
"""+s[a:s.index("\n",a)].replace("(r1>7)","(r1>127)")+""" {
        high=r1>>7;
        ICU24(tmpi,"""+opcode+"""+0x8000+((r1&127)<<8)+(high<<16));
      } else
        ICU16(tmpi,"""+opcode+"""+(r1<<8));
      return;
"""
    if pop:
        # An unwanted value consumes a single Wasm operand.
        return head+"""    case -1: ICU8(tmpi,0x1A); return;
    default: throw('WasmArg');
  }
}"""
    # Keep the small immediate fast path. Longer signed constants
    # consume 2 to 10 LEB128 bytes with no scratch local at runtime.
    lo=s.index("    case MDf_IMM:")
    hi=s.index("\n",s.index("      if (I8_MIN",lo))
    condition=s[lo:hi].replace("I8_MIN","-64").replace("I8_MAX","63")
    return head+condition+"""
        ICU16(tmpi,0x42+((d1&127)<<8));
      else {
        ICU8(tmpi,0x42);
        while (d1<-64 || d1>63) {
          ICU8(tmpi,128+(d1&127));
          d1=d1>>7;
        }
        ICU8(tmpi,d1&127);
      }
      return;
    case MDf_STK:
      return;
    default:
      throw('WasmArg');
  }
}"""


def move(s):
    # The Wasm ABI has no addressable machine registers. Transfer
    # bit-preserving i64 locals through the operand stack, and use the
    # existing guest memory service for every typed indirect read.
    a=s.index("  Bool old_lock=")
    b=s.index("      if (t2&MDF_IMM)",a)
    c=s.index("      } else if (t2&MDF_STK)",b)
    d=s.index("\n",s.index("goto move_done;",c))
    e=s.index("switch (t2.raw_type)",d)
    g=s.index("      break;\n    case MDf_STK:",e)
    h=s.index("    case MDf_DISP:",g)
    widths={ "I8":-1, "I16":-2, "I32":-4, "U8":1, "U16":2, "U32":4 }
    # Reuse the original signed and unsigned raw-type cases. U32 was
    # formerly special-cased by the surrounding native width selection.
    raw=s[e:s.index("\n",e)]+"\n"
    for ty,n in widths.items():
        if ty!="U32":
            assert "case RT_"+ty+":" in s[e:g]
        raw+=f"          case RT_{ty}: width={n}; break;\n"
    raw+="""          case RT_I64: case RT_U64: case RT_F64: width=8; break;
          default: throw('WasmArg');
        }
"""
    return """{
  I64 i,width,last_start,src=t2&MDG_MASK,dst=t1&MDG_MASK;
  if (!tmpi || tmpi(U64)>U32_MAX || MSize(tmpi)<sizeof(CIntermediateCode) ||
      tmpi->ic_cnt<0 || tmpi->ic_cnt>IC_BODY_SIZE-22 ||
      (dst!=MDF_REG && dst!=MDF_STK) || !src || (src&(src-1)) ||
      r1<0 || r1>=16384 || r2<0 || (src!=MDF_SIB && r2>=16384)) throw('WasmArg');
  last_start=tmpi->ic_cnt;
"""+s[a:b]+"""      if (t2&MDF_IMM) {
        if (!d2)
          ICZero(tmpi,r1);
        else {
          ICPush(tmpi,t2,r2,d2,rip);
          ICPop(tmpi,t1,r1,d1,rip);
        }
"""+s[c:d]+"""
        if (t2&MDF_REG) {t2=MDF_REG+RT_I64;d2=0;}
"""+s[s.index("	i=ICModr1(",d):s.index("	if (t2.raw_type!=RT_U32)",d)].expandtabs(8)+"""        if (t2&MDF_REG)
          ICModr2(tmpi,i,t2,d2,rip);
        else {
          if (tmpi->ic_data!=160 || ((d2 || t2&MDF_SIB) && tmpi->ic_cnt>IC_BODY_SIZE-54)) throw('WasmArg');
          """+raw+"""          ICPush(tmpi,MDF_IMM+RT_I64,0,tmpi->ic_data,0);
          ICModr2(tmpi,i,t2,d2,rip);
          ICU16(tmpi,0x42+((width&127)<<8));
          ICU32(tmpi,0x00420042);
          ICU32(tmpi,0x00420042);
          ICU16(tmpi,0x0010);
        }
        ICPop(tmpi,t1,i.u16[3]&16383,d1,rip);
      }
"""+s[g:h].replace("REG_RBX","tmpi->res.reg")+"""    default: throw('WasmArg');
  }
move_done:
"""+s[s.rindex("  if (tmpi->ic_cnt>last_start"):]
