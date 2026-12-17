"""Lower direct-screen output and the sleeping mouse callback from ISO sources."""

from pathlib import Path

import taskview

DIAGNOSTICS = {
    "TaskRegAddr","Dr","RawDr","Dbg","Fault2","Fault3","S",
    "Panic",
    "DbgHelp",
    "BptFind", "BptS", "BptR", "B", "B2", "G", "G2", "Dbg2",
    "SysGetStr2",
    "ChkOnStk",
    "UnusedStk",
    "Caller",
    "TaskCaller",
    "CallerRep",
    "StkRep",
    "ChkPtr",
    "ChkCodePtr",
    "D",
    "Dm",
    "Da",
    "RawD",
    "RawDm",
    "RawPrint",
}


def adapt(f, s):
    s=taskview.adapt(f,s)
    if f.path == "Compiler/UAsm.HC" and f.name in ("U","Un"):
        # Keep the original listing loop and return cursor. Its backend
        # reads the current compiled Wasm bodies through checked handles.
        s = (s[:s.index("  if (seg_size==16)")]
             + "  if(seg_size!=64 || cnt<0 || cnt>4096)return 0;\n"
             + s[s.index('  "$$HL,1$$";'):])
        if f.name == "Un":
            # A Wasm listing cursor is opaque. Apply the byte count using
            # actual instruction widths, including variable-length operands.
            s = s.replace("U8 buf[1024],*end_rip=rip(I64)+cnt;", "U8 buf[1024]; I64 width;")
            s = s.replace("while (rip<end_rip)", "while (cnt>0)").replace(
                "    Ui(buf,&rip,seg_size);",
                "    width=PortWasmLine(buf,&rip);\n    if(!width)break;\n    cnt-=width;")
        return s.replace("    Ui(buf,&rip,seg_size);", "    if(!PortWasmLine(buf,&rip))break;")
    if f.path == "Adam/ADbg.HC" and f.name == "FunRep":
        # Packed CMemberLst records retain argument and local offsets. Wasm
        # exposes no saved hardware registers to overlay on a supplied image.
        s = (
            s[: s.index("      if (task) {")]
            + "      if(task && task!=Fs)return;\n      "
            + s[s.index("ClassRep(rbp,st,max_depth,TRUE);") :]
        )
        return s[: s.index("\tif (0<=tmpm->reg")] + "\t" + s[s.index('"%08tX %s') :]
    if f.path == "Kernel/KDbg.HC":
        # Breakpoints are guest CBpt entries. The val byte records whether
        # an entry is armed. WebAssembly functions are immutable and their
        # stable procedure IDs are never dereferenced as data addresses.
        if f.name == "BptS":
            return (s.replace("    tmpb=CAlloc", "    if (!ChkCodePtr(addr))return FALSE;\n    tmpb=CAlloc")
                    .replace("    tmpb->addr=addr;", "    if (!tmpb)return FALSE;\n    tmpb->addr=addr;")
                    .replace("tmpb->val=*addr;", "tmpb->val=live;")
                    .replace("    if (task==Fs && live)\n      *addr=OC_BPT;", ""))
        if f.name in ("BptR", "B2"):
            return s.replace("    if (task==Fs && live)\n      *tmpb->addr=tmpb->val;",
                             "    if (live)tmpb->val=FALSE;")
        if f.name == "S":
            # Retain the task-local stop and resume. S advances one direct
            # call in the held HolyC command. No trap flag or saved PC.
            return (s[:s.index("  PUSHFD")] + r"""  if (task!=Fs || ip!=INVALID_PTR || !PortStep(task)) {
    "Step requires a paused sequence of direct calls.\n";
    return;
  }
  LBtr(&task->task_flags,TASKf_DISABLE_BPTS);
}""")
        if f.name == "G":
            # No CPU instruction pointer to redirect. The active task
            # returns to its saved command when its disable flag clears.
            start=s.index("  if (ip!=")
            return (s[:start]+r"""  if (task!=Fs || ip!=INVALID_PTR) return;
  CBpt *entry=BptFind(task->rip,task);
  if (entry && entry->val)
    "\n>B2; Clear all break points\n>G2; Clear all break points and Go\n";
  else {
    LBtr(&task->task_flags,TASKf_DISABLE_BPTS);
    "Exit Dbg\n";
  }
}""")
        if f.name == "G2":
            return (s[:s.index("  B2(task);")] + "  if(task!=Fs || ip!=INVALID_PTR)return;\n  B2(task);\n"
                    +s[s.index("  G(ip,task);"):])
        if f.name == "Dbg2":
            # UserTaskCont normally runs a nested prompt synchronously.
            # Return to the browser terminal instead while the task owns
            # the suspended command and can still inspect its symbols.
            return ("{\n  Bool old_waiting_msg;\n" +
                    s[s.index("  old_waiting_msg=LBtr"):s.index("  old_win_inhibit=Fs")] +
                    r"""  LBts(&Fs->task_flags,TASKf_DISABLE_BPTS);
  "Breakpoint %P\n",Fs->rip;
  "Inspect at the prompt. G2; clears breakpoints and resumes.\n";
""" + s[s.index("  LBEqu(&Fs->task_flags"):])
        if f.name == "SysGetStr2":
            # The raw buffer and its offset must both survive a key wait.
            return s.replace("U8 buf[512];", "U8 *buf=PortLine(11);").replace(
                "GetS(buf,512,FALSE);", "if(GetS(buf,512,FALSE)<0)return -1;"
            )
        if f.name == "DbgHelp":
            # Retain the applicable ISO examples. Hardware registers, raw
            # instruction addresses and debugger interrupts do not exist.
            keep = (
                "EdLite(",
                "Dm(Fs,",
                "ClassRep(",
                "CallerRep;",
                "B2;", "G;",
                "I64 i;",
                "Man(",
                "Fix;",
                "Exit;",
            )
            text = [
                line
                for line in s.splitlines()
                if line.strip().startswith('">') and line.strip()[2:].startswith(keep)
            ]
            assert len(text) >= 6
            return s[: s.index('\t">EdLite')] + "\n".join(text) + ";\n}"
        # Caller follows a read-only linked list of live HolyC handles.
        # Wasm activation records are private to the browser engine.
        if f.name == "Fault2":
            # Report in the current terminal. The guest can query its own
            # CTask at this point. Keep the display and mode restoration,
            # without switching tasks or referring to CPU exception state.
            s=(s[:s.index("  if (!IsDbgMode)")]
               + s[s.index("    was_silent="):s.index('    "Fault:0x')]
               + r"""    "Fault:0x%02X  Err Code:%08X\n",fault_num,fault_err_code;
"""
               + s[s.index("    was_in_dbg=DbgMode"):s.index('    "RIP:')]
               + s[s.index("    Fault3(fault_num"):s.index("    Raw(was_raw);")]
               + "    text.raw_flags=old_raw_flags;\n"
               + s[s.index("  SingleUser(was_single_user);"):s.index("  if (LBtr(&Fs->task_flags,TASKf_KILL_AFTER_DBG")]
               + "}")
            return s
        if f.name == "Fault3":
            # A browser task returns to its own prompt after a report.
            # Enter the existing safe breakpoint path only for breakpoints.
            return (s[:s.index("  no_warn")] + s[s.index('  "\\n\\tTempleOS Debugger'):s.index("  Beep(")]
                    +s[s.index("  if (fault_num==I_DBG)"):s.index("  Dbg2;")]
                    +"  if(fault_num==I_BPT)Dbg2;\n}")
        if f.name == "Panic":
            # Unwind after the original diagnostic and mode restoration.
            # Check the whole message while still in the caller's mode.
            # A pointer to a prior JIT literal may have already expired.
            s=s.replace("  dbg.msg=msg;","  if(msg)StrLen(msg);\n  dbg.msg=msg;")
            return (s[:s.index("  INT I_DBG")] + "  PortFault(I_DBG,0);\n"
                    +"  if(panic)throw('Panic');\n}")
        if f.name == "ChkOnStk":
            return """{
  Bool res=FALSE;
  if (!task)task=Fs;
  if (task==Fs && PortStackSlot(ptr,task))res=TRUE;
  if (task==Fs && task->stk && MSize(task->stk)>=sizeof(CTaskStk)) {
    U8 *base=task->stk(U8 *)+sizeof(CTaskStk);
    if (base<=ptr<=base+task->stk->stk_size)res=TRUE;
  }
  return res;
}"""
        if f.name == "UnusedStk":
            return (
                s[: s.index("  PUSHFD")]
                + """  if(task==Fs && task->stk && MSize(task->stk)>=sizeof(CTaskStk))
    res=task->stk->stk_ptr-task->stk(I64)-sizeof(CTaskStk);
  else
    res=PortStackFree(task);
  return res;
}"""
            )
        if f.name == "Caller":
            return s.replace("rbp=GetRBP", "rbp=PortStackFrames(Fs)").replace(
                "  while (num--)", "  if (!rbp || num<0)return NULL;\n  while (num--)"
            )
        if f.name == "TaskCaller":
            # Other tasks have no inspectable native stack in a page.
            return s[: s.index("  rbp=task->rbp;")] + "  return NULL;\n}"
        if f.name == "StkRep":
            # Report the frame handle and its resolved HolyC name in
            # each row. Neither Wasm registers nor C memory are exposed.
            return (s[: s.index("  PUSHFD")] + r"""  U8 *name;
  rbp=PortStackFrames(task);
  for (i=0;i<STK_REP_LEN && rbp;i++) {
    ptr=rbp+1;
    addr=*ptr;
    name=PortStackName(addr);
    "%08X [frame+%04X]: %016X %s\n",ptr,i*16,addr,name;
    Free(name);
    rbp=*rbp;
  }
  '\n';
  Fs->hash_table=old_hash;
}""").replace("STK_REP_LEN", "32").replace("**rbp,**rsp", "**rbp,**ptr")
        if f.name == "CallerRep":
            s = s.replace("  I64 **ptr;", "  U8 *name; I64 **ptr;")
            s = s.replace(
                r'    "%08X:%08tX:%P\n",ptr,*ptr,*ptr;',
                r"""    name=PortStackName(*ptr);
    "%08X:%08tX:%s\n",ptr,*ptr,name;
    Free(name);""",
            )
            return (
                s[: s.index("  if (!rbp)")]
                + "  if (!rbp)rbp=PortStackFrames(task);\n"
                + s[s.index('  "CallerRep:') :]
            )

    if f.path == "Kernel/EdLite.HC" and f.name in ("FixSet", "Fix"):
        # The foreground compiler is synchronous. Never suspend it inside
        # an error handler while the failed compilation is still current.
        lock = "LBts(&sys_semas[SEMA_FIX],0)"
        wait = "while (" + lock + ")\n    Yield;"
        if f.name == "FixSet":
            return s.replace(wait, "if (" + lock + ") {Free(st);return;}").replace(
                "dbg.fix_file_line=AStrNew(st);",
                "dbg.fix_file_line=AStrNew(st);Free(st);",
            )
        return s.replace(wait, "if (!dbg.fix_file_line||" + lock + ") return FALSE;")

    if f.path == "Kernel/KDbg.HC" and f.name in DIAGNOSTICS:
        if f.name in ("ChkPtr", "ChkCodePtr"):
            # Linear-memory object bounds and registered procedure
            # handles replace the old physical mapping test.
            test = "PortPointer(ptr,1)" if f.name=="ChkCodePtr" else "*MemPageTable(ptr)&1"
            return (
                s[: s.index("  if (mem_heap_base")]
                + "  if (ptr) {\n"
                + s[
                    s.index("    if (*MemPageTable(ptr)") : s.index("  } else if")
                ].replace("*MemPageTable(ptr)&1", test)
                + "  } else return FALSE;\n}"
            )
        # Wait on the browser clock in place of spinning in a critical section.
        s = s.replace("Busy(mS<<10);", "Sleep(mS);")
    if f.path == "Kernel/EdLite.HC" and f.name == "EdLite":
        # Restore the entire console configuration when closing the editor.
        a = s.index("  text.raw_flags=text.raw_flags&~RWF_SHOW_DOLLAR")
        b = s.index("\n", a)
        s = s[:a] + "  text.raw_flags=old_raw_flags;" + s[b:]

    if f.path == "Kernel/Display.HC" and f.name == "RawPutChar":
        # Keep the filtering and cursor logic. The last step writes to the
        # same packed glyph format consumed by GrUpdateTextFG.
        s = s[: s.index("    if (!Bt(&sys_run_level,RLf_VGA)")]
        s = s.replace(
            "  I64 i,row,col;\n  U8 *ptr,*ptr1,*ptr2;",
            """
  I64 row,col;
  if(text.cols<=0 || text.rows<=0)return;
  if(text.raw_col<0)text.raw_col=0;""",
        )
        s = s.replace(
            "ch==CH_BACKSPACE) {", "ch==CH_BACKSPACE) {\n    if(!text.raw_col)return;"
        )
        # EdLiteUpdate emits this full-block cursor explicitly. The
        # normal displayable bitmap excludes the delete character.
        s = s.replace(
            "Bt(char_bmp_displayable,ch)", "ch==0x7F || Bt(char_bmp_displayable,ch&255)"
        )
        s += """    if (text.raw_flags&RWF_SCROLL && text.raw_col && !row && !col) {
      PortRawCell(-1,0);
      text.raw_col-=text.cols;
      row=text.rows-1;
    }
    PortRawCell(row*text.cols+col,ch);
    text.raw_col++;
  }
}"""
    if f.path == "Kernel/KMisc.HC" and f.name == "Raw":
        s = s.replace("  if (!val)\n    VGAFlush;\n", "")
    if f.path == "Adam/InFile.HC" and f.name == "InSetMs":
        # Specialize Line at its one static target. A direct call preserves
        # the entire segment's local fixed-point state across Sleep.
        raw = Path("T/Adam/Gr/GrMath.HC").read_text("latin1")
        i = raw.index("{", raw.index("public Bool Line(")) + 1
        line = raw[i : raw.index("\n}", i)]
        line = line.replace("(*fp_plot)(aux_data,", "InSetMsPlot(mS,")
        line = line.replace("return FALSE;", "return;").replace(
            "return TRUE;", "return;"
        )
        s = s.replace(
            "  Line(mS,ms.pos.x,ms.pos.y,ms.pos.z,x,y,z,&InSetMsPlot);",
            "  I64 x1=ms.pos.x,y1=ms.pos.y,z1=ms.pos.z,x2=x,y2=y,z2=z,step=1,start=0;\n"
            + line,
        )
    return s
