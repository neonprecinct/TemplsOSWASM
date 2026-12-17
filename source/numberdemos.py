"""Source-level arithmetic replacements for small V5.03 assembly lessons.

The original sources stay on the drive. At build time, extract constants,
literals, and the HolyC entry code. The port supplies equivalent HolyC for
the machine routines. At include time only a byte-identical stock unit can
select these actions. No machine fragments or runtime instruction parser.
"""

from pathlib import Path
import re


def hello(src):
    text = re.search(r'\bDU8\s+("(?:[^"\\]|\\.)+"),0;', src)[1]
    prefix = re.search(r"\bMOV\s+RAX,'([^']+)'", src)[1]
    count = int(re.search(r"\bMOV\s+RCX,(\d+)", src)[1])
    return f"""U0 HelloWorld() {{
  I64 n={count};
  do "%02X %s%s",n,"{prefix}",{text}; while(--n);
}}
HelloWorld;
"""


def decimal(src):
    length = int(re.search(r"SUB\s+RSP,(\d+)", src)[1])
    radix = int(re.search(r"MOV\s+RBX,(\d+)", src)[1])
    number = int(re.search(r"MOV\s+RAX,(\d+)", src)[1])
    assert length >= 21 and radix == 10
    return f"""U0 PutDecimal(U64 n) {{
  U8 buf[{length}],*tail=buf+{length}-1;
  *tail=0;
  do {{
    *--tail='0'+n%{radix};
    n/={radix};
  }} while(n);
  "%s\\n",tail;
}}
PutDecimal({number});
"""


def divide(src):
    signature, call = src.split("_extern _DIV_U64_BY_U64 ", 1)[1].split(";", 1)
    width = int(re.search(r"MOV\s+RCX,(\d+)", src)[1])
    assert width == 64
    # Shift the dividend bits into a remainder. Appending a low bit to
    # the dividend constructs the quotient in its vacated positions.
    return signature + f""" {{
  I64 i;
  U64 rem=0,d=divisor;
  for(i={width};i;i--){{
    rem=(rem<<1)|((dividend>>63)&1);
    dividend<<=1;
    if(rem>=d){{dividend++;rem-=d;}}
  }}
  return dividend;
}}
""" + call


def fizz(src):
    macro = src[: src.index("asm {")]
    a, b = re.findall(r"MOV\s+RAX,'([A-Z]+ )'", src)
    return macro + f"""U0 BuzzFizz() {{
  I64 i,left=FIZZ_SPAN-RANGE_START%FIZZ_SPAN+1,right=BUZZ_SPAN-RANGE_START%BUZZ_SPAN+1;
  for(i=RANGE_START;i<=RANGE_END;i++){{
    "%016X ",i;
    if(!--left){{"{a}";left=FIZZ_SPAN;}}
    if(!--right){{"{b}";right=BUZZ_SPAN;}}
    "\\n";
  }}
}}
BuzzFizz;
"""


def optimization(src):
    # Preserve all four calls, the original loop count and output. The
    # clock reports elapsed seconds including time handed to the page.
    callers = src[src.index("I64 i;") : src.index("/*  Program Output")]
    n = int(re.search(r"#define SAMPLES\s+\(8\*(\d+)\+1\)", src)[1]) * 8
    assert n == 80000000
    code = []
    for k in range(1, 5):
        code.append(f"""I64 Loop{k}(){{
  I64 start,total=0;
  for(start=0;start<{n};start+=1000000){{
    total+=PortSeries({k},start);
    Yield;
  }}
  return total;
}}
""")
    return "".join(code) + callers


def trajectories(src):
    # JobQue runs synchronously in the browser. Preserve one State per
    # core across jobs so a full 1000 x 10000-step trajectory fits into
    # separate cooperative drawing budgets. ScanChar still runs only
    # between complete trajectories.
    a,b=src.index("U0 PlotTrajectory"),src.index("U0 PredatorPrey()")
    worker=src[a:b]
    bound=re.search(r"for \(i=0;i<(\d+);i\+\+\)",worker)
    points=int(bound[1])
    batch=50
    assert points%batch==0 and worker.count("Steps(&s);")==1
    worker=worker.replace("  State s;","  State *s=pp_states+Gs->num;")
    worker=worker.replace("  MemSet(&s","  if(!pp_chunk){\n  MemSet(s")
    worker=worker.replace(bound[0],f"}}\n  for (i=0;i<{batch};i++)")
    worker=worker.replace("s.","s->").replace("Steps(&s);","Steps(s);")
    text=src[:a]+"State *pp_states;\nI64 pp_chunk;\n"+worker+src[b:]
    text=text.replace("  SettingsPush;","  pp_states=CAlloc(mp_cnt*sizeof(State));\n  SettingsPush;")
    text=text.replace("      mp_not_done_flags=",f"      for(pp_chunk=0;pp_chunk<{points//batch};pp_chunk++){{\n      mp_not_done_flags=")
    text=text.replace("      while (mp_not_done_flags);","      while (mp_not_done_flags);\n      }")
    return text.replace("  SettingsPop;", "  Free(pp_states);\n  SettingsPop;")


def mpadd(src):
    # Keep each submission, partition and result in the original guest
    # code. Slice the inner addition loop into bounded Wasm calls without
    # replacing the benchmark with the arithmetic-series formula.
    loop="  for (i=lo;i<hi;i++)\n    res+=i;"
    sample="  for (i=0;i<SAMPLE_SIZE;i++)\n    val+=Sum(n,my_mp_cnt);"
    assert src.count(loop)==src.count(sample)==1
    return src.replace(loop,"""  I64 stop;
  for(i=lo;i<hi;i+=1000000) {
    stop=i+1000000;
    if(stop>hi)stop=hi;
    res+=PortSeries(5,(i<<32)|stop);
  }""").replace(sample,"""  for (i=0;i<SAMPLE_SIZE;i++) {
    val+=Sum(n,my_mp_cnt);
    if(i%10==9)Yield;
  }""")


def units(quote):
    # There are no linked procedures or dependencies to mark as loaded.
    # Keep these separate from the library visibility bit set.
    entries = (
        ("Asm/AsmHelloWorld", hello),
        ("Asm/PutDec", decimal),
        ("Asm/DivByHand", divide),
        ("Asm/BuzzFizz", fizz),
        ("Lectures/Optimization", optimization),
        ("Graphics/PredatorPrey", trajectories),
        ("MultiCore/MPAdd", mpadd),
    )
    with Path("numberdemos.inc").open("w") as out:
        for base, lower in entries:
            path = "Demo/" + base + ".HC"
            src = Path("T", path).read_bytes().decode("latin1")
            action = lower(src)
            assert "asm {" not in action and "_extern" not in action
            fields = ("T:/" + path, "T:/" + path + ".Z", src, action)
            out.write("{" + ",".join(map(quote, fields)) + f",{len(src)}" + "},\n")
