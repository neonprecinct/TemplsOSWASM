"""Retarget V5.03 ICSlashOp to grouped Wasm integer operations."""


def lower(source):
    # BackB operates on a local. For an indirect lvalue this is the single
    # checked load, never a host address. Unary arithmetic uses promoted
    # locals. Increment/decrement narrow the value stored in the lvalue.
    start = source.index("  if (t1&MDF_REG")
    promote = source[start:source.index("  i=", start)]
    promote = promote.replace("!op.u8[3]", "op!=IC_ADD && op!=IC_SUB")
    assert "op.u8" not in promote and "(MDG_MASK|RTF_UNSIGNED)+RT_I64" in promote
    begin = source.index("  switch (t1.raw_type)")
    byte = source[begin:source.index("      ICRex(", begin)]
    begin = source.index("    case RT_I16:")
    word = source[begin:source.index("      ICOpSizeRex(", begin)]
    # Suffixes are Wasm i64.extend{8,16,32}_s or unsigned masks.
    # For U32 the short pair is i32.wrap_i64 then i64.extend_i32_u.
    get = """  if (r1<128)
    ICU16(tmpi,0x20+(r1<<8));
  else {
    ICU16(tmpi,0x8020+((r1&127)<<8));
    ICRex(tmpi,r1>>7);
  }
"""
    return """{
  I64 i,suffix=0,count=0,mode=t1&MDG_MASK;
  Bool square=op==IC_SQR_I64 || op==IC_SQR_U64;
  if (!tmpi || r1<0 || r1>=16384 || d1 ||
      mode!=MDF_REG && mode!=MDF_DISP ||
      tmpi->ic_flags&ICF_LOCK && !(t1&MDF_REG) ||
      t1.raw_type<RT_I8 || t1.raw_type>RT_U64 ||
      !square && op!=IC_COM && op!=IC_UNARY_MINUS && op!=IC_ADD && op!=IC_SUB)
    throw('WasmArg');
""" + promote + byte + """      if (t1.raw_type&RTF_UNSIGNED) {
        suffix=0x8301FF42;
        count=4;
      } else {
        suffix=0xC2;
        count=1;
      }
      break;
""" + word + """      if (t1.raw_type&RTF_UNSIGNED) {
        suffix=0x8303FFFF42;
        count=5;
      } else {
        suffix=0xC3;
        count=1;
      }
      break;
    case RT_I32: suffix=0xC4; count=1; break;
    case RT_U32: suffix=0xAD; count=2; break;
  }
  i=5+count;
  if(r1>=128){
    i++;
    if(square)i++;
  }
  if(tmpi->ic_cnt<0 || tmpi->ic_cnt+i>IC_BODY_SIZE)throw('WasmArg');
  if(op==IC_COM)ICU16(tmpi,0x7F42);
  else if(op==IC_UNARY_MINUS)ICU16(tmpi,0x0042);
""" + get + """  if(square) {
""" + get + """    ICU8(tmpi,0x7E);
  }else if(op==IC_COM)
    ICU8(tmpi,0x85);
  else {
    if(op!=IC_UNARY_MINUS)ICU16(tmpi,0x0142);
    if(op==IC_ADD)ICU8(tmpi,0x7C);
    else ICU8(tmpi,0x7D);
  }
  if(count==2)ICOpSizeRex(tmpi,suffix);
  else if(count==1)ICRex(tmpi,suffix);
  else while(count--){
    ICU8(tmpi,suffix);
    suffix>>=8;
  }
}"""
