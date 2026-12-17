"""Port BackLib address, stack adjustment and constant decisions to Wasm."""

import re


def selected(f):
    return f.path=="Compiler/BackLib.HC" and f.name in (
        "ICRex","ICOpSizeRex","ICModr1","ICModr2","ICLea","ICAddRSP","ICBuiltInFloatConst")


def lower(f,s):
    if f.name in ("ICRex", "ICOpSizeRex"):
        return extend(f.name, s)
    if f.name=="ICModr1":
        return select_operand(s)
    if f.name=="ICModr2":
        return emit_operand(s)
    if f.name=="ICLea":
        return address(s)
    if f.name=="ICAddRSP":
        return adjust(s)
    # Return a Wasm selector. Keep all original comparisons, including
    # GetOption before the nontrivial constants. Wasm has binary64 values
    # and preserves the sign of a literal zero. Positive zero and one can
    # use shorter integer forms, with an exact conversion for one.
    a=s.index("  if (!d)")
    returns=iter(["{ if (d(I64)) return 0x44; return 0x42; }",
                  "return 0xB9;"]+["return 0x44;"]*5)
    body,n=re.subn(r"return 0x[0-9A-F]+;",lambda _:next(returns),s[a:])
    assert n==7
    return "{\n"+body


def adjust(s):
    # A positive byte adjustment consumes i64 operands. A negative
    # adjustment reserves zeroed argument slots. Retain the original
    # adjacent-adjustment cancellation only for disposable padding in
    # this same instruction. Cancelling drop followed by zero would lose
    # the original stack effect, and unrelated ICs need separate labels.
    a=s.index("  if (optimize) {")
    b=s.index("    if (tmpi->ic_last_start<0",a)
    c=s.index("      if (j) {")
    d=s.index(" else if (!(tmpi->ic_flags",c)
    e=s.index("  last_start=tmpi->ic_cnt;")
    f=s.index("    if (i<=I8_MAX)",e)
    g=s.index("  } else if (i<0)",f)
    h=s.index("    if (i<=I8_MAX)",g)
    k=s.index("  if (optimize && tmpi->ic_cnt",h)
    return """{
  I64 j,last_start,bytes;
  CIntermediateCode *tmpil1;
  if (tmpi->ic_cnt>IC_BODY_SIZE || (i&7) ||
      i>8*IC_BODY_SIZE || i< -4*IC_BODY_SIZE) throw('WasmArg');
"""+s[a:b]+"""    if (i>0 && tmpil1->ic_last_start>=0) {
      bytes=tmpil1->ic_cnt-tmpil1->ic_last_start;
      j=0;
      if (bytes>0 && !(bytes&1)) {
        while (j<bytes && tmpil1->ic_body[tmpil1->ic_last_start+j]==0x42 &&
               !tmpil1->ic_body[tmpil1->ic_last_start+j+1]) j+=2;
        if (j==bytes) j=-4*j;
        else j=0;
      }
"""+s[c:d]+"""
      }
    }
  }
"""+s[e:f]+"""    if (last_start+i/8>IC_BODY_SIZE) throw('WasmArg');
    while (i>0) {
      ICU8(tmpi,0x1A);
      i-=8;
    }
"""+s[g:h]+"""    if (last_start+i/4>IC_BODY_SIZE) throw('WasmArg');
    while (i>0) {
      ICU16(tmpi,0x0042);
      i-=8;
    }
  }
"""+s[k:]


# The BackLib macros name the seven source cases. These tags are private
# compiler decisions, never bytes in the generated function. No instruction
# prefix or architecture-specific addressing table enters Wasm.
MODES=("REG","INDIRECT_REG","D8_INDIRECT_REG","D32_INDIRECT_REG",
       "SIB_INDIRECT_REG","SIB_D8_INDIRECT_REG","SIB_D32_INDIRECT_REG")


def modes(s):
    for tag,name in enumerate(MODES):
        key="MODR_"+name
        assert s.count(key)==1, key
        s=s.replace(key,str(tag))
    assert "MODR_" not in s
    return s


