"""V5.03 MultiCore demos on the guest task queues.

Use jobs as partitions, not processors. The ISO's worker globals remain in
the file's app_data range and are shared by the submitting and worker tasks.
"""
import re
import stackgrow
import vectorport
import palindrome
import lessonmath
import eventlesson
import signallectures

SPLIT = "Demo/Templates/MultiCore1.HC"
RADIX = "Demo/MultiCore/MPRadix.HC"
PRIMES = "Demo/MultiCore/Primes.HC"
PAIRS = "Demo/MagicPairs.HC"
DEMOS = (*signallectures.UNITS, eventlesson.FILE, *lessonmath.UNITS, palindrome.FILE, SPLIT, RADIX, PRIMES, PAIRS, stackgrow.DEMO, vectorport.SOUND, vectorport.TIME)


def globals_for(path, text):
    text = lessonmath.globals_for(path,text)
    if path == palindrome.FILE:
        return palindrome.globals_for(text)
    if path == RADIX:
        # The source computes the largest power of two <= mp_cnt. One
        # guest CPU gives a group of one. Give it four sign-ordered buckets.
        return text.replace("I32 *b[my_mp_cnt],bn[my_mp_cnt];",
                            "I64 radix_bins=4;\nI32 *b[radix_bins],bn[radix_bins];")
    if path == PRIMES:
        return text.replace("I64 prime_range,my_mp_cnt,pending;",
                            "I64 prime_range,my_mp_cnt,pending,prime_jobs;")
    return text


def duplicate_tail(s):
    # V5.03 drops the last non-pivot in e.g. {1,0,2,2}. If the
    # midpoint already belongs to an equal suffix, no swap is necessary,
    # but that last smaller key is still in the unsorted prefix.
    return s.replace("SwapU32(less,greater);\n\t  num=i;",
                     "SwapU32(less,greater);\n\t  else i++;\n\t  num=i;")


