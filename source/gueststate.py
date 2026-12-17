"""Browser adaptations of non-CPU kernel services. Inputs are ISO function bodies."""

import re
from pathlib import Path


def globals_for_page(head, refs, ids, constants, layouts):
    # Values of previously linker-allocated scalar variables remain in Wasm.
    for name, typ, count in [
        # Adam/Opt/Utils/Profiler.HC. Prof owns the sample buffer on Adam's
        # heap, so sessions can run repeated capture/report cycles.
        ("pf_jiffy_start", "I64", 0),
        ("pf_jiffy_end", "I64", 0),
        ("pf_array", "I64*", 0),
        ("pf_cpu", "I64", 0),
        ("pf_buf_in_ptr", "I64", 0),
        ("pf_depth", "I64", 0),
        ("pf_prof_active", "I64", 0),
        ("in_plot_l", "I64", 0),
        ("in_plot_r", "I64", 0),
        ("sys_clip_doc", "CDoc*", 0),
        ("sys_registry_doc", "CDoc*", 0),
        ("sys_macro_task", "CTask*", 0),
        ("sys_macro_repeat_n", "I64", 0),
        ("macro_editor_doc", "CDoc*", 0),
        ("macro_limit", "I64", 0),
        ("sys_os_version", "F64", 0),
        ("sys_compile_time", "CDate", 0),
        ("sys_msg_flags", "I64", 1),
        ("sys_ctrl_alt_flags", "I64", 1),
        ("registry_version", "F64", 0),
        ("sys_num_spawned_tasks", "I64", 0),
        ("sys_run_level", "U32", 0),
        ("sys_boot_src", "U32", 0),
        ("mem_boot_base", "U32", 0),
        ("sys_cache_line_width", "I64", 0),
        ("rev_bits_table", "U8*", 0),
        ("set_bits_table", "U8*", 0),
        ("pow10_I64", "F64*", 0),
    ]:
        ty = ids[typ.rstrip("*")] + typ.count("*") * 65536
        head.append(f" U8 {name}[{8*max(1,count)}];")
        refs.append(f'{{"{name}",{ty},{count},world.{name}}},')
    head.append(f'#define GUEST_DFT_CACHE_LINE_WIDTH {constants["DFT_CACHE_LINE_WIDTH"]}')
    # KernelB's byte globals control BlkPoolAdd and variable fills.
    # KCfgNew initially clears these configuration fields.
    for key in ("sys_mem_init_flag", "sys_mem_init_val",
                "sys_var_init_flag", "sys_var_init_val"):
        head.append(f" U8 guest_{key}[1];")
        refs.append(f'{{"{key}",{ids["U8"]},0,world.guest_{key}}},')
    # The zeroed public V5.03 installation record uses the packed
    # class size and offsets from KernelA.HH.
    head.append(f' U8 ins_reg[{layouts["CInsReg"]["size"]}];')
    refs.append(f'{{"ins_reg",{ids["CInsReg"]},0,world.ins_reg}},')
    head.append(f'#define GUEST_RLf_REGISTRY {constants["RLf_REGISTRY"]}')
    head.append(f'#define GUEST_RECORD_MACRO {constants["SEMA_RECORD_MACRO"]}')
    head.append(f' U8 captured_macro_name[{constants["STR_LEN"]}];')
    refs.append(
        f'{{"captured_macro_name",{ids["U8"]},{constants["STR_LEN"]},world.captured_macro_name}},'
    )
    # NewFiles compares timestamps against the release's original CDate.
    # Read only that metadata field. No executable bytes enter this record.
    offset = layouts["CKernel"]["fields"]["compile_time"]["offset"]
    with Path("T/0000Boot/0000Kernel.BIN.C").open("rb") as src:
        src.seek(offset)
        stamp = src.read(8)
    if len(stamp) != 8:
        raise ValueError("Missing ISO build date")
    head.append(
        f"#define GUEST_BUILD_CDATE 0x{int.from_bytes(stamp, 'little'):016X}ULL"
    )
    for key in ("GOD_GOOD_BITS", "GOD_BAD_BITS", "SYS_TIMER_FREQ"):
        head.append(f"#define GUEST_{key} {constants[key]}")
    for key in (
        "RLf_DOC",
        "RLf_WINMGR",
        "RLf_HOME",
        "RLf_ADAM_SERVER",
        "RLf_AUTO_COMPLETE",
        "RLf_ONCE_USER",
        "RLf_ONCE_ADAM",
        "CTRL_ALT_TAB",
        "CTRL_ALT_C",
        "CTRL_ALT_X",
    ):
        head.append(f"#define GUEST_{key} {constants[key]}")
    # The KStart32 progress labels alias fields in the contiguous array.
    # Expose both lookup paths at the same packed guest addresses.
    progress = layouts["CProgress"]["fields"]
    for i in range(constants["PROGRESS_BARS_NUM"]):
        for field, typ in [
            ("val", "I64"),
            ("max", "I64"),
            ("t0", "F64"),
            ("tf", "F64"),
            ("desc", "U8"),
        ]:
            data = progress[field]
            name = f"progress{i+1}" + ("_" + field if field != "val" else "")
            refs.append(
                f'{{"{name}",{ids[typ]},{data["count"]},world.sys_progresses[{i}]+{data["offset"]}}},'
            )
    for name in ["str", "type", "src_link", "idx", "exe_addr", "flags"]:
        head.append(
            f"#define SYMBOL_{name} {layouts['CHashFun']['fields'][name]['offset']}"
        )
    head.append(f'#define PROJECT_HEADER_BYTES ({layouts["CBinFile"]["size"]}+7)')
    head.append(f"#define SYMBOL_SIZE {layouts['CHashFun']['size']}")
    head.append(f"#define SYMBOL_KIND {constants['HTT_FUN']}")
    head.append(f"#define SYMBOL_EXTERN {constants['Cf_EXTERN']}")
    head.append(" U8 reverse_bits[256],popcounts[256],raw_input[512];")