def select_operand(s):
    # Preserve V5.03's two displacement decisions (ordinary and indexed).
    # Signed LEB128 has seven payload bits, so its short form is -64..63.
    # Every WebAssembly local can be a base. There is no reserved frame
    # register and no absolute-address or PC-relative alternative.
    s=s.expandtabs(8)
    def displacement(marker):
        a=s.index(marker)
        b=s.index("\n",s.index("}",s.index("D32_INDIRECT_REG;",a)))
        body=s[a:b]
        body,n=re.subn(r"(?m)^ +res.u8\[2\]=.*;\n","",body)
        assert n==3
        return re.sub(r"if \(!d2 && .*?\)", "if (!d2)", body).replace(
            "I8_MIN<=d2<=I8_MAX","-64<=d2<=63")
    def case(name):
        p=s.index("    case MDf_"+name+":")
        return s[p:s.index("\n",p)]
    setup=s[s.index("  I64 res=0;"):s.index("  if (t2.raw_type<")]
    reg=s[s.index("      res.u8[0]=MODR_REG;"):].splitlines()[0]
    # Descriptor: kind and raw type, base, index, destination and scale.
    # Keep the port's existing two byte-sized SIB locals. A direct caller
    # can also supply a scale exponent in the next two bits of r2.
    return modes("{\n"+setup+"""  if (r<0 || r>=16384 || r2<0 || d2<I32_MIN || d2>I32_MAX ||
      t2.raw_type<RT_I8 || (t2.raw_type>RT_U64 && t2.raw_type!=RT_F64)) throw('WasmArg');
  res.u8[1]=t2.raw_type;
  res.u16[3]=r;
"""+s[s.index("  switch (Bsr(t2))"):s.index("      if (r2>7)")] + """
      if ((t2&MDG_MASK)!=MDF_REG || r2>=16384 || d2) throw('WasmArg');
      res.u16[1]=r2;
"""+reg+"""
      break;
"""+case("DISP")+"""
      if ((t2&MDG_MASK)!=MDF_DISP || r2>=16384) throw('WasmArg');
      res.u16[1]=r2;
"""+displacement("      if (!d2 && r2!=")+"""
      break;
"""+case("SIB")+"""
      if ((t2&MDG_MASK)!=MDF_SIB || r2>=0x40000) throw('WasmArg');
      res.u16[1]=r2.u8[0];
      res.u16[2]=r2.u8[1];
      res.u16[3]|=(r2>>16)<<14;
"""+displacement("        if (!d2 && r2.u8[0]")+"""
      break;
    default: throw('WasmArg');
  }
  return res;
}""")


