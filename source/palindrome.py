"""Partition the mounted MultiCore text search on one cooperative CPU."""

FILE = "Demo/MultiCore/Palindrome.HC"


def globals_for(text):
    # JobQue callbacks are synchronous. Retain the center and record
    # across callbacks, in the owning program's own data section.
    return text.replace(
        "I64 size,mp_not_done_flags;", "I64 size,mp_not_done_flags,pd_step,pd_best;"
    )


def adapt(f, s):
    if f.name == "PDNormalize":
        a = s.index("  U8 *r=")
        return s[:a] + """  U8 *r=MAlloc(size+2*BORDER_CHARS);
  I64 n=PortPDNormalize(buf,r,size);
  Free(buf);
  if(n<0){Free(r);buf=NULL;size=0;return;}
  buf=r;
  size=n;
}"""
    if f.name == "MPPalindrome":
        # One job ends at a new record or the scan limit. A center has
        # two steps, odd then even. Keep emitting via the original PDAnswer.
        a = s.index("  U8 *src=")
        b = s.index("  LBtr(")
        return s[:a] + """  I64 answer=PortPDCenters(buf,size,pd_step,pd_best),len;
  if(answer<0){mp_not_done_flags=0;pd_step=-1;return;}
  pd_step=answer>>32;
  len=answer&0xFFFFFFFF;
  if(len>pd_best){
    pd_best=len;
    PDAnswer(buf+BORDER_CHARS+(pd_step-1)/2,len);
  }
  if(pd_step<2*size)return;
""" + s[b:]
    if f.name == "Palindrome":
        s = s.replace(
            "  buf=FileRead",
            """  if(mp_not_done_flags)return;
  buf=FileRead""",
        ).replace(
            "  PDNormalize;",
            """  if(!buf)return;
  PDNormalize;
  if(!buf)return;
  pd_step=pd_best=0;""",
        )
        a = s.index("  for (i=0;")
        b = s.index("  Free(buf);", a)
        return s[:a] + """  while(mp_not_done_flags) {
    if(!JobQue(&MPPalindrome,NULL,0)){
      mp_not_done_flags=0;
      Free(buf);buf=NULL;return;
    }
    if(mp_not_done_flags)Yield;
  }

""" + s[b:].replace("  Free(buf);", "  Free(buf);buf=NULL;")
    return s


def helpers(fn, save):
    # Lower the two tight V5.03 loops directly into the main Wasm module.
    # Every invocation validates live allocations before taking pointers.
    unit = FILE.removesuffix(".HC")
    normalize = fn(unit, "PDNormalize")
    normalize = normalize[
        normalize.index("  I64 ch;") : normalize.index("  Free(buf);")
    ]
    normalize = normalize.replace("'a'<=ch<='z'", "'a'<=ch && ch<='z'").replace(
        "'A'<=ch<='Z'", "'A'<=ch && ch<='Z'"
    )
    search = fn(unit, "MPPalindrome")
    search = search[search.index("    //Odd") : search.index("  LBtr(")]
    assert search.count("PDAnswer(src,len);") == 2
    search = search.replace("    //Odd", "    if (!(step&1)) {\n    //Odd")
    search = search.replace("    //Even", "    }\n    //Even")
    # Addresses can be edited between jobs. Check both edges even when
    # a guest has changed the sentinels. Account for long matching runs.
    search = search.replace(
        "while (*f==*b) {",
        """while (f<end && b>buf && *f==*b) {
      --work;""",
    ).replace("    len=f-b+1-2;", "    ++step;\n    len=f-b+1-2;")
    search = search.replace("PDAnswer(src,len);", "return (step<<32)|best;")
    save(
        "pdsearch",
        """static I64 pdNormalize(I64 input,I64 output,I64 size) {
  if ((U64)input>0xffffffffU || (U64)output>0xffffffffU || input==output ||
      (U64)size>sizeof region.arena) return -1;
  U8 *src=(U8 *)(U32)input,*r=(U8 *)(U32)output,*dst=r;
  if (!heapBase(src) || MSize(src)<size || MSize(r)<size+2) return -1;
"""
        + normalize
        + """  return dst-r-2;
}

static I64 pdCenters(I64 addr,I64 size,I64 step,I64 best) {
  if ((U64)addr>0xffffffffU || (U64)size>sizeof region.arena ||
      (U64)step>2*size || (U64)best>size) return -1;
  U8 *buf=(U8 *)(U32)addr;
  if(MSize(buf)<size+2 || buf[0]!='[' || buf[size+1]!=']')return -1;
  U8 *src=buf+1+step/2, *end=buf+size+1, *f,*b;
  I64 len,work=65536;
  while(step<2*size && work-->0) {
"""
        + search
        + """  return step<<32;
}
""",
    )
