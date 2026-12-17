"""Select V5.03 kernel initialization paths for the linked browser module."""

from pathlib import Path
import re


def config_defaults(source):
    """Select the pre-mounted drive and the ISO's defaults inside #exe."""
    begin=source.index("  I64 ch;",source.index("CDoc *KCfgAddDev("))
    end=source.index("  return doc;",begin)
    block=source[begin:end]
    drive="".join(line for line in block.splitlines(True)
                  if "CDoc *doc=DocNew;" in line or "c->boot_drv_let=Drv2Let(" in line)
    assert drive.count("\n")==2
    source=source[:begin]+drive+"\n"*(block.count("\n")-2)+source[end:]
    begin=source.index("  c->dsk_cache_size_exp=GetStr(")
    end=source.index("  return c;",begin)
    block=source[begin:end]
    default=re.search(r'"Scale2Mem\(0x[0-9a-fA-F]+,0x[0-9a-fA-F]+\)"',block)[0]
    # Successive #exe blocks have distinct Wasm locals. Publish the
    # actual packed object to the parent lexer for later source expressions.
    setup=('  c->dsk_cache_size_exp=StrNew('+default+');\n'
           '  PortStream(0,c);\n'
           '  StreamPrint("#define kernel_cfg (%d(CKCfg *))\\n",c);\n')
    assert setup.count("\n")<=block.count("\n")
    return source[:begin]+setup+"\n"*(block.count("\n")-setup.count("\n"))+source[end:]