def adapt(f, s):
    if f.path == "Adam/Opt/Utils/Profiler.HC":
        # The page has one cooperative CPU. Poll the monotonic browser clock
        # at HolyC loop edges and procedure entries in lieu of timer IRQs.
        if f.name == "ProfTimerInt":
            s = (
                s[: s.index("      if (task==Gs->idle_task)")]
                + """      i=PortSample(k);
      if (!i)break;
"""
                + s[s.index("      if (pf_buf_in_ptr") :]
            )
            return s.replace(
                "if (pf_buf_in_ptr<PF_ARRAY_CNT)", "if (0<=pf_buf_in_ptr<PF_ARRAY_CNT)"
            )
        if f.name in ("Prof", "ProfRep"):
            s = s.replace(
                "cpu_structs[pf_cpu].profiler_timer_irq=NULL;", "PortProfile(0);"
            )
            s = s.replace(
                "cpu_structs[pf_cpu].profiler_timer_irq=&ProfTimerInt;",
                "PortProfile(1);",
            )
            if f.name == "Prof":
                s = s.replace("pf_depth=depth;", "pf_depth=ClampI64(depth,0,31);")
                s = s.replace(
                    "    pf_jiffy_end=", "    if (!pf_array)return;\n    pf_jiffy_end="
                )
            else:
                s = s.replace("  if (!LBtr", "  PortProfile(0);\n  if (!LBtr")
                s = s.replace(
                    "if (!pf_buf_in_ptr)",
                    "if (!pf_array || pf_buf_in_ptr<=0 || pf_buf_in_ptr>PF_ARRAY_CNT)",
                )

    if f.path in ("Adam/AHash.HC", "Compiler/CHash.HC", "Adam/DolDoc/DocHighlight.HC"):
        import helpjobs

        s = helpjobs.adapt(f, s)
    if f.path == "Adam/DolDoc/DocFile.HC" and f.name == "DocWrite":
        # A canceled prompt, a failed serialization and a failed disk
        # write must all return FALSE to the calling application.
        s = s.replace(
            "  FileWrite(doc->filename.name,buf,size,0,doc->file_attr);",
            "  if(!buf)return FALSE;\n"
            "  Bool written=ToBool(FileWrite(doc->filename.name,buf,size,0,doc->file_attr));",
        ).replace("  return TRUE;", "  return written;")
    if f.path.startswith(("Apps/", "Demo/")):
        import reportjobs

        s = reportjobs.adapt(f, s)

    if f.path in (
        "Adam/ABlkDev/FileMgr.HC",
        "Adam/Opt/Utils/Merge.HC",
        "Adam/Opt/Utils/Diff.HC",
        "Adam/DolDoc/DocTerm.HC",
        "Adam/DolDoc/DocPopUp.HC",
    ):
        import fmjobs

        s = fmjobs.adapt(f, s)
    if f.path.startswith("Adam/DolDoc/"):
        import dollarjobs

        import macrojobs

        import undojobs

        s = undojobs.adapt(f, macrojobs.adapt(f, dollarjobs.adapt(f, s)))
    if f.path in ("Adam/DolDoc/DocCodeTools.HC", "Adam/Ctrls/CtrlsSlider.HC"):
        import codetools

        s = codetools.adapt(f, s)
    if f.path == "Kernel/Compress.HC":
        import arcjobs

        s = arcjobs.adapt(f, s)
    if f.path.startswith(("Kernel/BlkDev/", "Adam/ABlkDev/")):
        import redseajobs

        s = redseajobs.adapt(f, s)
    if f.path.startswith("Adam/God/"):
        import godjobs

        s = godjobs.adapt(f, s)
    if f.path == "Kernel/KTask.HC" and f.name == "Exit":
        # Retain the kernel kill flag. Unwind through the calling Wasm
        # frames before freeing the task, without saving CPU registers.
        s = (
            "{\n"
            + s[
                s.index("    LBts(&Fs->task_flags,TASKf_KILL_TASK);") : s.index(
                    "  }\n}", s.index("    TaskEndNow;")
                )
            ]
            + "}"
        )
    if f.path == "Kernel/KTask.HC" and f.name == "DeathWait":
        # A terminal slot is reused, unlike a native task address. Stop
        # waiting when the original task number no longer occupies it.
        s = s.replace(
            "  if (send_exit",
            """  if(!TaskValidate(*_task))return;
  CTask *original=*_task;
  I64 identity=original->task_num;
  if(original==Fs)throw('WaitSelf');
  if (send_exit""",
        )
        s = s.replace(
            "  while (TaskValidate(*_task))\n    Yield;",
            """  while (TaskValidate(original) && original->task_num==identity) {
    Yield;
    if (TaskValidate(original) && original->task_num==identity)PortDispatch(original);
  }""",
        )
    if f.path == "Kernel/Job.HC" and f.name == "TaskWait":
        s = s.replace(
            "      tmpc1=&task1->srv_ctrl.next_waiting;",
            """      if(!task1)task1=task;
      if(task1==Fs||!TaskValidate(task1)||PortDispatch(task1))break;
      tmpc1=&task1->srv_ctrl.next_waiting;""",
        )
        s = s[: s.index("      if (task1==Fs")] + s[s.index("      Yield;") :]
    if f.path == "Kernel/FunSeg.HC":
        # A Wasm function reference is one indivisible handle. Debug line
        # maps describe the source unit, never an interval of handles.
        if f.name == "FunSegCacheAdd":
            # Only the linked symbol range [NATIVE_ID, CB_PACKED)
            # has an identity shared by all tasks across recompilation.
            s = s.replace("  if (tmps &&", "  if (0x1000<=addr<0x2000 && tmps &&")
            s = s[: s.index("    tmpfsc->base=")] + """    tmpfsc->base=addr;
    tmpfsc->limit=addr+1;
""" + s[s.index("    i=MinI64") :]
        if f.name == "FunSegCacheFind":
            # No hardware idle PC. Check entries written in the previous
            # eight seconds rather than searching for a future timestamp.
            s = (
                s[: s.index("  if (addr==SYS_IDLE_PT)")]
                + "  if (!tmpfsc || !addr) return NULL;\n  {\n"
                + s[s.index("    timeout=") :]
            ).replace("tS+8.0", "tS-8.0")
        if f.name == "StrPrintFunSeg":
            s = s.replace("I64 offset;", "I64 offset=0;\n  U8 *local_name=NULL;")
            s = (
                s[: s.index("    if (str=FunSegCacheFind")]
                + """    if (local_name=PortLocalName(addr)) {
      str=local_name;
      is_fun=TRUE;
    } else if (str=FunSegCacheFind(addr,&offset)) {
      is_fun=TRUE;
"""
                + s[s.index("    } else  {") :]
            )
            s = s.replace("      return;", "      Free(local_name);\n      return;")
    if f.path == "Kernel/FunSeg.HC" and f.name == "FunSegFind":
        # Wasm function references are opaque IDs rather than byte addresses.
        # Resolve exact linked symbols first, then inspect guest hash records.
        s = (
            s[: s.index("  if (!ChkCodePtr")]
            + """  if (!addr){*_offset=best;return NULL;}
  if(res=PortSymbol(addr)){*_offset=0;return res;}
  """
            + s[s.index("    h=Fs->hash_table;") :].replace(
                "  }\n  *_offset=best;", "  *_offset=best;"
            )
        )
    if f.name == "HashFunSegFind" and f.path == "Kernel/FunSeg.HC":
        s = s.replace("Bool *has_lower=", "Bool has_lower=").replace(
            "0<=j<=best", "j==0"
        )
    if f.path == "Kernel/KMisc.HC" and f.name == "Snd":
        # The guest carries out note, mute, and recording logic. No timer
        # hardware is programmed. Browser audio consumes the frequency.
        s = s.replace("OutU8(0x61,InU8(0x61)&~3);", "PortTone(0);")
        s = (
            s[: s.index("      period=ClampI64")]
            + "      PortTone(Ona2Freq(ona));\n"
            + s[s.index("    }\n    if (!IsDbgMode") :]
        )
        s = s.replace("!IsDbgMode && scrncast.record", "scrncast.record")
    if f.path == "Kernel/KMisc.HC" and f.name == "Beep":
        s = re.sub(r"if \(busy\)\s*Busy\(\d+\);\s*else\s*Sleep", "Sleep", s)
    if f.path == "Adam/ASnd.HC" and f.name == "Play":
        s = s.replace("if (note<7)", "if (0<=note<7)")
    if f.path == "Adam/DolDoc/DocClipBoard.HC" and f.name == "DocCopy":
        # DocInit's data mask excludes the live storage of editable widgets.
        init = Path("T/Adam/DolDoc/DocInit.HC").read_text("latin1")
        mask = re.search(r"doldoc.type_flags_data\[0\]=([^;]+);", init)[1]
        s = s.replace(
            "!Bt(doldoc.type_flags_data,start->type_u8)",
            "start->type_u8>=64 || !((" + mask + ")&(1<<start->type_u8))",
        )
        s = s.replace("  if (start!=doc", "  if (doc2 && start && start!=doc")
        s = s.replace(
            "QueIns(doc_ne,",
            """if(!doc_ne){DocDel(doc2);doc2=NULL;break;}
    QueIns(doc_ne,""",
        )
    if f.path == "Adam/DolDoc/DocTree.HC" and f.name == "ExeDoc":
        # Use the nested compiler's ExePrint entry. Flatten text, tabs and
        # newlines as in LexGetChar. Reject binary injection and nondefault
        # compiler options before executing any statements.
        s = s[: s.index("  CCmpCtrl *cc")] + r"""
  CDocEntry *e;
  I64 len=0,n;
  U8 *source,*p;
  e=doc->head.next;
  while(e!=doc){
    if(e->type_u8==DOCT_TEXT)len+=StrLen(e->tag);
    if(e->type_u8==DOCT_TAB || e->type_u8==DOCT_NEW_LINE)len++;
    if(e->type_u8==DOCT_INS_BIN || e->type_u8==DOCT_INS_BIN_SIZE)okay=FALSE;
    e=e->next;
  }
  if(!okay || ccf_flags || len>65535 || !(source=MAlloc(len+1))){
    if(unlock_doc)DocUnlock(doc);
    throw('DocSrc');
  }
  p=source;
  e=doc->head.next;
  while(e!=doc){
    if(e->type_u8==DOCT_TEXT){
      n=StrLen(e->tag);
      MemCpy(p,e->tag,n);
      p+=n;
    }
    if(e->type_u8==DOCT_TAB)*p++='\t';
    if(e->type_u8==DOCT_NEW_LINE)*p++='\n';
    e=e->next;
  }
  *p=0;
  if(unlock_doc)DocUnlock(doc);
  res=0;
  if(len)res=ExePrint("%s",source);
  Free(source);
  return res;
}"""
    if f.path == "Adam/DolDoc/DocTree.HC" and f.name == "DocTreeExe":
        s = s.replace("    res=ExeDoc(doc2);", "    if(doc2)res=ExeDoc(doc2);")
    if f.path == "Adam/ARegistry.HC":
        s = s.replace("REGISTRY_FILENAME", '"~/Registry.HC.Z"')
        if f.name == "RegCache":
            s = s.replace(
                "    Silent(old_silent);",
                """    Silent(old_silent);
    if(!sys_registry_doc && Fs!=adam_task)throw('BadReg');""",
            )
        if f.name == "RegCnt":
            s = s.replace("  I64 res=0;", "  RegCache; I64 res=0;")
    if f.path == "Adam/InsReg.HC" and f.name == "InsReg":
        # A browser session has one writable RedSea drive. Keep the
        # original form and registry HolyC, including RegExe on success.
        s = s.replace(
            "  if (action==RR_UNREGISTER)",
            """  if(drv_let && ToUpper(drv_let)!='T')return FALSE;
  if(drv_let)drv_let='T';
  RegCache;
  if(!sys_registry_doc)return FALSE;
  if (action==RR_UNREGISTER)""",
        )
        # RegWrite returns whether the tree already existed. Separate
        # the same DocTreeWriteJoin operation from its write so a failed
        # save cannot run new settings or report successful registration.
        s = s.replace(
            'RegWrite("Adam/InsReg",',
            'DocTreeWrite(sys_registry_doc,"Adam/InsReg",FALSE,',
        )
        s = s.replace(
            "    *sys_registry_doc->filename.name=old_drv_let;",
            """
    Bool written=DrvIsWritable(*sys_registry_doc->filename.name) && DocWrite(sys_registry_doc);
    *sys_registry_doc->filename.name=old_drv_let;
    if(!written){
      CDoc *saved=DocRead(sys_registry_doc->filename.name);
      DocRst(sys_registry_doc,TRUE);
      if(saved){
        DocInsDoc(sys_registry_doc,saved);
        DocDel(saved);
      }
      return FALSE;
    }""",
        )
        # The generated text is HolyC inside a DolDoc. Quote quotes,
        # backslashes, dollars and control bytes at this boundary.
        s = s.replace(r"\"%s\"", r"\"%$$Q\"")
    if f.path == "Adam/AutoComplete/ACInit.HC" and f.name == "ACDWordsLoad":
        s = s.replace("ACD_WORD_FILENAME", '"/Adam/AutoComplete/ACWords.DATA"')
    if f.path == "Adam/WinMgr.HC" and f.name == "Refresh":
        s = s.replace("if (old_doc)\n    LBEqu", "if (cnt>1 && old_doc)\n    LBEqu")
    return s
