"""AOT guest CBlkPool/CHeapCtrl operations over live Wasm allocations."""

import re


def adapt(f, s):
    if f.path == "Adam/AMem.HC" and f.name in ("HeapCtrlWalk", "IsInHeapCtrl"):
        # The active native task controllers use their existing read-only
        # projection. This branch walks original packed, guest-owned lists.
        # Bound both walks, including loops introduced by a corrupt link.
        s = s.replace("  PUSHFD", """  I64 left;
  if (MSize(hc)<sizeof(CHeapCtrl) || hc->hc_signature!=HEAP_CTRL_SIGNATURE_VAL ||
      hc->alloced_u8s<0 || hc->alloced_u8s>sys_code_bp->alloced_u8s)return FALSE;
  PUSHFD""", 1)
        s = s.replace("while (LBts(", "if (LBts(").replace("PAUSE", "return FALSE;")
        if f.name == "IsInHeapCtrl":
            return s.replace("  m=hc->next_mem_blk;", """  left=hc->alloced_u8s>>MEM_PAG_BITS;
  m=hc->next_mem_blk;""").replace(
                "  while (m!=&hc->next_mem_blk) {", """  while (m!=&hc->next_mem_blk) {
    if (!m || --left<0 || !ChkPtr(m) || !ChkPtr(m(U8 *)+sizeof(CMemBlk)-1))break;""")
        s = s[:s.index("  #if _CFG_HEAP_DBG")] + s[s.index("#endif")+6:]
        return s.replace("  for (i=0;", """  left=hc->alloced_u8s/sizeof(CMemUnused)+1;
  for (i=0;""").replace("if (!IsInHeapCtrl(uum,hc,FALSE))",
            "if (!--left || !IsInHeapCtrl(uum,hc,FALSE) || !ChkPtr(uum(U8 *)+sizeof(CMemUnused)-1))")
    if f.path == "Kernel/MultiProc.HC" and f.name == "CPUStructInit":
        # Keep the original self pointer, accounting fields and dying-task
        # sentinel. MPAPICInit allocates the Wasm continuation stack
        # on its owning Seth task when the real queue first starts.
        s = s[:s.index("  if (Bt(&sys_run_level")] + s[s.index("  c->seth_task="):]
        return s.replace("  MemSet(c,", """  if(!c)return NULL;
  if(num){
    if(num!=1 || c!=&cpu_structs[1] || mp_cnt!=1 || Gs->num ||
       c->next_dying || !TaskValidate(seth_task))return NULL;
  } else if((c==cpu_structs && c->next_dying) ||
      (c!=cpu_structs && MSize(c)<sizeof(CCPU)))return NULL;
  MemSet(c,""")
    if f.path == "Kernel/KTask.HC" and f.name == "TaskDel":
        # Static browser task slots have their own teardown. A guest
        # CTask can own one or two dynamically allocated controllers.
        return s.replace("  HeapCtrlDel(task->code_heap);", """  if (MSize(task)<sizeof(CTask)) {SysBadFree(task);return;}
  HeapCtrlDel(task->code_heap);""")
    if f.path == "Kernel/KTask.HC" and f.name == "TaskKillDying":
        # TaskDel may throw on malformed user data. Do not leave the
        # queue locked across that call on the single guest thread.
        return s.replace("while (LBts(", "if (LBts(").replace(
            "      PAUSE", "      return;").replace(
            "      TaskDel(task);", """      LBtr(&Gs->cpu_flags,CPUf_DYING_TASK_QUE);
      TaskDel(task);
      if (LBts(&Gs->cpu_flags,CPUf_DYING_TASK_QUE))return;""")
    if f.path not in ("Kernel/Mem/BlkPool.HC", "Kernel/Mem/HeapCtrl.HC",
                      "Kernel/Mem/MemPag.HC"):
        return s
    # These operations cannot yield while mutating guest lists. A locked
    # pool is a caller error, not something to busy-wait on in the page.
    s = re.sub(r"while \(LBts\(([^\n]+)\)\)\n\s+PAUSE",
               r"if (LBts(\1))throw('PoolBusy');", s)
    if f.name == "BlkPoolsInit":
        # There is one shared code/data pool. Retain the ISO usable-range
        # walk, clipping and first-block initialization. The read-only
        # CMemRange ring describes real Wasm offsets, including non-heap
        # ranges. The arena is owned by this call only while opening it.
        walk = s[s.index("    while (m20->type)"):s.index("	    sys_data_bp=lo;")]
        return ("""{
  I64 total,lo,hi,code_heap_limit=mem_heap_base;
  CMemRange *m20=port_mem_head.next;
  Bool first=TRUE;
  if (!MSize(mem_heap_base))return;
  total=BIOSTotalMem;
  if (total!=MSize(mem_heap_base))return;
""" + walk.replace("while (m20->type)", "while (m20!=&port_mem_head)")
           .replace("m20->len", "m20->size")
           .replace("if (first) {", "if (first && lo==code_heap_limit && hi-lo==total) {") +
                """	    first=FALSE;
	  }
	}
      }
      m20=m20->next;
    }
  if (first)return;
""" + s[s.index("  LBts(&sys_run_level,RLf_FULL_HEAPS);"):])
    if f.name == "BlkPoolInit":
        # Require a live base allocation, enough space for the aligned
        # first block, and a full page left for its CMemBlk.
        return s.replace("  MemSet(bp,", """  if (pags<1 || pags>(MSize(bp)>>MEM_PAG_BITS) ||
      (pags<<MEM_PAG_BITS)<sizeof(CBlkPool)+MEM_PAG_SIZE+
       ((-bp(I64)-sizeof(CBlkPool))&(MEM_PAG_SIZE-1))) {
    SysBadMAlloc(bp);return;
  }
  MemSet(bp,""")
    if f.name == "BlkPoolAdd":
        return s.replace("  if (sys_mem_init_flag)", """  CMemBlk *scan;
  I64 cap=MSize(bp),len=pags<<MEM_PAG_BITS,left;
  if(cap<sizeof(CBlkPool) || pags<1 || pags>((mem_heap_limit(I64)-mem_heap_base(I64)+1)>>MEM_PAG_BITS)
     || (m(I64)&(MEM_PAG_SIZE-1)) ||
       !(m(U8 *)>=bp(U8 *)+sizeof(CBlkPool) && m(U8 *)+len<=bp(U8 *)+cap ||
         m!=bp && MSize(m)>=len)) {
    SysBadMAlloc(m);return;
  }
  if(Bt(&bp->locked_flags,BPlf_LOCKED))throw('PoolBusy');
  left=bp->alloced_u8s>>MEM_PAG_BITS;
  scan=bp->mem_free_lst;
  while(scan) {
    if (--left<0 || (m(U8 *)<scan(U8 *)+(scan->pags<<MEM_PAG_BITS) &&
      scan(U8 *)<m(U8 *)+len)) {SysBadMAlloc(m);return;}
    scan=scan->next;
  }
  if (sys_mem_init_flag)""")
    if f.name == "MemPagAlloc":
        # The world record for sys_code_bp contains counters only. Obtain
        # default pages through the checked native V5.03 allocator, owned
        # by Adam so they survive the requesting task. User-created pools
        # retain the original first-fit, page splitting and two hash tables.
        rounding = s[s.index("    pags-=MEM_EXTRA_HASH2_PAGS;"):
                     s.index("    if (res=bp->free_pag_hash2[i])")]
        s = s.replace("  if (!bp) bp=sys_code_bp;", """  if (pags<1 || pags>(sys_code_bp->alloced_u8s>>MEM_PAG_BITS))return NULL;
  if (!bp) bp=sys_code_bp;
  if (bp==sys_code_bp) {
    if (pags>=MEM_FREE_PAG_HASH_SIZE) {
""" + rounding + """
    }
    res=MAllocAligned(pags<<MEM_PAG_BITS,MEM_PAG_SIZE,adam_task);
    if (!res)return NULL;
    res->pags=pags;
    goto mark_used;
  }
  if(MSize(bp)<sizeof(CBlkPool))return NULL;""")
        return s.replace("at_done2:", """mark_used:
  res->next=NULL;
  res->last=bp;
  res->mb_signature=MBS_USED_SIGNATURE_VAL;
  if(bp==sys_code_bp)return res;
at_done2:""")
    if f.name == "MemPagFree":
        return s.replace("    if (!bp) bp=sys_code_bp;", """    if (!bp) bp=sys_code_bp;
    if ((bp!=sys_code_bp && MSize(bp)<sizeof(CBlkPool)) ||
        (bp==sys_code_bp && MSize(m)<sizeof(CMemBlk)) ||
        m->mb_signature!=MBS_USED_SIGNATURE_VAL || m->last!=bp ||
        !m->pags || m->pags>(bp->used_u8s>>MEM_PAG_BITS) ||
        (bp==sys_code_bp && MSize(m)!=m->pags<<MEM_PAG_BITS)) {
      SysBadFree(m);return;
    }
    if (bp==sys_code_bp) {
      m->mb_signature=MBS_UNUSED_SIGNATURE_VAL;
      Free(m);return;
    }""")
    if f.name == "HeapCtrlInit":
        return s.replace("  if (!hc)", """  if (!bp || (bp!=sys_code_bp && MSize(bp)<sizeof(CBlkPool)) ||
    (hc && MSize(hc)<sizeof(CHeapCtrl)))return NULL;
  if (!hc)""").replace("  hc->hc_signature=", """  if (!hc)return NULL;
  hc->hc_signature=""")
    if f.name == "MemPagTaskAlloc":
        return s.replace("  if (res=MemPagAlloc", """  if (MSize(hc)<sizeof(CHeapCtrl) || hc->hc_signature!=HEAP_CTRL_SIGNATURE_VAL)
    return NULL;
  if (res=MemPagAlloc""")
    if f.name == "MemPagTaskFree":
        # Validate membership before removing a user-supplied block. Restore
        # the owning pool marker after unlinking it from the task's ring.
        return s.replace("  if (m) {", """  CMemBlk *member;
  I64 left;
  if (m) {
    if (MSize(hc)<sizeof(CHeapCtrl) || hc->hc_signature!=HEAP_CTRL_SIGNATURE_VAL) {
      SysBadFree(m);return;
    }
    if (Bt(&hc->bp->locked_flags,BPlf_LOCKED))throw('PoolBusy');
    member=hc->next_mem_blk;
    left=hc->alloced_u8s>>MEM_PAG_BITS;
    while(member!=m && member!=&hc->next_mem_blk && left-->0)
      member=member->next;
    if(member!=m || m==&hc->next_mem_blk || !m->pags ||
       m->pags>(hc->alloced_u8s>>MEM_PAG_BITS)){SysBadFree(m);return;}""").replace(
            "      QueRem(m);", "      QueRem(m);\n      m->last=hc->bp;")
    if f.name == "HeapCtrlDel":
        return s.replace("  if (hc) {", """  if (hc) {
    if (MSize(hc)<sizeof(CHeapCtrl) || hc->hc_signature!=HEAP_CTRL_SIGNATURE_VAL) {
      SysBadFree(hc);return;
    }
    if (Bt(&hc->bp->locked_flags,BPlf_LOCKED))throw('PoolBusy');""")
    return s


def mounted(raw, items, source_body):
    edited = raw
    routines = [f for f in items if f.path == "Kernel/Mem/BlkPool.HC"]
    assert len(routines) == 3
    for f in routines:
        # Use the same ownership, capacity and lock checks as linked calls.
        # Keep the next declaration at its original line in diagnostics.
        body = source_body(f)
        guard = "MSize(mem_heap_base)" if f.name=="BlkPoolsInit" else "SysBadMAlloc"
        assert guard in body and edited.count(f.body) == 1
        body = " ".join(re.sub(r"//[^\n]*", "", body).split())
        edited = edited.replace(f.body, body + "\n" * f.body.count("\n"))
    assert raw.count("\n") == edited.count("\n") and "PoolBusy" in edited
    return edited
