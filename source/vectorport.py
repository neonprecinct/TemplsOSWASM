"""Adapt the V5.03 software-event interface to task-local Wasm callbacks."""
import re
from pathlib import Path

SOUND = "Demo/MultiCore/Interrupts.HC"
TIME = "Demo/TimeIns.HC"

def adapt(f,s):
    if f.path == "Kernel/KInts.HC":
        if f.name=="IntsInit":
            # The original initial mask leaves the timer active. Consume
            # the browser's current elapsed time only after TimersInit.
            assert "Mask all but IRQ0" in s
            return "{PortKernelHook(I_TIMER,0);}"
        if f.name=="IntNop":
            # Acknowledge the outstanding event, never touch a controller.
            assert "LAPIC_EOI" in s
            return "{PortKernelHook(-1,0);}"
        if f.name=="IntFaultHndlrsNew":
            # Each V5.03 entry supplies a fault number and a common handler.
            # A typed pair of 32-bit values replaces the executable thunk.
            return (s[:s.index("  U8 *res=")] + """
  U8 *res=MAlloc(256*8);
  if(!res)return NULL;
  U32 *dst=res;
""" + s[s.index("  for (i=0;i<256;"):s.index("    *dst++=0x6A;")] +
                """    *dst++=i;
    *dst++=&Fault2;
""" + s[s.index("  }\n  return res;"):])
        if f.name=="IntDivZero":
            # There is no secondary processor to stop or report back to
            # CPU zero. Retain the original throw and exception channel.
            return "{\n"+s[s.index("  throw('DivZero');"):]
        if f.name=="IntInit1":
            # Reserve the low event numbers for the kernel. Higher
            # software events are task-local and initialized lazily.
            return (s[:s.index("  CSysLimitBase")] +
                    "  if (!Gs->num) {\n" +
                    s[s.index("    for (i=0;i<256;"):s.index("  tmp_ptr.limit")].
                    replace("i<256","i<I_USER").replace(
                        "IntEntrySet(i,&IntNop);", "PortKernelHook(i,&IntNop);") + "}")
        if f.name=="IntInit2":
            # These are actual synchronous guest callbacks. IRQ_TIMER's
            # scheduling prologue is replaced by browser wakeups.
            return ("{\n  I64 i;\n  if (!dbg.int_fault_code)return;\n"
                    +s[s.index("  IntEntrySet(I_DIV_ZERO,"):s.index("/*In theory")].replace("[7*i]","[8*i]")
                    +next(x for x in s.splitlines(True) if "IntEntrySet(I_TIMER," in x)
                    .replace("IRQ_TIMER","&IntCore0TimerHndlr")
                    +next(x for x in s.splitlines(True) if "IntEntrySet(I_DBG," in x)
                    .replace("[7*I_DBG]","[8*I_DBG]")+"}")
        if f.name=="IntEntryGet":
            return s[:s.index("  I64 *src;")]+"""  if(irq<I_USER || irq>255)return NULL;
  res=PortVector(irq,0,0);
  return res;
}"""
        if f.name=="IntEntrySet":
            # Keep the old-handler exchange. Wasm has no DPL or IDT.
            return (s[:s.index("  PUSHFD")] + """  if(irq<I_USER){PortKernelHook(irq,fp);return NULL;}
  if(irq>255 || dpl ||
      (type!=IDTET_IRQ && type!=IDTET_TRAP))return NULL;
""" + s[s.index("  res=IntEntryGet"):s.index("  dst=dev.")] +
                    """  if(!PortVector(irq,1,fp))return NULL;
""" + s[s.index("  return res;"):])
    if f.path=="Kernel/MultiProc.HC" and f.name=="TSSNew":
        # The one Wasm execution mode needs one saved-handle stack.
        # rsp0 remains a linear byte address one past the allocation.
        # No I/O bitmap, privilege stacks or descriptors are constructed.
        head=s[s.index("  CTSS *tss="):s.index("  tss->io_map_offset=")]
        stack=s[s.index("  tss->st0="):s.index("  tss->st1=")]
        stack=stack.replace("MEM_INTERRUPT_STK","32*sizeof(I64)").replace(
            "  tss->rsp0=", "  if(!tss->st0){Free(tss);return NULL;}\n  tss->rsp0=")
        return ("{\n  if(cpu_num<0 || cpu_num>=mp_cnt)return NULL;\n"+head+
                "  if(!tss)return NULL;\n"+stack+
                "  tss->tr=cpu_num+1;\n"+s[s.index("  return tss;"):])
    if f.path=="Kernel/MultiProc.HC" and f.name=="TSSBusy":
        # In this target the context token is the one-based Seth index.
        # Bit 2 follows the original two CCPU flags. This reservation
        # guards I_WAKE against reentry while a queue is being serviced.
        return """{
  if(tr<1 || tr>mp_cnt || cpu_structs[tr-1].tr!=tr)return;
""" + s[s.index("  LBEqu("):].replace("(&sys_gdt)(U8 *)+tr+4,9", "&cpu_structs[tr-1].cpu_flags,2")
    if f.path=="Kernel/MultiProc.HC" and f.name=="MPAPICInit":
        # Publish the checked Wasm wake procedure on the current CCPU.
        # Only the queue owner can attach a stack to its endpoint.
        return (s[:s.index("  *(dev.")]+"""  if(Fs!=Gs->seth_task || Gs->startup_rip)return;
  if(!Gs->tss)Gs->tss=TSSNew(Gs->num);
  if(!Gs->tss)return;
  Gs->tr=Gs->tss->tr;
  TSSBusy(Gs->tr,OFF);
  Gs->startup_rip=&CoreAPSethTask;
""" + s[s.index("  if (Gs->num)"):s.index("    SetRFlags")]+
            "  }\n}")
    if f.path=="Kernel/MultiProc.HC" and f.name=="Core0Init":
        # The page already reserves one original CCPU at its final
        # address. Publish it and initialize Adam's queues at the source
        # boot point, before the first IntInit1, without host registers.
        return ("{\n  if(Fs!=adam_task || Gs->next_dying)return;\n"
                + s[s.index("  dbg.mp_crash="):s.index("  //Must be in code heap")]
                + "  adam_task->gs=cpu_structs;\n"
                + s[s.index("  CPUStructInit("):s.index("  asm {")]
                + s[s.index("    MPAPICInit;"):s.rindex("  }")] + "}")
    if f.path=="Kernel/MultiProc.HC" and f.name=="IntMPCrash":
        # No interprocessor interrupt. A cooperative task can report
        # its diagnostic explicitly. 'rip' is a Wasm procedure handle.
        # Use the terminal's document so the output survives a catch.
        return ("""{
  if(!dbg.mp_crash || MSize(dbg.mp_crash)<sizeof(CMPCrash) ||
      !TaskValidate(dbg.mp_crash->task))return;\n  if(dbg.mp_crash->msg)StrLen(dbg.mp_crash->msg);
""" + s[s.index('  "MP Crash CPU'):].replace('RIP:%P','Wasm handle:%X'))
    if f.path=="Kernel/MultiProc.HC" and f.name=="MPInt":
        # User events use the submitter's checked callback binding. A
        # remote handler runs on the addressed Seth queue and returns
        # before the submitting module can be replaced by the next input.
        return s[:s.index("  PUSHFD")]+"""  if(cpu_num<0)return;
  CCPU *c=&cpu_structs[cpu_num];
  if(num==I_WAKE){
    if(c->startup_rip==&CoreAPSethTask && !Bt(&c->cpu_flags,2))
      PortJobWake(c->seth_task,3);
    return;
  }
  if(num<I_USER)return;
  U0 (*handler)()=IntEntryGet(num);
  if(!handler)return;
  if(cpu_num==Gs->num)handler();
  else JobQue(handler,NULL,cpu_num);
}"""
    if f.path=="Kernel/MultiProc.HC" and f.name=="MPIntAll":
        return s[:s.index("  PUSHFD")]+"""  I64 i;
  for(i=0;i<mp_cnt;i++)
    if(i!=Gs->num)MPInt(num,i);
}"""
    if f.path == SOUND:
        if f.name in ("IntBeepOn","IntBeepOff"):
            return re.sub(r"(?m)^.*LAPIC_EOI.*\n","",s)
        if f.name=="IntTest":
            return s.replace("I_USER,1);","I_USER,0);").replace("I_USER+1,1);","I_USER+1,0);")
    if f.path==TIME and f.name=="TimeIns":
        # Preserve the two measurement loops and the full ISO sample count.
        # Split each into slices and leave scheduler delay out of the totals.
        count=int(re.search(r"#define SAMPLE_SIZE\s+(\d+)",Path("T",TIME).read_text("latin1"))[1])
        s=re.sub(r"(?m)^.*#exe.*\n","",s)
        s=s.replace("  F64 d=", "  I64 low,high,elapsed;\n  F64 d=")
        s=s.replace("  start=GetTSC;", """  elapsed=0;
  for(low=0;low<SAMPLE_SIZE;low+=100000){
    high=Min(low+100000,SAMPLE_SIZE);
    start=GetTSC;""")
        s=s.replace("i=0;i<SAMPLE_SIZE;i++","i=low;i<high;i++")
        s=s.replace("  end=GetTSC;","""    end=GetTSC;
    elapsed+=end-start;
    Yield;
  }""")
        return (s.replace("_time=end-start;","_time=elapsed;")
                .replace("SAMPLE_SIZE",str(count)).replace(" Cycles:", " ns/op:"))
    return s