def adapt(f, s):
    if f.path=="Apps/ToTheFront/TTFLib.HC" and f.name=="RowCol2XY":
        # A neighbor search or scattered shot can cross the last hex.
        # ClampI64 includes its upper bound. The final array indices
        # are one less than the row and column counts.
        for axis in ("row","col"):
            bound="map_"+axis+"s"
            expr="ClampI64("+axis+",0,"+bound+")"
            assert s.count(expr)==1
            s=s.replace(expr,expr[:-1]+"-1)")
        return s
    if f.path=="Apps/ToTheFront/TTFVis.HC" and f.name=="VisRecalcMap":
        # DrawIt consumes the map in the same frame. JobQue returns
        # only after CPU zero ran MPVisRecalcMap. Reap that exact job
        # via JobResScan without entering JobResGet's Yield loop.
        assert s.count("cmd[i]=JobQue(&MPVisRecalcMap,&job[i],i,0);")==1
        assert s.count("JobResGet(cmd[i]);")==1
        return s.replace("JobResGet(cmd[i]);",
            "if (!cmd[i] || !JobResScan(cmd[i])) throw('MapJob');")
    if f.path in signallectures.UNITS:
        return signallectures.adapt(f,s)
    if f.path == eventlesson.FILE:
        return eventlesson.adapt(f,s)
    if f.path in lessonmath.UNITS:
        return lessonmath.adapt(f,s)
    if f.path == palindrome.FILE:
        return palindrome.adapt(f,s)
    s = stackgrow.adapt(f, vectorport.adapt(f,s))
    if f.path == "Adam/AMathODE.HC" and f.name == "ODEMPWake":
        # Resuming a suspended worker already notifies the page scheduler.
        # The original I_WAKE IPI has no recipient on a single processor.
        return s.replace("    MPInt(I_WAKE,i);", "")
    if f.path == PAIRS:
        if f.name == "MagicPairs":
            # JobQue hands a job to Adam synchronously. Keep the yielding
            # range loop in its caller and queue each original 4096-element
            # piece, returning to the browser between jobs.
            a = s.index("    rj[i].cmd=JobQue(")
            b = s.index("  Free(powprimes);", a)
            s = s[:a] + """    res+=TestCoreRange(&rj[i]);
  }
""" + s[b:]
            return s.replace("  F64 t0=tS;", "  if(N<3)return 0;\n  F64 t0=tS;")
        if f.name == "TestCoreRange":
            return s.replace("    res+=TestCoreSubRange(&rj);", """    rj.cmd=JobQue(&TestCoreSubRange,&rj,0,0);
    if(!rj.cmd)throw('Job');
    res+=JobResGet(rj.cmd);""")
        if f.name == "TestCoreSubRange":
            # The first multiple can be the left boundary of this block.
            # Only multiples of this prime can have a nonzero exponent.
            return s.replace("n=m-r->lo%m;", "n=(m-r->lo%m)%m;").replace(
                "for (n=0;n<range;n++)\n      if (i=pow_cnt[n])",
                "for (n=(p->prime-r->lo%p->prime)%p->prime;n<range;n+=p->prime)\n      if (i=pow_cnt[n])")

    if f.path == PRIMES:
        if f.name == "PrimesJob":
            # Adam executes a queued job synchronously. No other CPU can
            # write the adjacent cache line, so no shared edge is needed.
            return s.replace("  I64 j,k,l=", "  if(!pending || i<0 || i>=prime_jobs)return;\n  I64 j,k,l=").replace(
                "/my_mp_cnt", "/prime_jobs").replace(
                "lo+sys_cache_line_width", "lo").replace("hi-sys_cache_line_width", "hi")
        if f.name == "Primes":
            # Cap the synchronous work per job. Process partitions in
            # increasing order so the first one sieves the shared primes.
            s = s.replace("  prime_range=range;", """  if(pending||range<2||range>1000000||_my_mp_cnt<1)return -1;
  prime_range=range;
  prime_jobs=(range+65535)/65536;""")
            s = s.replace("  Bts(master_bitmap,0);", "  if(!master_bitmap)return -1;\n  Bts(master_bitmap,0);")
            s = s.replace("pending=my_mp_cnt;", "pending=prime_jobs;")
            s = s.replace("  for (i=0;i<my_mp_cnt;i++)\n    JobQue(&PrimesJob,i,i);",
                          """  for (i=0;i<prime_jobs;i++) {
    if(!JobQue(&PrimesJob,i,0)){pending=0;Free(master_bitmap);return -1;}
    Yield;
  }""")
            return s.replace("  for (i=0;i<prime_range;i++)\n    if (!Bt(master_bitmap,i))\n      prime_cnt++;",
                             """  for (i=0;i<prime_range;i++) {
    if (!Bt(master_bitmap,i))prime_cnt++;
    if((i&65535)==65535)Yield;
  }""")
    if f.path == SPLIT and f.name == "MPRoutine":
        # The secondary processor receives exactly the half-open range
        # selected by the original code. Reporting and locks stay in Fs.
        return s.replace("  for (i=lo;i<hi;i++)", """  if(PortSethCompute(1,lo,hi))return;
  if(PortSethCompute(0,lo,hi))sum=PortSethCompute(3,lo,hi);
  else for (i=lo;i<hi;i++)""")
    if f.path == RADIX:
        if f.name == "QSortU32":
            # Leave small calls on the regular linked procedure. With
            # large inputs avoid a service transition on every comparison.
            return duplicate_tail(s).replace("  if (num>1) {", """  if(num>4096){
    if(!PortRadixSort(base,num,1))throw('Sort');
    return;
  }
  if (num>1) {""")
        if f.name == "MPSort":
            return s.replace("  QSortU32(", """  if(dummy<0 || dummy>=4 || !Bt(&mp_not_done_flags,dummy))return;
  if(PortSethCompute(2,b[dummy],bn[dummy]))return;
  if(!PortSethCompute(0,b[dummy],bn[dummy]))QSortU32(""").replace("Gs->num", "dummy")
        if f.name == "MPRadixSortDemo":
            s = s.replace("my_mp_cnt","radix_bins")
            s = s.replace("  arg1=MAlloc", """  if(mp_not_done_flags || mp_cnt<1 || mp_cnt>2 || radix_bins!=4)throw('Busy');
  arg1=MAlloc""")
            s = s.replace("  for (i=0;i<NUM;i++)\n    arg1[i]=RandI32;", """  if(!arg1)throw('Memory');
  for (i=0;i<NUM;i++) {
    arg1[i]=RandI32;
    if((i&32767)==32767)Yield;
  }""")
            s = s.replace("  arg2=MAlloc(NUM*sizeof(I32));", """  arg2=MAlloc(NUM*sizeof(I32));
  if(!arg2){Free(arg1);throw('Memory');}""")
            s = s.replace("  QSort(arg2,NUM,sizeof(I32),&Compare);",
                          "  if(!PortRadixSort(arg2,NUM,0))throw('Sort');")
            s = s.replace("    bn[i]=0;", """    if(!b[i]){
      while(i)Free(b[--i]);
      Free(arg1);Free(arg2);throw('Memory');
    }
    bn[i]=0;""")
            s = s.replace("    b[j][bn[j]++]=arg1[i];", """    b[j][bn[j]++]=arg1[i];
    if((i&16383)==16383)Yield;""")
            s = s.replace("    Spawn(&MPSort,NULL,NULL,i);", """    if(!Spawn(&MPSort,i,NULL,i%mp_cnt,Fs)){
      "Worker slots full, sorting this bucket in the caller.\\n";
      MPSort(i);
    }""")
            s = s.replace("  D(arg2+NUM/4);", "  D(arg2+NUM/4);\n  Yield;")
    return s


