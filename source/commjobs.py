"""V5.03 Comm.HC guest loopback and mounted-volume TOS utilities."""

from pathlib import Path
import re

COMM = "Doc/Comm.HC"
CHECK = ("Demo/AcctExample/TOS/TOSMisc.HC", "DskChkAll")
PICK = ("Demo/AcctExample/TOS/TOSDistro.HC", "TOSGetDrv")

DRIVES="""
  U8 *drives="T";
  if(Let2Drv('M',FALSE))drives="TM";
  if(Let2Drv('A',FALSE)){drives="TA";if(Let2Drv('M',FALSE))drives="TMA";}"""


def units(scopes, quote):
    # Preserve the standalone source's real top-level initializer. Only
    # exact mounted copies publish their types, data and AOT procedures.
    source = Path("T", COMM).read_text("latin1")
    action = re.search(r"(?m)^CommInit;$", source)[0]
    fields = ("", "", "T:/" + COMM, "T:/" + COMM + ".Z", source, action)
    with Path("sysunits.inc").open("a") as out:
        out.write("{" + ",".join(map(quote, fields))
                  + f",{len(source)},{scopes[COMM]},0,1" + "},\n")


def adapt(f, s):
    if (f.path, f.name) in (CHECK, PICK):
        # Re-evaluate the mounted drive set for each request.
        s=s.replace("{","{"+DRIVES,1)
        return s.replace("TOS_HDS", "drives").replace("DskChk(*ptr++,TRUE)", "DskChk(*ptr++,FALSE)")
    if f.path != COMM:
        return s
    if f.name in ("IRQComm3", "IRQComm4"):
        # The original two pair dispatchers are now ordinary synchronous
        # guest functions. Nothing to acknowledge on a controller.
        return s[:s.index("  OutU8")] + "}"
    if f.name == "CommInit":
        # A live reload can own allocated queues. Reclaim them before the
        # original record reset. base fields remain zero, with no port I/O.
        return """{
  I64 i;
  for(i=1;i<=4;i++)if(Bt(&comm_ports[i].flags,COMf_ENABLED)){
    FifoU8Del(comm_ports[i].RX_fifo);
    FifoU8Del(comm_ports[i].TX_fifo);
  }
""" + s[s.index("  MemSet("):s.index("  comm_ports[1].base")].replace(
            "sizeof(comm_ports)", "5*sizeof(CComm)") + "}"
    if f.name == "CommPrint":
        # HolyC propagates an exception unless the catch handles it.
        return s.replace("  CommPutS(port,buf);", """  if(!buf)throw('CommFmt');
  try {CommPutS(port,buf);} catch {Free(buf);}""")

    validate = "  if(port<1 || port>4)throw('CommPort');\n"
    if f.name in ("CommPutBlk", "CommPutS"):
        # One free slot distinguishes full from empty. Reject an oversized
        # write before changing the queues or advancing the caller's buffer.
        a = s.index("  while")
        preflight = ("  if(!st)throw('CommBuf');\n  I64 cnt=StrLen(st);\n"
                     if f.name=="CommPutS" else
                     "  if(cnt<0 || !buf && cnt)throw('CommBuf');\n")
        # Snapshot an entire bounded binary span through the normal guest
        # memory validator before the byte loop, including overlapping input.
        copy = """  U8 snapshot[256];
  if(cnt){
    if(MSize(buf) && cnt>MSize(buf))throw('CommBuf');
    MemCpy(snapshot,buf,cnt);
    buf=snapshot;
  }
""" if f.name == "CommPutBlk" else ""
        return s[:a] + validate + """  CComm *c=&comm_ports[port];
  if(!Bt(&c->flags,COMf_ENABLED))throw('CommOff');
""" + preflight + """  if(cnt>255 || cnt>c->RX_fifo->mask-FifoU8Cnt(c->RX_fifo))throw('CommFull');
""" + copy + s[a:]

    s = s.replace("  CComm *c=", validate + "  CComm *c=")
    if f.name == "CommInit8n1":
        # No clock or framing registers. Keep the ISO FIFO lengths, flags
        # and replacement semantics. The queues belong to Adam so they
        # survive the creating terminal, just as for an Adam include.
        a = s.index("  PUSHFD")
        b = s.index("  if (LBts")
        c = s.index("  c->RX_fifo=")
        alloc = s[c:s.index("  OutU8",c)].replace("c->RX_fifo", "rx").replace(
            "c->TX_fifo", "tx").replace("New(256)", "New(256,adam_task)")
        return s[:a] + """  CFifoU8 *rx,*tx;
  if(baud<1)throw('CommBaud');
""" + alloc + """  if(!rx || !tx){
    if(rx)FifoU8Del(rx);
    if(tx)FifoU8Del(tx);
    throw('CommMem');
  }
""" + s[b:c] + """  c->RX_fifo=rx;
  c->TX_fifo=tx;
""" + s[s.index("  return c;"):]
    if f.name == "CommHndlr":
        # The page has no UART. Transfer one queued byte directly into
        # the corresponding receive FIFO. Leave unsent bytes in TX.
        a = s.index("    stat=InU8")
        return s[:a].replace("b=0,stat", "b=0") + """    if(FifoU8Cnt(c->RX_fifo)<c->RX_fifo->mask &&
       FifoU8Rem(c->TX_fifo,&b))
      FifoU8Ins(c->RX_fifo,b);
  }
}"""
    if f.name == "CommPutChar":
        # The Linux echo helper's 10 ms throttle is unnecessary for the
        # synchronous in-memory wire. Drain the port pair on each send.
        return s[:s.index("  PUSHFD")] + """  if(!Bt(&c->flags,COMf_ENABLED))throw('CommOff');
  if(FifoU8Cnt(c->RX_fifo)>=c->RX_fifo->mask ||
     !FifoU8Ins(c->TX_fifo,b))throw('CommFull');
  if(port&1)IRQComm4;else IRQComm3;
}"""
    return s
