"""Lower the single-pool V5.03 diagnostics for the page allocator."""


def helpers(fn, save):
    inside = fn("Adam/AMem", "IsInHeapCtrl")
    inside = (
        "static Bool heapContains(U8 *a,CHeapCtrl *hc){\n  if(!hc)return FALSE; CMemBlk *m;\n"
        + inside[inside.index("  m=hc->next_mem_blk;") :]
    )
    inside = inside.replace("hc->next_mem_blk", "hc->ring.next").replace(
        "&hc->ring.next", "&hc->ring"
    )
    inside = inside.replace(
        "a>=m && a<m(U8 *)+m->pags<<MEM_PAG_BITS",
        "(U32)a>=(U32)m && (U32)a-(U32)m<(m->pags<<MEM_PAG_BITS)",
    )
    inside = (
        inside[: inside.index("      if (lock)")]
        + "      return TRUE;\n"
        + inside[
            inside.index("    }\n    m=m->next;") : inside.index(
                "  if (lock)", inside.index("    m=m->next;")
            )
        ]
        + "  return FALSE;\n}"
    )
    walk = fn("Adam/AMem", "HeapCtrlWalk")
    walk = (
        "static Bool heapIntegrity(CHeapCtrl *hc){\n  if(!hc||hc->hc_signature!=HEAP_CTRL_SIGNATURE_VAL)return FALSE;\n  I64 i,left=hc->alloced_u8s/sizeof(CMemUnused)+1; CMemUnused *uum;\n"
        + walk[walk.index("  for (i=0;") : walk.index("  #if _CFG_HEAP_DBG")]
    )
    walk = (
        walk.replace(
            "!IsInHeapCtrl(uum,hc,FALSE)", "!--left || !heapContains((U8*)uum,hc)"
        ).replace("i<MEM_HEAP_HASH_SIZE>>3", "i<(MEM_HEAP_HASH_SIZE>>3)")
        + "  return TRUE;\nhc_false:\n  return FALSE;\n}"
    )
    save("heapwalk", inside + "\n" + walk + "\n")