def adapt(f, s):
    if f.path == "Kernel/KCfg.HC" and f.name == "KCfgAddDev":
        # The page has already mounted its volumes. Retain the boot-drive
        # choice and original CDoc ownership. No controller setup is needed.
        start=s.index(r'  "\n\n$$BK,1$$')
        return (s[:start] + "  if (!Let2Drv(c->boot_drv_let,FALSE))\n"
                "    c->boot_drv_let=Drv2Let(Fs->cur_dv);\n" + s[s.index("  return doc;"):])

    if f.path == "Kernel/StrB.HC" and f.name == "GetOutOfDollar":
        # MakeDoc.HC binds fp_doc_put to DocPut. The browser's packed
        # document and raw console have separate dollar state machines.
        # Send each closing character to the same path as the opening one.
        return s.replace("fp_doc_put && (doc=(*fp_doc_put)(Fs))",
                         "(doc=DocPut(Fs))").replace(
            "'$$';", "RawPutChar(36);", 1
        ).replace("'$$';", "DocPutKey(doc,36,0);", 1)
    if f.path == "Kernel/StrB.HC" and f.name == "Help":
        # The browser desktop has no hardware debugger mode. Open the
        # ISO popup's document at the top with the same viewer as F1.
        title = re.search(r'Type\(\\\"([^"]+?)\\\"\);DocTop;View;', s)[1]
        return s[:s.index("  if (IsDbgMode)")] + '  PortHelpView("' + title + '");\n}'
    if f.path == "Adam/Training.HC" and f.name == "TipOfDay":
        # Walking the circular list RandU16 times can exhaust the
        # synchronous call budget. Count a single lap first. Empty or
        # user-edited tip documents without a marker must terminate.
        return s.replace("  CDocEntry *doc_e=doc->head.next;", """  CDocEntry *doc_e;
  I64 total=0;
  if (!doc) {DocDel(doc2);return;}
  for (doc_e=doc->head.next;doc_e!=doc;doc_e=doc_e->next)
    if (doc_e->type_u8==DOCT_TEXT && *doc_e->tag=='*')
      total++;
  if (!total) {DocDel(doc2);DocDel(doc);return;}
  i%=total;
  doc_e=doc->head.next;""")

    if f.path == "Adam/Win.HC":
        if f.name == "ExtendedASCII":
            # The document and return value belong to the foreground
            # terminal. Deliver the chosen byte to its line editor.
            return s.replace("PostMsg(ext_ASCII_task,MSG_KEY_DOWN_UP,i,Char2ScanCode(i));",
                             "PortKeyHook(52,i);")
        if f.name == "CtrlAltA":
            return s.replace("ext_ASCII_task=sys_focus_task","sys_focus_task").replace(
                "Spawn(&ExtendedASCII);", "ExtendedASCII;")
        if f.name == "CtrlAltG":
            return s.replace('PopUp("WinGrid(ON);");','WinGrid(ON);').replace(
                'PopUp("WinGrid(OFF);");','WinGrid(OFF);')

    if f.path == "Kernel/KeyDev.HC":
        if f.name == "CtrlAltCBSet":
            # The handler, both labels and the IRQ bit belong to one
            # binding. An expiring include-local address must not become
            # an implicit unregister or destroy the previous binding.
            target = "keydev.fp_ctrl_alt_cbs[ch]=fp_hndlr;"
            assert s.count(target)==1
            return s.replace(target,
                "if(!PortKeyHook(ch+26,fp_hndlr) && fp_hndlr)throw('KeyHook');\n    "+target)
        if f.name == "CtrlAltV":
            return s.replace("VGAFlush;", "PortBoot(5);")
        if f.name == "KeyDevInit":
            original=Path("T/Adam/Win.HC").read_text("latin1")
            registrations = re.findall(r"CtrlAltCBSet\('[AG]',[^;]*;",original)
            assert len(registrations)==2
            s=s[:s.rindex("}")]+"\n".join(registrations)+"\n}"
            # Native breakpoint handlers cannot be registered in a page.
            return re.sub(r"  CtrlAltCBSet\('D'.*?\n", "", s).replace(
                "Cmd\x1f/VGA Flush", "Cmd\x1f/Redraw screen"
            )
        if f.name == "KeyDescSet":
            return s.replace("keydev.hndlr=Caller;", "keydev.hndlr=PortBoot(6);")
    if f.path != "Kernel/KMain.HC":
        return s
    if f.name == "SysGlblsInit":
        # Bit tables are fixed fields of the guest state. The host lays
        # out these two arrays before this routine fills them at boot.
        head = s[s.index("  QueInit(&sys_macro_head);") : s.index("  #exe")]
        defs = Path("T/Kernel/KernelA.HH").read_text("latin1")
        for macro in ("DFT_ISO_FILENAME", "DFT_ISO_C_FILENAME"):
            value = re.search(r"#define\s+" + macro + r'\s+("[^"]+")', defs)[1]
            head = head.replace(macro, value)
        return (
            "{\n  I64 i,j;\n  if(rev_bits_table[1])return;\n"
            + head
            # Adam's exception queue must exist before the guest drive probe.
            + line(Path("T/Kernel/KTask.HC").read_text("latin1"),
                   "QueInit(&task->next_except);").replace("task->","Fs->")
            + s[s.index("  for (i=0;i<256;") : s.index("  ext=CAlloc")]
            + "  KeyDevInit;\n"
            # KMathB indexes the 617 powers at 1..617. Leave entry
            # zero unused and provide storage for the final exponent.
            + s[s.index("  pow10_I64=CAlloc"):s.index("  QueInit(&scrncast.snd_head);")]
                .replace("308+308+1", "308+308+2")
            + s[
                s.index("  QueInit(&scrncast.snd_head);") : s.index(
                    "  QueInit(&dev.pci_head"
                )
            ]
            + line(s,"QueInit(&dev.pci_head);")
            + line(s,"dev.mem64_ptr=mem_mapped_space;").replace(
                "dev.mem64_ptr=mem_mapped_space;", "PortMem64(0,0,0,0);")
            + line(s,"dbg.int_fault_code=IntFaultHndlrsNew;")
            + "}"
        )
    if f.name == "SysGrInit":
        # The browser supplies actual character dimensions. Keep the two
        # ISO font assignments and the V5.03 graphics-mode border indices.
        return (
            s[: s.index("  text.vga_alias")]
            + "  PortBoot(4);\n"
            + s[s.index("    text.border_chars[2] (I64)=0x") : s.rindex("  }")]
            + "}"
        )
    if f.name == "TimersInit":
        # Select the original no-HPET path. GetTSC uses monotonic nanoseconds.
        return (
            "{\n"
            + s[s.index("    cnts.HPET_freq=0;") : s.rindex("  }")]
            + """  cnts.time_stamp_freq=1000000000;
  cnts.time_stamp_kHz_freq=1000000;
  cnts.time_stamp_freq_initial=cnts.time_stamp_freq;
  cnts.time_stamp_calibrated=TRUE;
}"""
        )
    if f.name == "KMain":
        # The Wasm loader has already linked the kernel and compiler.
        # The browser continuation enters StartOS after KMain returns, so
        # suspended code never needs to retain a host or Wasm call frame.
        return (
            "{\n  if(!PortBoot(0))return;\n  SysGlblsInit;\n"
            + line(s, "Mem32DevInit;")
            + line(s, "UncachedAliasAlloc;")
            + s[s.index("  SysGrInit;") : s.index("  TaskDerivedValsUpdate;")]
            + "  PortBoot(1);\n"
            + line(s, "Core0Init;")
            + line(s, "IntInit1;")
            + line(s, "LBts(&sys_run_level,RLf_RAW);")
            + line(s, "TimersInit;")
            + line(s, "IntsInit;")
            + "  PortBoot(2);\n"
            + line(s, "IntInit2;")
            + line(s, "BlkDevsInitAll;")
            + line(s, "LBts(&sys_run_level,RLf_BLKDEV);")
            + line(s, "KbdMsInit;")
            + line(s, "MsInit;")
            + line(s, "KbdInit;")
            + "  MsHardDrvrInstall;\n"
            + line(s, "LBts(&sys_run_level,RLf_COMPILER);")
            + "  PortBoot(3);\n}"
        )
    return s


