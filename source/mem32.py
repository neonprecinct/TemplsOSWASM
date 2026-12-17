"""Specialize the V5.03 Mem32Dev queue for a Wasm buffer region."""

def adapt(f,s):
    if f.name == "Mem32DevInit":
        # Keep the kernel queue and initial unused descriptor. No E820 map,
        # address literals or physical exclusions apply to this private pool.
        return ("{\n  CMemRange *tmpmr;\n  if(dev.mem32_head.next)return;\n"
                + s[s.index("  tmpmr=AMAlloc"):s.index("  tmpmr->type")]
                + "  if(!tmpmr)return;\n  QueInit(&dev.mem32_head);\n"
                + s[s.index("  tmpmr->type"):s.index("//Maybe")]
                + "  tmpmr->base=PortMem32(0,0);\n  tmpmr->size=PortMem32(1,0);\n"
                + s[s.index("  QueIns("):s.index("  if (m20->type)")] + "}")
    if f.name == "Mem32DevIns":
        return (s.replace("  while (tmpmr1", "  if(!PortMem32(3,tmpmr))return FALSE;\n  while (tmpmr1")
                 .replace("tmpmr2->type=", "if(!tmpmr2)return FALSE;\n\ttmpmr2->type="))
    # A busy semaphore cannot be spun on synchronously in a browser callback.
    lock = "while (LBts(&sys_semas[SEMA_DEV_MEM],0))\n    Yield;"
    if f.name == "Mem32DevAlloc":
        return ("{\n"+s[s.index("  U8 *base,"):].replace(lock, """
  if(size<=0 || size>PortMem32(1,0) || alignment<=0 || alignment>65536 ||
     (alignment&(alignment-1)) || !PortMem32(2,0))return NULL;
  if(LBts(&sys_semas[SEMA_DEV_MEM],0))return NULL;""")
                .replace("      tmpmr->type=MRT_DEV;", """
      if(!tmpmr){LBtr(&sys_semas[SEMA_DEV_MEM],0);return NULL;}
      tmpmr->type=MRT_DEV;"""))
    if f.name == "Mem32DevFree":
        # Return adjacent unused fragments to a single contiguous range.
        return (s.replace("CMemRange *tmpmr;", "CMemRange *tmpmr,*adj;")
                .replace("if (!base)", "if (!base || !PortMem32(2,0))")
                .replace(lock,"if(LBts(&sys_semas[SEMA_DEV_MEM],0))return;")
                .replace("if (tmpmr->base==base)", "if (tmpmr->base==base && tmpmr->type==MRT_DEV)")
                .replace("      break;", """
      adj=tmpmr->last;
      if(adj!=&dev.mem32_head && !adj->type){
        adj->size+=tmpmr->size;
        QueRem(tmpmr);
        Free(tmpmr);
        tmpmr=adj;
      }
      adj=tmpmr->next;
      if(adj!=&dev.mem32_head && !adj->type){
        tmpmr->size+=adj->size;
        QueRem(adj);
        Free(adj);
      }
      break;"""))
    return s
