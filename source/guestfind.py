"""Guest ABI for the V5.03 file-list API, using the mounted RedSea walker."""


def generate_guestfind():
    import json

    base = "Kernel/BlkDev/"
    hh = Path("T/Kernel/KernelA.HH").read_text("latin1")
    declarations = []
    for line in hh.replace("\\\n", " ").splitlines():
        if re.match(
            r"^#define (?:FUF_(?!JUST_FILES|JUST_DIRS)|FUG_FILE|FILEMASK_)", line
        ):
            declarations.append(line.split("//")[0].rstrip())
        if re.match(r"^#define SC_(HOME|END|CURSOR_(UP|DOWN|LEFT|RIGHT)|PAGE_(UP|DOWN))\s", line):
            declarations.append(line.replace("SC_", "FMP_SC_", 1))
        if re.match(r"^#define SCf_SHIFT\s", line):
            declarations.append(line.replace("SCf_", "FMP_SCf_", 1))
    names = {}

    def source(unit, name):
        names.setdefault(base + unit, []).append(name)
        return fn(base + unit, name)

    def local(s):
        s = s.replace("CDirEntry", "GfEntry").replace("CDIR_FILENAME_LEN", "38")
        return "static " + s

    out = []
    for name in [
        "DirEntryDel",
        "DirEntryDel2",
        "DirTreeDel",
        "DirTreeDel2",
        "DirEntryCompareName",
        "DirEntryCompareClus",
        "DirFilesFlatten",
    ]:
        s = local(source("DskDirA", name))
        s = s.replace("Free(tmpde);", "Free((U8*)tmpde);").replace(
            "U8 buf1", "char buf1"
        )
        s = re.sub(r"StrCmp\((buf\d),(buf\d)\)", r"StrCmp((U8*)\1,(U8*)\2)", s)
        s = s.replace("return e1->clus-e2->clus;", "return (U64)e1->clus-e2->clus;")
        s = s.replace("GfEntry *DirFilesFlatten(", "GfEntry **DirFilesFlatten(")
        s = s.replace(
            "_res=*_res=tmpde;",
            "*_res=tmpde;_res=&tmpde->next;\n        if(fuf_flags&FUF_JUST_FILES)tmpde->parent=NULL;",
        )
        out.append(s)
    # Reuse the Wasm lowering of the ISO linked-list sorting code for packed
    # guest nodes. Retain both source sort keys instead of the UI name default.
    source("DskDirA", "DirFilesSort")
    docs = Path("docsdir.inc").read_text("latin1")
    s = docs[
        docs.index("static I64 ddLinkedLstCnt") : docs.index(
            "static Bool FilesFindMatch"
        )
    ]
    s = (
        s.replace("DdFile", "GfEntry")
        .replace("ddQuickSort", "gfQuickSort")
        .replace("ddSwap", "gfSwap")
        .replace("ddLinkedLstCnt", "gfLinkedLstCnt")
    )
    # Limit quicksort call depth on adversarial guest-supplied lists. A pivot
    # sequence that degenerates switches to an in-place insertion pass.
    s = s.replace("GfEntry *e2))", "GfEntry *e2),int depth)").replace(
        "left =base;",
        """if(depth>=48){
      for(i=1;i<num;i++){
        GfEntry *p=base[i];I64 k=i;
        while(k&&fp_compare(base[k-1],p)>0){base[k]=base[k-1];k--;}
        base[k]=p;
      }
      return;
    }
    left =base;""",
    )
    s = s.replace(",fp_compare);", ",fp_compare,depth+1);").replace(
        "cnt,&DirEntryCompareName);", "cnt,&DirEntryCompareName,0);"
    )
    s = s.replace(
        "&DirEntryCompareName", "key==1?&DirEntryCompareClus:&DirEntryCompareName"
    )
    out.append(s)
    m = source("DskStrA", "FilesFindMatch")
    filters = m[m.index("if (Bt(&fuf_flags,FUf_JUST_TXT)") : m.index("res=TRUE;")]
    filters = re.sub(r"Bt\(&fuf_flags,FUf_(\w+)\)", r"(fuf_flags&FUF_\1)", filters)
    filters = re.sub(
        r"FilesFindMatch\(_test_name,(FILEMASK_\w+)\)",
        r"baseFindMatch(_test_name,\1,0)",
        filters,
    )
    filters = filters.replace("res=FALSE;\n\t    break;", "return FALSE;")
    out.append("""static Bool gfMatch(char*_test_name,char*mask,I64 fuf_flags){
    if(!baseFindMatch(_test_name,mask,0))return FALSE;
    """ + filters + "return TRUE;\n}")
    s = source("FileSysRedSea", "RedSeaFilesFind")
    s = s[
        s.index("if (Bt(&fuf_flags,FUf_RECURSE)") : s.index(
            "\n      }\n      ptr(U8 *)+=CDIR_SIZE;"
        )
    ]
    s = (
        s[: s.index("tmpde->full_name=DirNameAbs")]
        + """tmpde->sub=gfRedSeaFilesFind(files_find_mask,fuf_flags,(char*)tmpde->full_name+2,tmpde,depth+1);
        } else {
          """
        + s[s.index("if ((tmpde->attr&RS_ATTR_DIR") :]
    )
    s = re.sub(r"Bt\(&fuf_flags,FUf_(\w+)\)", r"(fuf_flags&FUF_\1)", s)
    s = s.replace("FilesFindMatch(tmpde->full_name", "gfMatch((char*)tmpde->full_name")
    # Keep M: on descendant paths. T: directory contexts are internal.
    local_select = s.replace("(char*)tmpde->full_name+2",
                             "(char*)tmpde->full_name+(*tmpde->full_name=='T'?2:0)")
    out.append(
        """static void gfSelectEntry(GfEntry **head,GfEntry*tmpde,char*files_find_mask,I64 fuf_flags,int depth){
    GfEntry *res=*head;
    """
        + local_select
        + "\n *head=res;\n}"
    )
    # The same V5.03 recursive selection rules on a checked data image.
    # Follow local cluster numbers without mounting the archive as T:.
    iso_select = s.replace(
        "gfRedSeaFilesFind(files_find_mask,fuf_flags,(char*)tmpde->full_name+2,tmpde,depth+1)",
        "isoWalk(im,tmpde->clus,files_find_mask,fuf_flags,tmpde)",
    )
    lookup = []
    # Resolve the context without switching Fs, then copy the disk portion of
    # CDirEntry into the guest's qualified record. Both stored and expanded .Z names resolve.
    s = source("DskFind", "FileFind")
    s = s[s.index("if (fuf_flags&~FUG_FILE_FIND)") : s.index("  altname=")]
    s = s.replace("throw('FUF');", "return FALSE;").replace("Let2Drv(", "gdLet2Drv(")
    hit = fn("Kernel/BlkDev/DskFind", "FileFind")
    hit = re.search(
        r"res=RedSeaFileFind\(dirc->dv,cur_dir_clus,dirc->mask,\s*&de,fuf_flags\);", hit
    )[0]
    hit = hit.replace("RedSeaFileFind(dirc->dv,", "diskLookup(pathDrive(dir),").replace(
        "dirc->mask", "mask"
    )
    lookup.append(
        """static Bool gfFileFind(char*filename,I64 dst,I64 fuf_flags){
    char dir[512],mask[512];CDirEntry de;
    """
        + s
        + """
    if(gfContext(filename,dir,mask,0)){
      do{
        I64 cur_dir_clus=readDirectory(dir);
        Bool res=FALSE;\n        if(cur_dir_clus)"""
        + hit
        + """\n        if(res)
          return gfWriteRecord(dst,&de,dir);
        if(!(fuf_flags&FUF_SCAN_PARENTS)||equal(dir,"/")||equal(dir,"M:/")||equal(dir,"A:/")||equal(dir,"F:/"))break;
        StrLastRem(dir,"/",NULL);if(!*dir)StrCpy(dir,"/");else if(equal(dir,"M:")||equal(dir,"A:")||equal(dir,"F:"))StrCpy(dir+2,"/");
      }while(TRUE);
    }
    if(dst)gfWriteRecord(dst,NULL,NULL);
    return FALSE;
}"""
    )
    s = local(source("DskFind", "FilesFind2")).replace(
        "U8 *files_find_mask,I64 fuf_flags)",
        "char *files_find_mask,I64 fuf_flags,char*dir)",
    )
    s = (
        s[: s.index("  CDrv *dv=")]
        + """  GfEntry *res=gfRedSeaFilesFind(files_find_mask,fuf_flags,dir,NULL,0);
"""
        + s[s.index("  if (res)") :]
    )
    lookup.append(s.replace("SK_NAME", "0").replace("SK_CLUS", "1"))
    s = local(source("DskFind", "FilesFind")).replace(
        "U8 *files_find_mask,I64 fuf_flags=0", "char *files_find_mask,I64 fuf_flags"
    )
    s = s.replace("CDirContext *dirc;", "char dir[512],mask[512];").replace(
        "throw('FUF');", "return NULL;"
    )
    s = (
        s.replace(
            "res=MAlloc(sizeof(GfEntry));",
            "res=(GfEntry*)MAlloc(sizeof(GfEntry),NULL);if(!res)return NULL;",
        )
        .replace(
            "FileFind(files_find_mask,res)", "gfFileFind(files_find_mask,(U32)res,0)"
        )
        .replace("Free(res);", "Free((U8*)res);")
    )
    s = (
        s.replace(
            "dirc=DirContextNew(files_find_mask,TRUE)",
            "gfContext(files_find_mask,dir,mask,TRUE)",
        )
        .replace("dirc->mask,fuf_flags", "mask,fuf_flags,dir")
        .replace("DirContextDel(dirc);", "")
    )
    lookup.append(s)

    def rename(s):
        for group in names.values():
            for name in group:
                if name not in ("FileFind", "FilesFindMatch", "RedSeaFilesFind"):
                    s = re.sub(r"\b" + name + r"\b", "gf" + name, s)
        s = re.sub(
            r"\b(FUF_(?!JUST_FILES|JUST_DIRS)\w+|FUG_FILE\w+|FILEMASK_\w+)\b",
            r"GF_\1",
            s,
        )
        return s.replace("baseFindMatch", "FilesFindMatch")

    save("guestfind", rename("\n".join(declarations + out)) + "\n")
    # The directory image is validated and contiguous. The two leading
    # . and .. records are never exported into archive results.
    loop = fn("Kernel/BlkDev/FileSysRedSea", "RedSeaFilesFind")
    loop = loop[loop.index("    while (TRUE)"):loop.index("    Free(buf);")]
    loop = loop[:loop.index("if (Bt(&fuf_flags,FUf_RECURSE)")] + iso_select + """
      }
      ptr++;
      if(im->failed)break;
    }"""
    loop = loop.replace("CAlloc(sizeof(CDirEntry))",
                        "(GfEntry*)CAlloc(sizeof(GfEntry),NULL)")
    loop = loop.replace("MemCpy(&tmpde->start,&ptr->start,CDIR_SIZE);", """
        if(!tmpde){im->failed=TRUE;break;}
        tmpde->record=*ptr;
        char *dir=parent?(char*)parent->full_name:"ISO:";
        I64 n=StrLen(dir),m=StrLen((char*)ptr->name);
        if(n+m+1>=510 || !(tmpde->full_name=MAlloc(n+m+2,NULL))){
          Free((U8*)tmpde);im->failed=TRUE;break;
        }
        char *full=(char*)tmpde->full_name;
        StrCpy(full,dir);full[n]='/';StrCpy(full+n+1,(char*)ptr->name);""")
    # Share FilesFind2's sort, flatten, and optional cluster ordering.
    finish = lookup[1][lookup[1].index("  if (res)"):]
    save("isoentries", rename("""
static GfEntry *isoWalk(DataImage *im,U64 sector,char *files_find_mask,
                        I64 fuf_flags,GfEntry *parent){
  GfEntry *tmpde,*res=NULL;
  CDirEntry *ptr=(CDirEntry*)(im->data+sector*BLK_SIZE)+2;
  I64 ch;
""" + loop + """
  return res;
}
static GfEntry *isoFinish(GfEntry *res,I64 fuf_flags) {
""" + finish) + "\n")
    save("guestfindlookup", rename("\n".join(lookup)) + "\n")
    defs = []
    calls = []

    def add(name, lo, hi, code, void=0):
        sid = 1250 + len(defs)
        defs.append('{"%s",%d,%d,%d,%d},' % (name, sid, lo, hi, void))
        calls.append(
            "case %d: " % sid
            + (code + ";return 0;" if void else "return " + code + ";")
        )

    add("FilesFind", 1, 2, "(U32)gfFilesFind(literal(a),b)")
    add("FilesFind2", 2, 2, "(U32)gfFilesFind2(literal(a),b,Fs->dir+(*Fs->dir=='T'?2:0))")
    add("FilesFindMatch", 2, 3, "gfMatch(literal(a),literal(b),c)")
    for name in ("DirEntryDel", "DirEntryDel2", "DirTreeDel", "DirTreeDel2"):
        check = "gfSafeTree" if "Tree" in name else "gfValidate"
        kind = 2 if name.endswith("2") else 1
        add(name, 1, 1, f"gf{name}({check}(a,{kind}))", 1)
    for name in ("DirEntryCompareName", "DirEntryCompareClus"):
        add(name, 2, 2, f"gfNode(a)&&gfNode(b)?gf{name}(gfNode(a),gfNode(b)):0")
    add("DirFilesSort", 2, 2, "gfSortAt(a,b)", 1)
    add("DirFilesFlatten", 3, 3, "gfFlattenAt(a,b,c)")
    add("PortFMPage", 2, 2, "fmPage(dgCheck(a,0),b)", 1)
    add("PortFMMove", 2, 2, "fmMove(dgCheck(a,0),b)", 1)
    add("PortFMHit", 3, 3, "fmHit(dgCheck(a,0),b,c)")
    save("guestfinddefs", "\n".join(defs) + "\n")
    save("guestfindcalls", "\n".join(calls) + "\n")
    Path("guestfind-ports.json").write_text(
        json.dumps({k: " ".join(v) for k, v in names.items()}, indent=2) + "\n"
    )


generate_guestfind()
