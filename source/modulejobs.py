"""V5.03 KLoad for compiled Wasm files on the guest drives."""


def selected(f):
    return f.path == "Kernel/KLoad.HC" and f.name in ("Load", "LoadPass2", "LoadPass1", "LoadKernel","LoadOneImport","SysSymImportsResolve")


def adapt(f, s):
    if not selected(f):
        return s
    import dataimports
    if f.name=="LoadOneImport":
        return dataimports.load(s)
    if f.name=="SysSymImportsResolve":
        return dataimports.resolve(s)
    if f.name == "LoadKernel":
        # A packed module descriptor replaces the physical boot header.
        s = s.replace("  HashGenericAdd(", """  U8 *exports=PortBootExport;
  if(!exports)return;
  CBinFile *bfh=CAlloc(sizeof(CBinFile));
  if(!bfh)return;
  bfh->bin_signature=0x6D736100;
  bfh->file_size=PortBodySize;
  // CHash.HC subtracts sizeof(CBinFile) to find the module metadata.
  // The descriptor is the entire allocation. No payload follows it.
  mem_boot_base=bfh(U8 *)+sizeof(CBinFile);
  HashGenericAdd(""")
        return s.replace("mem_boot_base-sizeof(CBinFile)", "bfh").replace(
            "sys_boot_patch_table_base,mem_boot_base", "exports,NULL"
        )
    if f.name == "LoadPass1":
        # The Wasm linker provides the original length-delimited-by-NUL
        # export names and logical IDs. Use a typed CHashFun for each so
        # Help, type queries and indirect calls share the same symbol.
        a = s.index("  while (etype=")
        b = s.index("      case IET_REL32_EXPORT:")
        c = s.index("      case IET_IMM32_EXPORT:")
        d = s.index("      case IET_REL64_EXPORT:")
        e = s.index("HashAdd(tmpex,Fs->hash_table);")
        return (
            s[:a] + """  if (!src || src!=PortBootExport || module_base)return;
""" + s[a:b] + s[c:d] + """        tmpex=PortBootExport(i,st_ptr);
        if(!tmpex)return;
        """ + s[e:s.index("\n",e)] + """
        break;
      default: return;
    }
  }
}"""
        )
    if f.name == "LoadPass2":
        # The browser backend has a single entry f for top-level statements.
        # No PC code heap relocations or physical patch addresses exist.
        i = s.index("  while (etype=")
        j = s.index("      case IET_ABS_ADDR:")
        return (
            s[:i]
            + """  if(!src || !module_base || *src!=IET_MAIN || src[1] || src[2] ||
     src[3] || src[4] || src[5] || src[6])return;
"""
            + s[i:j]
            + """    }
  }
}"""
        )
    # Keep the V5.03 extension, failure paths, absolute symbol name and
    # LDF_JUST_LOAD. The in-memory header points to a checked Wasm handle.
    a = s.index("  //See ")
    b = s.index("  absname=FileNameAbs(")
    s = (
        s[:a]
        + """  if(bfh_addr!=INVALID_PTR || !(module_base=PortProject(1,bfh,size))){
    Free(bfh);
    Free(fbuf);
    throw('BinModul');
  }
  Free(bfh);
  bfh_addr=CAlloc(sizeof(CBinFile)+7);
  if(!bfh_addr){Free(fbuf);Free(module_base);return NULL;}
  bfh_addr->bin_signature=0x6D736100;
  bfh_addr->file_size=size;
  bfh_addr->org=module_base;
  bfh_addr->patch_table_offset=sizeof(CBinFile);
  bfh_addr(U8 *)[sizeof(CBinFile)]=IET_MAIN;
"""
        + s[b:]
    )
    s = s.replace(
        "    HashGenericAdd(fbuf+2,HTT_MODULE|HTF_PUBLIC,bfh_addr);",
        "    sym=HashGenericAdd(fbuf+2,HTT_MODULE|HTF_PUBLIC,bfh_addr,size);",
    )
    s = s.replace("  CBinFile *bfh;", "  CBinFile *bfh; CHashGeneric *sym=NULL;")
    s = s.replace('"BIN.Z"', '"WASM"')
    a = s.index("  LoadPass1(")
    b = s.index("  if (!(ld_flags", a)
    return s[:a] + """  if(!sym || !PortProject(2,module_base,size,bfh_addr,sym)){
    if(sym)HashRemDel(sym,Fs->hash_table);
    Free(module_base);Free(absname);Free(fbuf);Free(bfh_addr);
    return NULL;
  }
""" + s[b:]