def emit_operand(s):
    # Retain the original seven dispatch arms and ICU8/ICU32 distinction.
    # Wasm consumes locals and signed LEB128 constants on the value stack.
    # The checked service receives base, index, scale, displacement, extent
    # and width separately, before any guest arithmetic can wrap.
    s=s.expandtabs(8)
    body=s[s.index("  switch [i.u8[0]]"):s.index("    case MODR_RIP_REL_IMM_U32:")]
    body=body.replace("switch [i.u8[0]]", "switch (i.u8[0])")
    body=body.replace("    case MODR_REG:\n      break;", """    case MODR_REG:
      return;""")
    for tag in MODES[1:4]:
        label="    case MODR_"+tag+":"
        body=body.replace(label,label+"\n      ICU32(tmpi,0x01420042);")
    no_disp="      ICU16(tmpi,0x0042);\n"
    for tag in (MODES[1],MODES[4]):
        pos=body.index("      break;",body.index("    case MODR_"+tag+":"))
        body=body[:pos]+no_disp+body[pos:]
    body=body.replace("ICU8(tmpi,i.u8[3]);","""ICPush(tmpi,MDF_REG+RT_I64,index,0,0);
      ICU16(tmpi,0x42+(scale<<8));""")
    body=body.replace("ICU8(tmpi,d);","ICU16(tmpi,0x42+((d&127)<<8));")
    body=body.replace("ICU32(tmpi,d);","ICPush(tmpi,MDF_IMM+RT_I64,0,d,0);")
    return """{
  I64 base=i.u16[1],index=i.u16[2],kind=i.u8[0],scale=1<<(i.u16[3]>>14);
  I64 src=base,raw=i.u8[1],mode=MDF_REG,extent=0,width=1;
  if (!tmpi || tmpi(U64)>U32_MAX || MSize(tmpi)<sizeof(CIntermediateCode) ||
      tmpi->ic_cnt<0 || tmpi->ic_cnt>IC_BODY_SIZE-11) throw('WasmArg');
  if (kind>=4) {
    mode=MDF_SIB;
    src=base|(index<<8)|((i.u16[3]>>14)<<16);
  } else if (kind) mode=MDF_DISP;
  if ((t && t!=mode+raw) || ICModr1(i.u16[3]&16383,mode+raw,src,d)!=i)
    throw('WasmArg');
  if (kind && tmpi->ic_data==162) {
    extent=tmpi->arg1.disp;
    if (extent<=0 || extent>I32_MAX) throw('WasmArg');
  } else if (kind) {
    if (tmpi->ic_data!=160) throw('WasmArg');
    if (raw>=RT_I64) width=8;
    else if (raw>=RT_I32) width=4;
    else if (raw>=RT_I16) width=2;
  }
  if (kind && (extent || kind!=1)) {
    if (tmpi->ic_cnt>IC_BODY_SIZE-40) throw('WasmArg');
    ICPush(tmpi,MDF_IMM+RT_I64,0,162,0);
  }
  ICPush(tmpi,MDF_REG+RT_I64,base,0,0);
  if (kind==1 && !extent) return;
"""+modes(body)+"""  }
  ICPush(tmpi,MDF_IMM+RT_I64,0,extent,0);
  ICPush(tmpi,MDF_IMM+RT_I64,0,width,0);
  ICU16(tmpi,0x0010);
}"""


def address(s):
    s=s.expandtabs(8)
    a=s.index("  switch (Bsr(t1))")
    b=s.index("      i.u8[1]|=",a)
    call=s.index("      ICModr2(",b)
    c=s.index("      break;\n    case MDf_STK:",call)
    d=s.index("        ICU8(",c)
    e=s.index("        tmpi->ic_flags&=~ICF_CODE_FINAL",d)
    return """{
  I64 i;
  if (!tmpi || tmpi(U64)>U32_MAX || MSize(tmpi)<sizeof(CIntermediateCode) ||
      tmpi->ic_cnt<0 || tmpi->ic_cnt>IC_BODY_SIZE-64 || r1<0 || r1>=16384 ||
      ((t1&MDG_MASK)!=MDF_REG && (t1&MDG_MASK)!=MDF_STK)) throw('WasmArg');
"""+s[a:b]+"""      if (tmpi->ic_data!=162 || !(t2&(MDF_DISP|MDF_SIB))) throw('WasmArg');
"""+s[call:c]+"""      ICPop(tmpi,t1,i.u16[3]&16383,0,0);
"""+s[c:d].replace("MDF_RIP_DISP32","MDF_IMM")+"""        ICPush(tmpi,t2,r2,d2,0);
"""+s[e:].replace("REG_RCX","119")

def extend(name, source):
    # Preserve the optional U8 write in both BackLib bodies. In Wasm
    # a high local index carries an extra seven-bit group *after* the
    # low group. The other use of ICRex is a typed sign-extension op.
    # ICOpSizeRex first changes the operand width to i32 and can then
    # extend that value, signed or unsigned, back to the i64 stack ABI.
    assert source.count("if (b)")==1
    assert source.count("tmpi->ic_body[tmpi->ic_cnt++]=b;")==1
    if name=="ICOpSizeRex":
        assert source.count("OC_OP_SIZE_PREFIX")==1
        source=source.replace("OC_OP_SIZE_PREFIX", "0xA7")
        guard="  if (b && b!=0xAC && b!=0xAD) throw('WasmArg');"
        required="1+(b!=0)"
    else:
        guard="  if (b>127 && (b<0xC2 || b>0xC4)) throw('WasmArg');"
        required="b!=0"
    return source.replace("{","{\n"+guard+"""
  if (!tmpi || tmpi->ic_cnt<0 ||
      tmpi->ic_cnt+("""+required+""")>IC_BODY_SIZE) throw('ICSize');""",1)
