"""MemPhysical.HC for the browser. One 'pages1Gig' unit in the original
ABI now means one 64 KiB Wasm page. The shared view has no cache policy.
"""

def adapt(f,s):
    lock = "while (LBts(&sys_semas[SEMA_DEV_MEM],0))\n    Yield;"
    if f.name == "Mem64DevAlloc":
        # Retain the downward page loop. The cursor is an integer offset
        # until the host validates and publishes the complete allocation.
        return ("{\n  if(!PortMem64(1,_pages1Gig,0,0))return NULL;\n"
                + s[s.index("  U8 *a;"):s.index("    do {")]
                    .replace("*pte;", "count=i,cursor=dev.mem64_ptr;")
                    .replace(lock,"if(LBts(&sys_semas[SEMA_DEV_MEM],0))return NULL;")
                    .replace("a=dev.mem64_ptr-=1<<30;", "cursor-=mem_page_size;")
                + "  }\n  a=PortMem64(2,cursor,count,0);\n"
                + s[s.index("  LBtr("):].replace("return dev.mem64_ptr;", "return a;"))
    if f.name == "Mem64DevFree":
        return (s.replace(lock,"if(LBts(&sys_semas[SEMA_DEV_MEM],0))return;")
                .replace("    dev.mem64_ptr+=pages1Gig*1<<30;", """  {
    I64 cursor=dev.mem64_ptr;
    cursor+=pages1Gig*mem_page_size;
    PortMem64(3,base,pages1Gig,cursor);
  }"""))
    if f.name == "UncachedAliasAlloc":
        # The four-page region is the beginning of the shared Mem32 pool.
        # Its actual bytes already have one coherent Wasm address.
        return (s[:s.index("  do {")].replace(",*pte;", ";")
                .replace("  a=dev.uncached_alias=", "  if(dev.uncached_alias)return;\n  a=")
                + "  if(a)PortMem64(4,a,i,0);\n}")
    return s
