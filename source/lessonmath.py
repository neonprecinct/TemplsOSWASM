"""Source adaptations for arithmetic and sound demonstrations.

Keep the original HolyC callers, globals, prompts and top-level expressions.
Replace only the hand-written machine routines and hardware timing.
"""

from pathlib import Path
import re

ONE, TWO, THREE = tuple(f"Demo/Asm/AsmAndC{i}.HC" for i in (1, 2, 3))
MUL = "Demo/Asm/MulByHand.HC"
FIXED = "Demo/Lectures/FixedPointAdvanced.HC"
UNITS = (ONE, TWO, THREE, MUL, FIXED)


def globals_for(path, text):
    # These initializers run after the unit is loaded, with Freq2Ona.
    if path == TWO:
        return re.sub(r"=Freq2Ona\(\d+\)", "", text)
    return text


def sound(file, s):
    # Delay counts in the original use the clock frequency divided by
    # eight and thirty-two. Sleep hands the interval to the browser.
    if file == THREE:
        return s[: s.index("    MOV")] + """    "%02X",0x41+1;
    Sleep(31);
""" + s[s.index("    '\\n';") :]
    s = s.replace("noreg ", "").replace("reg R15 ", "")
    one = file == ONE
    prefix = "  I64 k;\n"
    if not one:
        text = Path("T", file).read_text("latin1")
        assignments = re.findall(r"(glbl_ona\w*=Freq2Ona\(\d+\))", text)
        assert len(assignments) == 2
        prefix += "  I64 began;\n"
        prefix += "".join("  " + x + ";\n" for x in assignments)
    s = s.replace("  I64 i;", "  I64 i;\n" + prefix)
    first = s.index("  Beeps")
    last = s.index("  Snd;")
    beep = "62" if one else "glbl_ona"
    tone = "k*10+40" if one else "k*glbl_ona_step+glbl_ona_base"
    return (
        s[:first]
        + ("" if one else "  began=cnts.jiffies;\n")
        + "  for(k=i;k>0;k--)Beep("
        + beep
        + ",FALSE);\n"
        + ("" if one else '  "Jiffies:%016X\\n",cnts.jiffies-began;\n')
        + "  for(k=i;k>0;k--){\n    Snd("
        + tone
        + ");\n    Sleep(125);\n  }\n"
        + s[last:]
    )


def multiply(s):
    # The hand routine adds into the low byte only. Do not replace this
    # lesson with an ordinary 16-bit multiply. Use the arguments at the
    # original call sites. The other operation needs all 128 product bits.
    s = s.replace("  U128 p;", "  U128 p;\n  I64 a,b,n,word,al,ah,bl,bh,middle;")

    def byte(m):
        return f"""  a={m[2]};b={m[3]};
  word=(a&255)<<8;
  for(n=8;n;n--){{
    if(word&0x8000)
      word=((word<<1)&0xFF00)|(((word<<1)+b)&255);
    else word=(word<<1)&0xFFFF;
  }}
{m[1]}word;"""

    s = re.sub(r'(?m)^(  "[^\n]+",)MulU8\((\d+),(\d+)\);', byte, s)
    wide = re.search(r"  MulU64\((\w+),(\w+),&p\);", s)
    assert wide and "MulU8(" not in s
    return s.replace(
        wide[0],
        f"""  a={wide[1]};b={wide[2]};
  al=a&0xFFFFFFFF;ah=(a>>32)&0xFFFFFFFF;
  bl=b&0xFFFFFFFF;bh=(b>>32)&0xFFFFFFFF;
  middle=(((al*bl)>>32)&0xFFFFFFFF)+((ah*bl)&0xFFFFFFFF)+((al*bh)&0xFFFFFFFF);
  p.lo=(al*bl&0xFFFFFFFF)|(middle<<32);
  p.hi=ah*bh+(((ah*bl)>>32)&0xFFFFFFFF)+(((al*bh)>>32)&0xFFFFFFFF)+(middle>>32);""",
    )


def fixed(s):
    count = int(
        re.search(r"#define SAMPLE_SIZE\s+(\d+)", Path("T", FIXED).read_text("latin1"))[
            1
        ]
    )
    s = s.replace("  I64 start,end,", "  I64 upper,elapsed,bits,scale,start,end,")
    s = s.replace("  I64 reg i,tmp,reg d2,reg sum;", "  I64 i,tmp,d2,sum;")
    # Keep all five measurements. Only the work inside each interval
    # counts as elapsed time, so painting the screen cannot skew the sum.
    for mode in range(5):
        i = s.index("  start=GetTSC;")
        j = s.index("  end=GetTSC;", i) + len("  end=GetTSC;")
        initial = ["0", "d1(I64)", "d2", "d2", "d1(I64)"][mode]
        finish = [
            "",
            "  fsum=bits(F64);\n",
            "  sum=bits;\n",
            "  sum=bits;\n",
            "  sum=ToI64(bits(F64));\n",
        ][mode]
        s = s[:i] + f"""  elapsed=0;bits=0;scale={initial};
  for(upper=SAMPLE_SIZE;upper>0;upper-=250000){{
    start = GetTSC;
    bits=PortArithmetic({mode},coordinates,upper,Min(upper,250000),bits,scale);
    end = GetTSC;
    elapsed+=end-start;
    Yield;
  }}
{finish}""" + s[j:]
    return (
        s.replace("time=end-start;", "time=elapsed;")
        .replace("SAMPLE_SIZE", str(count))
        .replace("Asm ", "Wasm ")
        .replace("Cycles", "ns/op")
    )