def line(source, statement):
    return next(x for x in source.splitlines(True) if x.strip() == statement)


def keyboard(f, s):
    if f.path == "Kernel/SerialDev/Mouse.HC":
        if f.name == "MsHardGetType":
            # The page accepts wheel events, not PS/2 identification bytes.
            return (s[:s.index("  KbdMsCmdAck")] + "  KbdMsCmdAck(0);\n"
                    + line(s,"b=KbdCmdRead;")
                    + "  ms_hard.has_wheel=FALSE;\n  if(b)\n"
                    + line(s,"ms_hard.has_wheel=TRUE;")+"}")
        if f.name == "MsHardRst":
            # Pointer events already have absolute coordinates. There is
            # no packet size or controller negotiation on this device.
            return (
                "{\n" + s[s.index("  ms_hard.has_wheel="):s.index("  if (*0x40E")]
                + "  MsHardGetType;\n  ms.has_wheel=ms_hard.has_wheel;\n"
                + "  return ms.has_wheel;\n}"
            )
        if f.name == "MsHardDrvrInstall":
            return (s[:s.index("  OutU8")]
                + "  ms_hard.installed=ms_hard.irqs_working=FALSE;\n"
                + s[s.index("  for(i=0;i<5;"):s.index("  if (i=MsHardRst)")]
                + "  i=MsHardRst;\n" + s[s.index("  KbdMsRst;"):])
        if f.name == "IRQMsHard":
            # An ordinary HolyC callback retains the installation/reset
            # checks. No interrupt acknowledgement or interrupt state.
            return "{\n"+s[s.index("  if (ms_hard.install_in_progress"):]
        if f.name == "MsHardPktRead":
            # A FIFO item is a reference to one complete browser callback.
            # There are no protocol bytes or packet-size negotiation here.
            return ("{\n  U8 j,sample=PortInput(5,0);\n  if(!sample)return;\n"
                    + s[s.index("  if (GetTSC>"):s.index("  FifoU8Ins(ms_hard.fifo,")]
                    + "  FifoU8Ins(ms_hard.fifo,sample);\n"
                    + s[s.index("    while (FifoU8Rem(ms_hard.fifo,"):])
        if f.name == "MsHardHndlr":
            # DOM buttons uses the same left/right bits. Canvas coordinates
            # are already absolute, with one signed wheel delta per event.
            # WinMsUpdate runs the grid and scaling logic on these values.
            return ("""{
  U8 sample;
  I64 buttons;
  if(!FifoU8Rem(ms_hard.fifo2,&sample))return;
  buttons=PortInput(6,sample);
  if(buttons<0)return;
""" + line(s,"MsHardSetPre;")
                    + s[s.index("  ms_hard.bttns[0]"):s.index("  ms_hard.bttns[2]")].replace("ms_buf[0]","buttons")
                    + """  ms_hard.pos.x=PortInput(7,sample);
  ms_hard.pos.y=PortInput(8,sample);
  ms_hard.pos.z+=PortInput(9,sample);
  MsHardSpeedSet;
  ms_hard.evt=TRUE;
}""")
        if f.name == "KbdMsHndlr":
            # These two flags now denote browser callbacks, not polling a
            # port. Preserve the source queue drains following those reads.
            return ("""{
  if(poll_kbd)IRQKbd;
  if(poll_ms)IRQMsHard;
""" + s[s.index("  if (ms_hard.install_in_progress)"):s.index("    if (poll_ms")].replace("    Yield;\n", "")
                    + s[s.index("      while (FifoU8Cnt(kbd.fifo2))"):s.index("    }\n  }\n}")]
                    + """    if (poll_ms && ms_hard.installed && ms_hard.evt) {
      MemCpy(&ms_last,&ms,sizeof(CMsStateGlbls));
      WinMsUpdate;
    }
  }
}""")

    if f.path != "Kernel/SerialDev/Keyboard.HC":
        return s
    if f.name == "IRQKbd":
        # Browser key callback. Keep the reset guard and FIFO read, with
        # no saved return address, processor state or IRQ manipulation.
        return ("{\n"+s[s.index("  if (ms_hard.install_in_progress"):s.index("  keydev.ctrl_alt_ret_addr")]
                + line(s,"KbdPktRead;")+"}")
    if f.name == "KbdCmdSend":
        # Use logical input operations in place of PS/2 command strings.
        # Browser dispatch is synchronous. Polling inside Wasm would block
        # events until the old timeout had elapsed.
        return ("{\n  if(port==2 || port==3){PortInput(port,val);return;}\n"
                "  if(port==4 && PortInput(10,val))return;\n"
                +line(s,"throw;").replace("throw;", "throw('Input');")+"}")
    if f.name == "KbdCmdRead":
        return ("{\n  I64 result=PortInput(11,1);\n  if(result>=0)return result;\n"
                +line(s,"throw;").replace("throw;", "throw('Input');")+"}")
    if f.name == "KbdMsCmdAck":
        # One checked request at a time. Leave the final reply for the
        # requesting HolyC procedure, independently of the key FIFO.
        return (s[:s.index("    timeout=5;")]
                + "    if(argv[i]<0 || argv[i]>1){KbdCmdFlush;throw('Input');}\n"
                "    KbdCmdSend(4,argv[i]);\n    ack=PortInput(11,0);\n"
                "    if(ack<0)throw('Input');\n  }\n}")
    if f.name == "KbdCmdFlush":
        return "{PortInput(1,0);FifoU8Flush(kbd.fifo);}"
    if f.name == "KbdLEDsSet":
        # Report the virtual lock state. The browser owns physical LEDs.
        return (s[:s.index("    KbdCmdSend(")] +
                line(s,"KbdCmdSend(KBD_PORT,v);").replace("KBD_PORT","2") +
                s[s.index("  } catch"):])
    if f.name == "KbdInit":
        return ("{\n" + line(s, "KbdCmdFlush;")
                + line(s, "KbdLEDsSet(kbd.scan_code);") + "}")
    if f.name == "KbdTypeMatic":
        return "{\n  KbdCmdSend(3,delay);\n}"
    if f.name == "KbdPktRead":
        # One KeyboardEvent represents a complete physical key. There
        # are no partial prefixes or separate interrupt-time key chords.
        return ("{\n  I64 sample=PortInput(0,0);\n"
                + "  U8 raw_byte;\n  if (sample<0) return;\n"
                + s[s.index("  if (GetTSC>"):s.index("  raw_byte=InU8")]
                # KeyboardEvent supplies modifier and lock state. MsUpdate
                # and KbdBuildSC own the other held buttons and keys.
                + "  kbd.scan_code=sample|(kbd.scan_code&"
                + "(SCF_MS_L_DOWN|SCF_MS_R_DOWN|SCF_INS|SCF_DELETE));\n"
                + "  raw_byte=sample;\n"
                + s[s.rindex("    FifoU8Ins(kbd.fifo,raw_byte);"):s.rindex("  }")]
                + "}")
    if f.name == "KbdBuildSC":
        # KeyboardEvent.code already identifies the complete physical key.
        # Use both V5.03 mapping tables, modifier repeat suppression,
        # Insert / Delete state and Ctrl-Alt dispatch. The browser has
        # applied the current modifier transition and owns lock state.
        # Reconstruct the pre-press bit only for a fresh modifier down.
        # On release keep a sibling modifier still held according to DOM.
        s = (
            """{
  I64 ch,sc_flags,sc,sc2,sc_raw,new_key_f;
  sc_flags=*_last_sc&0x7FFFFF00;
  sc=raw_byte;
"""
            + s[s.index("  sc_raw=sc;") : s.index("  if (sc&SCF_KEY_UP)")]
            + """  if (!(sc_flags&SCF_KEY_UP) && !Bt(kbd.down_bitmap2,sc_raw)) {
    if (sc==SC_SHIFT) sc_flags&=~SCF_SHIFT;
    if (sc==SC_CTRL) sc_flags&=~SCF_CTRL;
    if (sc==SC_ALT) sc_flags&=~SCF_ALT;
  }
"""
            + s[s.index("  if (sc&SCF_KEY_UP)") : s.index("      case SC_SHIFT:")]
                .replace("if (sc&SCF_KEY_UP)", "if (sc_flags&SCF_KEY_UP)")
            + s[s.index("      case SC_DELETE:") : s.index("      case SC_CAPS:")]
            + s[s.index("    }\n  else\n    switch (sc)") : s.index("  if (set_LEDs")]
        )
        s = s.replace("Bt(&keydev.ctrl_alt_in_irq_flags,ch)==in_irq &&", "")
        s = s.replace("(*keydev.fp_ctrl_alt_cbs[ch])(sc);", "PortKeyHook(ch,sc);")
        return s + "  *_last_sc=sc;\n}"
    if f.name == "KbdHndlr":
        # Preserve both down bitmaps. The left and right modifiers have
        # distinct physical keys but share a normalized bit. Releasing
        # one leaves the other held if the browser still reports it.
        s = s.replace("      Btr(kbd.down_bitmap,kbd.scan_code.u8[0]);", """
      if (!(kbd.scan_code.u8[0]==SC_SHIFT && kbd.scan_code&SCF_SHIFT ||
            kbd.scan_code.u8[0]==SC_CTRL && kbd.scan_code&SCF_CTRL ||
            kbd.scan_code.u8[0]==SC_ALT && kbd.scan_code&SCF_ALT))
        Btr(kbd.down_bitmap,kbd.scan_code.u8[0]);""")
        return """{
  U8 raw_byte;
  if (!FifoU8Rem(kbd.fifo2,&raw_byte))
    raw_byte=kbd.scan_code.u8[0];
  KbdBuildSC(raw_byte,FALSE,NULL,&kbd.scan_code);
  KbdLEDsSet(kbd.scan_code);
""" + s[s.index("  if (Btr(&kbd.scan_code,SCf_NEW_KEY))") :]
    if f.name == "KbdMsgsQue":
        # The foreground command owns this event, even if it has changed
        # the focused task. A key wait only consumes key-down messages.
        return s.replace("task_focus=sys_focus_task", "task_focus=Fs").replace(
            "arg1=ScanCode2Char(arg2);",
            """arg1=PortKeyChar(arg2,ScanCode2Char(arg2));
      if(arg1<0)continue;""",
        )
    return s


