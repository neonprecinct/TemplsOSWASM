"""Browser scheduler adaptations of Kernel/Job.HC and SerialDev/Message.HC.

The event loop is single-threaded. Preserve the guest CJob queues and
message fields. Interrupt masks and device polling do
not run. The compiler emits the suspension at the JIT call site.
"""


def lower(f):
    s = f.body
    # The wakeup half of SleepUntil restores the guest idle bit in wakeTask.
    # The single-threaded browser timer replaces the scheduler's Yield.
    if f.path == "Kernel/KMisc.HC" and f.name == "SleepUntil":
        s = s[: s.index("  Yield;")] + "  PortClockPause(wake_jiffy,old_idle);\n}"
    if f.path == "Kernel/KMisc.HC" and f.name == "Sleep":
        s = s.replace("    Yield;", "    PortClockPause(0,-1);")
    if f.path == "Kernel/Job.HC" and f.name == "TaskMsg":
        # Keep the ISO's SEMA_RECORD_MACRO branch and Adam-owned CJob
        # copies, stripping only hardware interrupt control.
        s = s.replace("  PUSHFD", "").replace("    CLI", "").replace("  CLI", "")
        # The browser macro belongs to the active editor, never another
        # task or the prompt. Do not retain keys from unrelated programs.
        s = s.replace("srv!=sys_macro_task", "macro_editor_doc && srv==Fs && srv!=sys_macro_task")
        s = s.replace("    tmpc1=AMAllocIdent(tmpc);", """    tmpc1=NULL;
    if(QueCnt(&sys_macro_head)<4096)tmpc1=AMAllocIdent(tmpc);""")
        s = s.replace("    QueIns(tmpc1,sys_macro_head.last);", """    if(tmpc1)QueIns(tmpc1,sys_macro_head.last);
    else {macro_limit=TRUE;LBtr(&sys_semas[SEMA_RECORD_MACRO],0);}""")
        s = s.replace(
            "tmpc=ACAlloc(sizeof(CJob));",
            "tmpc=ACAlloc(sizeof(CJob));if(!tmpc)return NULL;",
        )
        s = s.replace(
            "  tmpc->ctrl=", "  if(!srv){JobDel(tmpc);return NULL;}\n  tmpc->ctrl="
        )
    if f.path in ("Kernel/KeyDev.HC", "Adam/Training.HC"):
        import keydescr
        s=keydescr.lower(f,s)
    if f.path == "Adam/DolDoc/DocEd.HC" and f.name == "View":
        return s.replace("do ch=DocGetKey;", "do {ch=DocGetKey;if(ch<0)return -1;}")
    if f.path == "Adam/DolDoc/DocGet.HC" and f.name == "DocGetKey":
        # While a line is being edited the document supplies the echo.
        s = s.replace("DocPut", "term").replace(
            "  I64 ch,sc;", "  CDoc *term=DocPut;I64 ch,sc;"
        )
        return s.replace("GetKey(&sc,TRUE)", "GetKey(&sc,!PortLine(0))").replace(
            "    DocRecalc(term);", "    if(ch<0)return -1;\n    DocRecalc(term);"
        )
    if f.path == "Adam/DolDoc/DocGet.HC" and f.name == "DocGetStr2":
        # Keep a temporary input document across yields. The original
        # DocScanLine loop reads its entries, including embedded newlines.
        read = s[
            s.index("    if (res=DocScanLine") : s.index(
                "  } else {\n    doc_e=doc->cur_entry;"
            )
        ]
        return (
            s[: s.index('  "$$PT$$";')]
            + r"""
  doc=PortLine(1);
  if(!doc)throw('LineMem');
  do {
    ch=DocGetKey(&sc);
    if(ch<0)return -1;
    if(ch==CH_SHIFT_ESC){
      PortLine(3);
      if(flags&GSF_SHIFT_ESC_EXIT)throw('LineExit');
      return StrNew("");
    }
    if(ch==CH_ESC){
      if(flags&GSF_WITH_NEW_LINE)break;
      continue;
    }
    if(ch=='\n' && !(flags&GSF_WITH_NEW_LINE) && !((sc&SCF_CTRL)&&(sc&SCF_SHIFT)))break;
    DocPutKey(doc,ch,sc);
    PortLine(2);
  } while(TRUE);
  doc_e=doc->head.next;
  if(flags&GSF_WITH_NEW_LINE){
"""
            + read
            + """
  }else res=DocScanLine(doc,doc_e,NULL);
  PortLine(3);
  return res;
}"""
        )
    if f.path == "Adam/DolDoc/DocGet.HC" and f.name in ("GetI64", "GetF64", "GetDate"):
        # Reuse the active line on reentry. The nested compiler executes
        # the same ToI64 / ToF64 expressions as the original prompt.
        args = "dft,dft" if f.name == "GetDate" else "dft"
        s = s.replace(
            'if (msg)\n      "" msg,' + args + ";",
            "if(msg&&!PortLine(0))Print(msg," + args + ");",
        )
        s = s.replace("st=GetStr;", "st=GetStr;if(st==-1)return 0;")
        s = s.replace("ExePrint2(", "ExePrint(").replace(
            "okay=TRUE;", "okay=!PortLine(4);"
        )
        return s
    if f.path != "Kernel/SerialDev/Message.HC":
        return s
    if f.name == "ScanMsg":
        # Keep the ISO job dispatch on the receiving task. The guest has
        # no saved hardware flags. Skip the call for an empty or input
        # queue, where JobRunOne would immediately return JOB_DONE.
        # A foreign command or a held result lock must remain queued,
        # without spinning on the same non-message until fuel runs out.
        # Inspect the descriptor flag before freeing its owner.
        s = s.replace(
            "  old_flags=GetRFlags;", "  if(!TaskValidate(task))return MSG_NULL;"
        )
        s = s.replace("if (task==Fs)", "if (task==Fs && tmpc1->next!=tmpc1 && tmpc1->next->job_code>=JOBT_EXE_STR)")
        s = s.replace("JobsHndlr(old_flags);", "JobsHndlr(0);")
        s = s.replace("if (tmpc==tmpc1)", "if (tmpc==tmpc1 || tmpc->job_code!=JOBT_MSG || Bt(&task->srv_ctrl.flags,JOBCf_LOCKED))")
        s = s.replace("SetRFlags(old_flags);", "")
        s = s.replace("JobDel(tmpc);", "old_flags=tmpc->aux2;JobDel(tmpc);")
        s = s.replace("tmpc->aux2&SCF_KEY_DESC", "old_flags&SCF_KEY_DESC")
        s = s.replace("goto sm_done;", "return res;").replace("sm_done:", "")
    elif f.name == "GetMsg":
        # A negative return is private to the Wasm call boundary. The JIT
        # pauses the caller and retries the scan on the next matching event.
        s = s.replace(
            "    Yield;", "    if(task!=Fs)throw('WaitTask');PortLine(6);return -1;"
        )
    elif f.name == "GetKey":
        s = s[: s.index("  Bool cursor_on")] + """
        if (!ScanKey(&ch,&sc,FALSE)) {
          LBts(&Fs->task_flags,TASKf_IDLE);
          LBts(&Fs->task_flags,TASKf_AWAITING_MSG);
          PortLine(5);return -1;
        }
        LBtr(&Fs->task_flags,TASKf_IDLE);
        """ + s[s.index("  if (echo)") :]
    elif f.name == "GetStr":
        s = s.replace(
            'if (msg)\n    "" msg,dft;', "if(msg&&!PortLine(0))Print(msg,dft);"
        )
        s = s.replace(
            "st=(*fp_getstr2)(flags);", "st=DocGetStr2(flags);if(st==-1)return -1;"
        )
    elif f.name == "GetS":
        # The raw branch stores bytes directly in the caller's buffer.
        # Its offset, unlike the bytes themselves, is a stack local.
        s = s.replace("I64 ch,i=0;", "I64 ch,i=PortLine(7);")
        s = s.replace(
            "ch=GetChar(,FALSE,IsDbgMode);",
            "ch=GetChar(,FALSE,FALSE);if(ch<0){PortLine(-i-1);return -1;}",
        )
        s = s.replace("i--;\n\t  '' ch;", "i--;PortLine(8);")
        s = s.replace("'' ch;", "PutChars(ch);")
        s = s.replace("st=GetStr;", "st=GetStr;if(st==-1)return -1;")
        s = s.replace("if (!size || !buf)", "if (size<=0 || !buf)")
    elif f.name == "GetChar":
        s = s.replace("  if (echo)", "  if(ch1<0)return ch1;\n  if (echo)")
    return s