def adapt(f, s):
    if f.path=="Kernel/Mem/PageTables.HC" and f.name=="MemPageTable":
        # V5.03 chooses a page-number shift and returns a pointer to
        # access flags. Use memory.size's 16-bit shift and look up the
        # addressed object, since different objects may share one page.
        # No guest mapping table or physical frame numbers exist.
        assert "MEM_PML3" in s and "MEM_PML2" in s
        return """{
  if ((a(U64)>>16)>=(mem_mapped_space(U64)>>16)) return PortPointer(NULL,2);
  return PortPointer(a,2);
}"""
    if f.path==LOG_UNIT:
        return lower_log(f)
    if f.path == "Kernel/Mem/MemPhysical.HC" and f.name in (
            "Mem64DevAlloc", "Mem64DevFree", "UncachedAliasAlloc"):
        import mem64
        return mem64.adapt(f,s)
    if f.path == "Kernel/Mem/MemPhysical.HC" and f.name.startswith("Mem32Dev"):
        import mem32
        return mem32.adapt(f,s)
    # The browser exposes a read-only CMemRange list. It uses Wasm byte
    # offsets and extends to memory.size, with no physical address aliases.
    if f.path == "Kernel/Mem/MemPhysical.HC" and f.name == "BIOSTotalMem":
        loop = s[s.index("  r20=0;"):s.index("  return MaxI64")]
        return ("{\n  I64 r20;CMemRange *m20=port_mem_head.next;\n"
                + loop.replace("m20->type)", "m20!=&port_mem_head)")
                      .replace("m20->len", "m20->size")
                      .replace("m20++;", "m20=m20->next;")
                + "  return r20;\n}")
    if f.path == "Kernel/PCIBIOS.HC":
        import pcidata
        return pcidata.inventory_query(f, s)
    if f.path == "Adam/DevInfo.HC" and f.name in ("PCIRep", "PCILookUpDevs"):
        import pcidata
        return pcidata.adapt(f, s)
    if f.path == "Adam/DevInfo.HC" and f.name == "MemBIOSRep":
        loop = s[s.index("  tmpmr=dev.mem32_head.next;"):s.index("  LBtr(")]
        return (r"""{
  CMemRange *tmpmr;
  I64 total=BIOSTotalMem,used=sys_code_bp->used_u8s;
  "WebAssembly linear memory (01 page pool, 03 other module storage)\n";
""" + loop.replace("dev.mem32_head", "port_mem_head") + r"""
  "WebAssembly page pool (bytes)\n";
  "Total 0x%X   Used 0x%X   Free 0x%X\n",total,used,total-used;
}""")
    if f.path == "Adam/DevInfo.HC" and f.name == "MemPageRep":
        # V5.03 prints the total then the heap span around its CPU page
        # table report. Show the two real page granularities in its place.
        return (s[:s.index("  if (Bt(")].replace("\x1f", " ").replace("\t", " ")
                + r"""  "%d-byte Wasm pages\n",mem_page_size;
  "Wasm pages:%d   Pool pages:%d of %d bytes\n",
    mem_mapped_space(I64)/mem_page_size,BIOSTotalMem/MEM_PAG_SIZE,MEM_PAG_SIZE;
""" + s[s.index('  "HEAP_BASE'):].replace("\x1f", " "))
    if f.path.startswith("Kernel/Mem/") or f.name in (
        "CPUStructInit", "TaskDel", "TaskKillDying", "IsInHeapCtrl", "HeapCtrlWalk"
    ):
        import guestpools
        return guestpools.adapt(f, s)
    if f.path == "Adam/AMem.HC" and f.name == "HeapRep":
        return (
            s[: s.index("  PUSHFD")]
            + s[s.index("  for (i=0;") : s.index("    cnt=0;")]
            + """    cnt=PortHeapFree(task->code_heap,i);
    if(task->data_heap!=task->code_heap)cnt+=PortHeapFree(task->data_heap,i);
"""
            + s[
                s.index("    if (cnt)") : s.index(
                    "  uum=task->code_heap->malloc_free_lst;"
                )
            ]
            + """  cnt=PortHeapFree(task->code_heap,-1);
  if(cnt)"%X, ",cnt;
  '\\n';
  return TRUE;
}"""
        )
    if f.path != "Adam/Opt/Utils/MemRep.HC":
        return s
    if f.name in ("PenBrushesSize", "ScrnZoomTablesSize"):
        from layouts import extract_layouts
        constants = extract_layouts()[1]
        for key in ("GR_PEN_BRUSHES_NUM", "GR_SCRN_ZOOM_MAX"):
            s = s.replace(key, str(constants[key]))
        return s
    if f.name == "MemRepTask":
        # No hardware stack or FPU save area. Report only the guest
        # storage whose size can be queried in the live task ring.
        return (
            s[: s.index("  if (task==Fs)")]
            + s[s.index('  "$$BLACK$$%-27t') : s.index("  i=UnusedStk(task);")]
            + s[
                s.index("  cc=task->next_cc;") : s.index("  if (task==sys_winmgr_task)")
            ]
            + s[s.index("  if (task==sys_winmgr_task)") : s.index('    "scrncast.dc')]
            + "  }\n"
            + s[s.rindex('  "$$ID,-2$$";') :]
        ).replace(
            "  cc=task->next_cc;",
            "  if(!task->next_cc||!task->next_ode)return TRUE;\n  cc=task->next_cc;",
        )
    if f.name == "MemRep":
        return (
            s[: s.index("  CCPU *c;")]
            + s[s.index("  if (sys_data_bp) {") : s.index("  for (i=0;i<mp_cnt;")]
            + "  task=sys_winmgr_task;\n"
            + s[
                s.index("    do {", s.index("  for (i=0;i<mp_cnt;")) : s.index(
                    "    MemRepTask(c->idle_task,TRUE);"
                )
            ].replace("c->seth_task", "sys_winmgr_task")
            + "}\n"
        )
    return s


LOG_UNIT="Adam/Opt/Utils/HeapLog.HC"


def trace(fn, save, unlocked):
    """Resolve the allocator's hooks to original prelinked procedure IDs."""
    from pathlib import Path
    from survey import scan
    from layouts import extract_layouts
    raw=Path("T",LOG_UNIT).read_text("latin1")
    constants=[line for line in raw.splitlines() if line.startswith("#define HL_")]
    layouts=extract_layouts()[0]
    constants.extend(f"#define LOG_SIZE_{key} {layouts[key]['size']}"
                     for key in ("CHeapLog","CHeapLogHash"))
    rows=[f for f in scan() if f.kind=="HolyC"]
    symbols=[f"#define LOG_{f.name} (NATIVE_ID+{i})"
             for i,f in enumerate(rows) if f.path==LOG_UNIT]
    assert len(symbols)==5
    save("heaptraceconst","\n".join(constants)+"\n")
    save("heaptrace","\n".join(symbols)+"\n")