def clock_tasks(f, s):
    if f.path == "Adam/Opt/Boot/BootRAM.HC" and f.name == "BootRAM":
        # Soft boot the already linked Wasm module. File-backed boot
        # images have no meaning here and must never be loaded.
        return "{if(filename)throw('NoImage');PortBoot(7);}"
    if f.path == "Adam/ARegistry.HC" and f.name == "OnceExe":
        # A cold start has no queued commands. Restoring an archive
        # mounts the supplied files only after this startup path.
        return s.replace("  try {", "  if(!PortBoot(9))return;\n  try {", 1)

    if f.path == "Kernel/KMain.HC" and f.name == "Reboot":
        # There is no reset controller. The page replaces the running
        # instance with a clean instance of its existing module.
        return "{PortBoot(7);}"
    if f.path == "Kernel/KMisc.HC":
        if f.name == "IntCore0TimerHndlr":
            # The original takes a timer lock and notifies the other
            # processors. One cooperative processor consumes the elapsed
            # time in one pass. Calibrate the integer period to the ISO
            # SYS_TIMER_FREQ, retaining the fractional tick between calls.
            normal = s[s.index("  lock cnts.jiffies"):s.index("  LBtr")].replace("lock ","")
            return (s[:s.index("  I64 i;")] + """  I64 prev=cnts.jiffies,now=GetTSC/1000000;
  I64 n=now-prev,period=SYS_TIMER0_PERIOD+1;
  I64 correction=SYS_TIMER_FREQ-period*JIFFY_FREQ;
  if (n==1) {
""" + normal + """  } else {
    cnts.jiffies=now;
    cnts.timer+=n*period;
  }
  cnts.timer+=now*correction/JIFFY_FREQ-prev*correction/JIFFY_FREQ;
}""")
        if f.name == "SysTimerRead":
            # Account for the fractional jiffy since the last delivered
            # tick, with a single sampled instant across the boundary.
            return s[:s.index("  I64 i,res;")] + """  CCntsGlbls *p=&cnts;
  I64 t=GetTSC,start=p->jiffies;
  I64 phase=start*(SYS_TIMER_FREQ%JIFFY_FREQ)%JIFFY_FREQ;
  I64 extra=(t-start*1000000)*SYS_TIMER_FREQ+phase*1000000;
  return p->timer+extra/1000000000;
}"""
        if f.name == "HPET":
            return s[: s.index("  return ")] + "  return GetTSC;\n}"
        if f.name == "TimeCal":
            # GetTSC has a fixed unit, independent of host CPU frequency.
            a = s.index("      cnts.time_stamp_kHz_freq=")
            return (
                "{\n  cnts.time_stamp_freq=1000000000;\n"
                + s[a : s.index("    }\n    POPFD", a)]
                + s[s.index("  return cnts.time_stamp_freq;") :]
            )
        if f.name == "PortNop":
            # The original short bus delay is roughly a microsecond.
            # Try the high-resolution clock for at most eight samples.
            # With a frozen or coarsened clock use a cooperative wakeup.
            assert "1.0uS-2.0uS" in s
            return "{I64 end=GetTSC+1000,i;for(i=0;i<8;i++)if(GetTSC>=end)return;Sleep(1);}"
        if f.name == "Busy":
            # Preserve the requested minimum duration without blocking
            # the tab. Convert microseconds to rounded-up milliseconds.
            param = re.search(r"(\w+S)/1000000", s)[1]
            return "{if("+param+"==1)PortNop;else if(" + param + ">0)Sleep(1+(" + param + "-1)/1000);}"
    if f.path == "Kernel/Sched.HC" and f.name == "TaskFocusNext":
        s = s.replace("  sys_focus_task=NULL;\n", "")
        return (
            s.replace(
                "if (!Bt(&task->win_inhibit",
                "if (task!=adam_task && task!=sys_winmgr_task && !Bt(&task->win_inhibit",
            )
            .replace("sys_focus_task=task;", "WinFocus(task);")
        )
    if f.path == "Kernel/KTask.HC" and f.name == "SrvTaskCont":
        # Process a single batch. The dispatcher wakes this same task
        # when another job is enqueued instead of spinning on Yield.
        return (
            "{\n  I64 old_flags=0;\n"
            + s[s.index("    if (JobsHndlr") : s.index("    Yield;")]
            + "}"
        )
    if f.path == "Kernel/KTask.HC" and f.name == "UserCmdLine":
        # A user terminal waits for the next event at the page boundary.
        return s[: s.index("  CallExtStr(")] + """  UserStartUp;
  LBts(&Fs->display_flags,DISPLAYf_SHOW);
  PortCommandTask(2,Fs,NULL);
}"""
    if f.path == "Kernel/KTask.HC" and f.name == "Spawn":
        # These two long-lived task entry points use the browser's
        # command and window slots, not the short-lived compute slots.
        return s.replace(
            "  task=PortTaskReserve",
            """  if(fp_start_addr==&SrvCmdLine)return PortCommandTask(0,parent,task_name);
  if(fp_start_addr==&UserCmdLine)return PortCommandTask(1,parent,task_name);
  task=PortTaskReserve""",
        )
    if f.path == "Kernel/KTask.HC" and f.name == "SrvCmdLine":
        return s.replace('CallExtStr("SrvStartUp");', "SrvStartUp;")
    return s