def adapt(f, s):
    if f.path in (ONE, TWO, THREE):
        return sound(f.path, s)
    if f.path == MUL:
        return multiply(s)
    if f.path == FIXED:
        return fixed(s)
    return s


def helpers(fn, save):
    # Lower the original HolyC accumulation expressions over one bounded
    # descending range. The last two routines replace the original hand
    # implementations with Wasm signed high products and f64 operations.
    s = fn(FIXED.removesuffix(".HC"), "Main")
    add = re.search(r"fsum\+=.*?;", s)[0]
    mul = re.search(r"tmp=d2.*?;", s)[0]
    high = re.search(r"sum\+=tmp.*?;", s)[0].replace(
        "tmp.i32[1]", "(I32)((U64)tmp>>32)"
    )
    save(
        "fixedsample",
        """static I64 fixedSample(I64 kind,I64 addr,I64 upper,I64 count,I64 bits,I64 scale) {
  if((U64)kind>4 || (U64)addr>0xffffffffU || (addr&3) ||
     (U32)addr-(U32)world.app_data>sizeof world.app_data-65536*sizeof(I32) ||
     (U64)upper>10000000 || count<1 || count>upper || count>250000) return 0;
  static U32 sampleBase;
  if(!sampleBase)for(int j=0;j<ITEMS(guestRecords);j++){
    if(guestRecords[j].count==65536 && equal(guestRecords[j].name,"coordinates") &&
        equal(guestRecords[j].file,"Demo/Lectures/FixedPointAdvanced.HC")){
      sampleBase=(U32)guestRecords[j].address;
      break;
    }
  }
  if(!sampleBase || addr!=sampleBase)return 0;
  const I32 *coordinates=(const I32 *)(U32)addr;
  I64 i,end=upper-count,tmp,sum=bits,d2=scale;
  union {I64 bits;double d;} accumulator={bits},factor={scale};
  double fsum=accumulator.d,d1=factor.d;
  if(kind==0){
    // Count actual iterations even with the optimizer enabled.
    volatile I64 j;
    for(j=upper-1;j>=end;--j){}
    return 0;
  }
  if(kind==1){
    for(i=upper-1;i>=end;--i){
      """
        + add
        + """
    }
    accumulator.d=fsum;
    return accumulator.bits;
  }
  // A guest can call a service with arbitrary 64-bit operands. Enforce
  // the 32-bit fixed-point factor bound before signed multiplication.
  if(kind<4 && (U64)d2>0xffffffffU)return 0;
  if(kind==2){
    for(i=upper-1;i>=end;--i){
      """
        + mul
        + """
      """
        + high.replace("sum+=", "sum=(U64)sum+")
        + """
    }
    return sum;
  }
  if(kind==3){
    U64 total=bits;
    for(i=upper;i>end;){
      I64 value=coordinates[(U16)--i];
      total+=(value*d2)>>32;
    }
    return total;
  }
  while(upper>end)accumulator.d+=coordinates[(U16)--upper]*factor.d;
  return accumulator.bits;
}
""",
    )


def declarations(path, src):
    """Restore the callable _extern procedures to the including HolyC unit."""
    if path not in (MUL, ONE, TWO):
        return ""
    def signature(name):
        line, = re.findall(r"^_extern\s+\w+\s+([^\n;]+\b"+name+r"\([^;]+\));",src,re.M)
        return line
    if path == MUL:
        # The ISO's ADD targets only the low byte. Preserve its lost carries.
        # Split wide factors into unsigned halves before forming cross terms.
        assert "class U128" in src
        return signature("MulU8")+""" {
  I64 bits=n1<<8,i;
  for(i=8;i;i--){
    if(bits&0x8000)bits=((bits<<1)&0xFF00)|(((bits<<1)+n2)&255);
    else bits=(bits<<1)&0xFFFF;
  }
  return bits;
}
"""+signature("MulU64")+""" {
  U64 al=n1&0xFFFFFFFF,ah=(n1>>32)&0xFFFFFFFF;
  U64 bl=n2&0xFFFFFFFF,bh=(n2>>32)&0xFFFFFFFF;
  U64 middle=(((al*bl)>>32)&0xFFFFFFFF)+((ah*bl)&0xFFFFFFFF)+((al*bh)&0xFFFFFFFF);
  _prod->lo=(al*bl&0xFFFFFFFF)|(middle<<32);
  _prod->hi=ah*bh+(((ah*bl)>>32)&0xFFFFFFFF)+(((al*bh)>>32)&0xFFFFFFFF)+(middle>>32);
}
"""
    if path == ONE:
        return signature("Beeps")+""" {
  while(cnt>0){Beep(62,FALSE);cnt--;}
}
"""
    return signature("Beeps2")+r""" {
  I64 began=cnts.jiffies;
  while(cnt>0){Beep(glbl_ona,FALSE);cnt--;}
  "Jiffies:%016X\n",cnts.jiffies-began;
}
"""
