"""V5.03 stack growth using linked guest segments and Wasm callback handles."""
import re

DEMO = "Demo/StkGrow.HC"


def call(s):
    # The original return-address shuffle becomes a Wasm call. The fixed
    # callback ABI takes up to six i64 values, including opaque pointers.
    prefix = s[: s.index("  if (UnusedStk")]
    return prefix + """
  I64 i,left=UnusedStk,values[6];
  I64 (*invoke)(I64,I64,I64,I64,I64,I64)=fp_addr;
  if(!fp_addr || argc<0 || argc>6)throw('ArgCnt');
  tmps=Fs->stk;
  tmps2=NULL;
  rsp2=argv;
  if(left<stk_size_threshold){
    if(stk_size<argc*8)throw('StkSize');
    tmps2=TaskStkNew(stk_size,Fs);
    if(!tmps2)throw('Memory');
    tmps2->next_stk=tmps;
    rsp2=tmps2(U8 *)+sizeof(CTaskStk)+tmps2->stk_size;
    rsp=argv+argc;
    for(i=argc;i>0;i--)*--rsp2=*--rsp;
    tmps2->stk_ptr=rsp2;
    Fs->stk=tmps2;
  }
  for(i=0;i<6;i++)
    if(i<argc)values[i]=rsp2[i];
    else values[i]=0;
  try {
    res=(*invoke)(values[0],values[1],values[2],values[3],values[4],values[5]);
  } catch {
    if(tmps2){Fs->stk=tmps;Free(tmps2);tmps2=NULL;}
  }
  if(tmps2){Fs->stk=tmps;Free(tmps2);}
  return res;
}"""


def explicit(f, s):
    """Spill the countdown recursion's live counter to a guest frame.
    All calls resume at the same site and the bounds are invariant.
    Unroll a block to amortize the ordinary loop fuel checks.
    """
    grow = re.search(r"CallStkGrow\((0x\w+),(0x\w+),&" + f.name + r",n-1\)", s)
    bound = re.search(r"if \((lo<=n<hi)\)", s)
    offset = grow[1] if grow else '0'
    cond = f"if ({bound[1]})" if bound else ""
    more = ',lo,hi' if bound else ''
    assert "n-1" in s and "return 1+" in s and "return 0;" in s
    batch = 16
    push = "p--; *p=n--; "
    pop = f"n=*p; p++; {cond}res++; "
    block = grow[2] if grow else '0x1000000'
    # One live I64 per remaining recursive call, plus the original
    # reserve. After the first full-sized segment, the final spill may
    # need only a few pages. Keep the same threshold and upper bound.
    amount = f"MinI64({block},n*8+{offset})" if grow else block
    expand = f"CallStkGrow({block},{amount},&{f.name},n{more})"
    return """{
  CTaskStk *stk=Fs->stk;
  I64 old,available,take,*p,res=0;
  if(n<0)throw('StkSize');
  if(n<=8)""" + s + f"""
  if(!stk)return {expand};
  old=stk->stk_ptr;
  available=(old-stk(I64)-sizeof(CTaskStk)-{offset})/8;
  if(available<1)return {expand};
  take=MinI64(n,available);
  p=old;
  while(take>={batch}){{
    {push*batch}
    take-={batch};
  }}
  while(take-->0){{{push}}}
  stk->stk_ptr=p;
  if(n)res={f.name}(n{more});
  while(p+{batch}<=old){{
    {pop*batch}
  }}
  while(p<old){{{pop}}}
  stk->stk_ptr=old;
  return res;
}}"""


def adapt(f, s):
    if f.path == "Kernel/KTask.HC":
        if f.name == "CallStkGrow":
            return call(s)
        if f.name == "TaskStkNew":
            s = s.replace("  CTaskStk *tmps=MAlloc(",
                          "  if(stk_size<0 || stk_size>I64_MAX-sizeof(CTaskStk))return NULL;\n  CTaskStk *tmps=MAlloc(")
            return s.replace("  tmps->next_stk=", "  if(!tmps)return NULL;\n  tmps->next_stk=")
    if f.path == DEMO and f.name == "StkGrowDemo":
        # In the explicit frame only n is live across the call. The
        # shared return site and invariant arguments need no per-depth
        # storage. Short tails of up to eight calls use the regular Wasm stack.
        return re.sub(r"DEPTH\*(16|32)\+0x800", "DEPTH*sizeof(I64)", s)
    if f.path == DEMO and f.name in ("Recurse", "Recurse2", "Recurse3"):
        return explicit(f, s)
    return s