def helpers(fn, save):
    palindrome.helpers(fn,save)
    lessonmath.helpers(fn,save)
    # All calls to generic QSort in this demo sort packed I32s using its
    # exact Compare. Specialize the original QSort2b case (width != 8).
    # Use signed byte offsets for the sentinel before the first element.
    source = RADIX.removesuffix(".HC")
    compare = fn(source, "Compare").replace("Compare(", "radixCompare(").replace(
        "return *e1", "return (I64)*e1")
    generic = fn("Kernel/QSort", "QSort2b")
    generic = ("static Bool radixGeneric(U8 *base,I64 num,U8 *tmp,int depth)\n"
               + generic[generic.index("{"):])
    generic = generic.replace("  I64 i;", """  if(depth>80)return FALSE;
  I64 i,width=sizeof(I32);""").replace("U8 *left,*right,*pivot=tmp+width;",
                                      "I64 left,right; U8 *pivot=tmp+width;")
    generic = generic.replace("left =base;", "left =0;").replace("right=base+", "right=")
    generic = re.sub(r"\(\*fp_compare\)\((left|right),pivot\)",
                     r"radixCompare((I32 *)(base+\1),(I32 *)pivot)", generic)
    generic = generic.replace("MemCpy", "memcpy").replace("tmp,right,", "tmp,base+right,")
    generic = generic.replace("right,left,", "base+right,base+left,").replace("left,tmp,", "base+left,tmp,")
    generic = generic.replace("(right-base)", "right").replace("(base-left)", "(-left)")
    generic = re.sub(r"QSort2b\((base|left),i,width,fp_compare,tmp\);",
                     lambda m: "if(!radixGeneric(" + ("base" if m[1]=="base" else "base+left")
                     + ",i,tmp,depth+1))return FALSE;", generic)
    generic = generic.replace("1<i<num", "1<i && i<num").removesuffix("}") + "  return TRUE;\n}"
    special = duplicate_tail(fn(source, "QSortU32")).replace("QSortU32(", "radixSpecial(")
    special = special.replace("SwapU32(less,greater);",
        "{I32 temp=*less;*less=*greater;*greater=temp;}")
    # Partitioning is fast on the ISO's random data. Bound total scan
    # work as well as array size for adversarial pivots supplied by users.
    special = special.replace("U0 radixSpecial(I32 *base,I64 num)",
                              "Bool radixSpecial(I32 *base,I64 num,I64 *budget)")
    special = special.replace("      less=base;", """      *budget-=num;
      if(*budget<0)return FALSE;
      less=base;""")
    special = re.sub(r"radixSpecial\((base,i|greater,num-i)\);",
                     r"if(!radixSpecial(\1,budget))return FALSE;", special)
    special = special.removesuffix("}") + "  return TRUE;\n}"
    routine=fn(SPLIT.removesuffix(".HC"),"MPRoutine")
    loop=routine[routine.index("  for (i=lo;"):routine.index("  DocPrint(")]
    reduce="static I64 rangeSum(I64 lo,I64 hi) {\n  I64 i,sum=0;\n"+loop+"  return sum;\n}\n"
    save("radix", reduce+"static " + compare + "\n" + generic + "\nstatic " + special + r"""

// The source loops above receive only an aligned, complete live heap span.
// Keep their bound at the ISO's full input size. No callback or data
// address crosses the browser boundary.
static Bool radixSort(I64 addr, I64 count, I64 special) {
  if ((U64)addr>0xffffffffU || (addr&3) || count<1 || count>1000000 ||
      (U64)special>1 || (U32)addr-(U32)region.arena>=sizeof region.arena ||
      heapRemaining((U8 *)(U32)addr)<count*(I64)sizeof(I32))return FALSE;
  if (special) {
    I64 budget=96*count;
    return radixSpecial((I32 *)(U32)addr,count,&budget);
  }
  I32 tmp[2];
  return radixGeneric((U8 *)(U32)addr,count,(U8 *)tmp,0);
}
""")
