"""Two source lessons about calls across a boundary, using Wasm callbacks.

The hardware-only procedures have no CPU context in the browser. Their
small arithmetic bodies become HolyC functions compiled with the user's
include. The original timing and progress procedures stay in the AOT image.
"""

from pathlib import Path
import re

NEG = "Demo/Lectures/InterruptDemo.HC"
ACCESS = "Demo/Lectures/Ring3.HC"
UNITS = (NEG, ACCESS)


def signature(file, args):
    if file == NEG:
        return "U0 (*negative)(),U0 (*direct)(),F64 *value"
    if file == ACCESS:
        return "U0 (*on_refusal)()"
    return args


def entry(file, calls):
    if file == NEG:
        # User events have no implicit register argument in this port.
        # Share a guest scalar with the two compiled callbacks instead.
        return """F64 neg_input;
F64 UnaryMinusCall(F64 d){return -d;}
U0 NegateEvent(){neg_input=-neg_input;}
F64 UnaryMinusInt(F64 d){
  I64 previous=IntEntrySet(I_USER,&NegateEvent,IDTET_TRAP);
  neg_input=d;
  MPInt(I_USER,0);
  IntEntrySet(I_USER,previous,IDTET_IRQ);
  return neg_input;
}
U0 NegateCall(){neg_input=UnaryMinusCall(neg_input);}
""" + calls.replace("TimeIns;", "TimeIns(&NegateEvent,&NegateCall,&neg_input);")
    if file == ACCESS:
        return "U0 OnRefusal(){progress1++;}\n" + calls.replace(
            "Ring3Demo;", "Ring3Demo(&OnRefusal);"
        )
    return calls


def adapt(f, s):
    if f.path == ACCESS:
        # The first increment runs in the calling program. A closed
        # event table rejects a late change and the installed user
        # callback performs the second increment before its restoration.
        return (
            s[: s.index("  CLI")]
            + r"""  "Wasm software events. There are no CPU privilege levels here.\n";
  old_vect=IntEntrySet(I_USER,on_refusal,IDTET_TRAP,0);
  progress1++;
  if(!PortKernelHook(I_TIMER,0)){
    "The running kernel rejected a timer change.\n";
    MPInt(I_USER,0);
  }
  IntEntrySet(I_USER,old_vect,IDTET_IRQ,0);
"""
            + s[s.index('  "Progress1 After') :]
        )
    if f.path != NEG:
        return s
    text = Path("T", NEG).read_text("latin1")
    samples = int(re.search(r"#define SAMPLE_SIZE\s+(\d+)", text)[1])
    operand = re.search(r"UnaryMinusInt\((.)\);", s)[1]
    s = s.replace("I_F_UNARY_MINUS", "I_USER").replace("F_UNARY_MINUS_INT", "negative")
    s = s.replace(
        "  I64 i,old_irq;", "  I64 i,old_irq,lower,upper,elapsed,stopped=FALSE;"
    )
    s = s.replace("  //Measure interrupt time", "  try {\n  //Measure interrupt time")
    for label, operation in (("Int", "MPInt(I_USER,0);"), ("Call", "direct();")):
        start = s.index("  start=GetTSC;")
        end = s.index("  end=GetTSC;", start) + len("  end=GetTSC;")
        assert "UnaryMinus" + label in s[start:end]
        s = s[:start] + f"""  elapsed=0;
  for(lower=0;lower<SAMPLE_SIZE;lower+=8192){{
    upper=Min(SAMPLE_SIZE,lower+8192);
    start = GetTSC;
    for(i=lower;i<upper;i++){{
      *value={operand};
      {operation}
    }}
    end = GetTSC;
    elapsed+=end-start;
    if(*value!=-{operand})throw('Sign');
    Yield;
  }}
""" + s[end:]
    s = s.replace(
        "  IntEntrySet(I_USER,old_irq",
        """  } catch {
    Fs->catch_except=TRUE;
    stopped=TRUE;
  }
  IntEntrySet(I_USER,old_irq""",
    )
    s = s[: s.rindex("}")] + r"""  if(stopped)"Sign test interrupted.\n";
  else "Result:%8.5f\n",*value;
}"""
    return (
        s.replace("Interrupt Cycles", "Event ns/op")
        .replace("Cycles", "ns/op")
        .replace("ToF64(end-start)", "ToF64(elapsed)")
        .replace("SAMPLE_SIZE", str(samples))
    )