def lower_log(f):
    # Only the allocator and the three public entry points can enable
    # access to the private log heap. No worker can run during a hook.
    import re
    s=re.sub(r'(?m)^\s*(?:PUSHFD|CLI|POPFD)\s*$','',f.body)
    s=re.sub(r'while \(LBts\(&sys_semas\[SEMA_HEAPLOG_LOCK\],0\)\)\s+PAUSE','',s)
    s=s.replace("LBtr(&sys_semas[SEMA_HEAPLOG_LOCK],0);","")
    assert not re.search(r"\b(?:CLI|PUSHFD|POPFD|PAUSE)\b",s)
    head="CHeapLogHash *heaplog_head=PortHeapLog(0,0);"
    s=s.replace("{","{"+head,1)
    s=s.replace("MAlloc(sizeof(CHeapLog),heaplog_hc)","PortHeapLog(2,sizeof(CHeapLog))")
    s=s.replace("MAlloc(sizeof(CHeapLogHash)*HL_HASH_SIZE,heaplog_hc)",
                "PortHeapLog(2,sizeof(CHeapLogHash)*HL_HASH_SIZE)")
    if f.name in ("HeapLogMAlloc","HeapLogFree"):
        return (s.replace("MHeapCtrl(addr)==heaplog_hc_watched",
                          "heaplog_head && addr && MHeapCtrl(addr)==PortHeapLog(1,0)")
                 .replace("    tmphl->addr=addr;", "    if(!tmphl)return; tmphl->addr=addr;")
                 .replace("Caller(i+2)", "PortHeapLog(3,i)"))
    if f.name=="HeapLog":
        # The current heap can belong to a program, a task or a worker.
        s=s.replace("Bt(&sys_semas[SEMA_HEAPLOG_ACTIVE],0)","heaplog_head")
        a=s.index("      if (!task)")
        b=s.index("      heaplog_head=",a)
        s=s[:a]+"""      CHeapCtrl *watched;
      if(!task) watched=PortHeapLog(5,0);
      else if(TaskValidate(task)) watched=task->data_heap;
      else watched=task;
      if(!PortHeapLog(4,watched))return FALSE;
"""+s[b:]
        s=s.replace("      for (i=0;", "      if(!heaplog_head){PortHeapLog(6,0);return FALSE;}\n      for (i=0;")
        s=s.replace("LBts(&sys_semas[SEMA_HEAPLOG_ACTIVE],0);","PortHeapLog(7,heaplog_head);")
        s=s.replace("!LBtr(&sys_semas[SEMA_HEAPLOG_ACTIVE],0)","!heaplog_head")
        return s[:s.index("      HeapCtrlDel(")]+"      PortHeapLog(6,0);\n"+s[s.index("      return TRUE;",s.index("      HeapCtrlDel(")):]
    assert f.name in ("HeapLogAddrRep","HeapLogSizeRep")
    s=s.replace("!LBtr(&sys_semas[SEMA_HEAPLOG_ACTIVE],0)","!heaplog_head")
    s=s.replace("LBts(&sys_semas[SEMA_HEAPLOG_ACTIVE],0);",
                'if(PortHeapLog(9,0))"HeapLog ran out of memory. Incomplete report.\\n";')
    s=s.replace("HeapLog(OFF);","PortHeapLog(6,0);")
    s=s.replace('  "$$WW,0$$";','')
    s=s.replace('$$PURPLE$$%08X$$FG$$\x1f%08X','%08X %08X')
    s=s.replace('$$LTRED$$Total:%08X$$FG$$','Total:%08X')
    for item in ("hl.","tmphls->"):
        s=s.replace('"\x1f%P",'+item+'caller[j];',"PortHeapLog(8,"+item+"caller[j]);")
    s=s.replace("      '\\n';",'      "\\n";')
    if f.name=="HeapLogSizeRep":
        s=s.replace("  for (i=0;", "  if(!size_head){\"HeapLog ran out of memory.\\n\";return;}\n  for (i=0;",1)
        s=s.replace("      MemCpy(tmphls,&hla", "      if(!tmphls)goto hl_found; MemCpy(tmphls,&hla")
    return s
