"""V5.03 four-way event lesson using task messages and the browser clock."""

from pathlib import Path
import re

FILE = "Demo/Lectures/PCIInterrupts.HC"


def adapt(f, s):
    if f.name.startswith("IntMy"):
        # Browser delivery is serialized. Keep the original counters and
        # remove the per-processor lock and interrupt acknowledgement.
        s = re.sub(r"(?m)^.*LAPIC_EOI.*\n", "", s)
        return re.sub(r"lock \{([^}]+)\}", r"\1", s)
    if f.name != "Main":
        return s
    text = Path("T", FILE).read_text("latin1")
    handlers = re.search(r"vect\[4\]=\{([^}]+)\}", text)[1].split(",")
    assert len(handlers) == 4
    assignments = "".join(f"  vect[{i}]={fp};\n" for i, fp in enumerate(handlers))
    install = s[s.index("  ProgressBarsRst;") : s.index("    //There are like")]
    install = install.replace("    IntEntrySet(", "    saved[i&3]=IntEntrySet(")
    counts = re.search(r'"IntA:.*?\\n\\n"', s)[0]
    fields = s[s.index("\tprogress1,") : s.index("  //Disable")]
    # MPInt calls the current user's checked, non-suspending handler.
    # Yield to the browser between batches and restore previous bindings
    # on both normal completion and an interrupted sleep.
    return (
        """{
  I64 i,vect[4],saved[4],finish,msg,aborted=FALSE;
  I64 mask=(1<<MSG_KEY_UP)|(1<<MSG_MS_MOVE)|(1<<MSG_MS_L_DOWN)|(1<<MSG_MS_R_DOWN);
"""
        + assignments
        + install
        + r"""  try {
    "Move the mouse, click, or type for one second.\n";
    finish=cnts.jiffies+1000;
    ScanMsg(NULL,NULL,mask);
    do {
      Sleep(20);
      MPInt(I_USER,0);
      while(msg=ScanMsg(NULL,NULL,mask)){
        if(msg==MSG_KEY_UP)MPInt(I_USER+1,0);
        else if(msg==MSG_MS_MOVE)MPInt(I_USER+2,0);
        else MPInt(I_USER+3,0);
      }
    } while(cnts.jiffies<finish);
    "A timer wakes, B key releases, C mouse moves, D button presses\n"
"""
        + "    "
        + counts
        + '\n    "Rerun and press a few keys.\\n",\n'
        + fields
        + """  } catch {
    Fs->catch_except=TRUE;
    aborted=TRUE;
  }
  for(i=I_USER;i<I_USER+4;i++)
    IntEntrySet(i,saved[i&3],IDTET_IRQ);
  ProgressBarsRst;
  if(aborted)"Event capture interrupted.\\n";
}"""
    )
