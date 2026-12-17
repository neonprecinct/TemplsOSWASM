"""Targeted lowering for a fresh, unmounted RedSea export.

This is a second destination for the RedSea format and file-copy logic.
No disk controller, partitioning, boot-sector code or reboot wizard enters it.
"""

import re


def lower(fn, save):
    import fatjobs
    fatjobs.lower(fn,save)
    disk = "Kernel/BlkDev/FileSysRedSea"
    pieces = []
    # CRedSeaBoot and CDirEntry in disk.h are the exact disk layouts.
    # Use the package's stable ID to permit normal .tvol restore. Only
    # this isolated volume may be formatted. It starts fully zeroed.
    s = fn(disk, "RedSeaFmt")
    header = s[s.index("    br->signature=") : s.index("    if (quick)")]
    header = header.replace("dv->drv_offset", "stageOffset").replace("dv->size", "stageLimit-stageOffset")
    header = header.replace(
        "(br->sects+BLK_SIZE<<3-1)/BLK_SIZE<<3",
        "(br->sects+(BLK_SIZE<<3)-1)/(BLK_SIZE<<3)",
    ).replace("GetTSC^Now()(U64)", "((CRedSeaBoot *)volume)->unique_id")
    entries = s[s.index("    d_native->attr=") : s.index("    BlkWrite(dv,root_dir,")]
    entries = entries.replace("->datetime=Now", "->date=source_date").replace(
        "d_native(U8 *)+=CDIR_SIZE;", "d_native++;"
    )
    pieces.append(
        """static Bool stageRedSeaFmt(I64 root_dir_blks,U64 source_date) {
  CRedSeaBoot *br=(CRedSeaBoot *)stageDir(stageOffset);
  I64 n;
"""
        + header
        + """  stageNext=stageOffset+n;
  if (!stageAlloc(1))return FALSE;
  br->root_clus=stageAlloc(root_dir_blks);
  if (!br->root_clus)return FALSE;
  CDirEntry *d_native=stageRoot=stageDir(br->root_clus);
"""
        + entries
        + "  return TRUE;\n}"
    )
    # A fresh directory has no deleted/overwritten entries. Publish
    # the record only after successful reservation and exact byte copy.
    s = fn(disk, "RedSeaFileWrite")
    s = s[s.index("  CDirEntry de;") :]
    s = s[: s.index("  if (dv->fs_type")] + """
  if (!CFileNameTo(de.name,name))return 0;
  {
""" + s[s.index("    de.size=size;") :]
    s = s.replace("ClusAlloc(dv,0,blk_cnt,TRUE)", "stageAlloc(blk_cnt)")
    s = s.replace("de.clus=c;", "if (!c)return 0;de.clus=c;")
    s = s.replace("de.datetime", "de.date").replace(
        "if (blk_cnt)\n      BlkWrite(dv,buf,c,blk_cnt);",
        "if (blk_cnt && buf)memcpy(staged+c*BLK_SIZE,buf,size);",
    ).replace("RedSeaDirNew(dv,cur_dir,&de,TRUE);", "if(!stageAppend(parent,&de))return 0;")
    pieces.append(
        """static I64 stageRedSeaFileWrite(CDirEntry *parent,U8 *name,U8 *buf,I64 size,
                                 U64 cdt,I64 attr) {
"""
        + s
    )
    # Allocate the directory in place, using a minimum of eight blocks
    # for new writes. The parent link must refer to the *new* cluster.
    s = fn(disk, "RedSeaMkDir")
    s = s[s.index("    d_native->attr=") : s.index("    BlkWrite(dv,buf,c,1)")]
    s = s.replace("StrCpy(d_native->name,name);", "*d_native->name='.';")
    s = s.replace("d_native(U8 *)+=CDIR_SIZE;", "d_native++;")
    s = s.replace("->datetime=Now", "->date=date").replace("cur_dir_clus", "parent->clus")
    pieces.append(
        """static CDirEntry *stageRedSeaMkDir(CDirEntry *parent,char *name,I64 entry_cnt,U64 date) {
  I64 size=(stageOffset ? (entry_cnt+10)/8 : treeBlocks(entry_cnt))*BLK_SIZE;
  I64 c=stageRedSeaFileWrite(parent,(U8 *)name,NULL,size,date,RS_ATTR_DIR);
  if (!c)return NULL;
  CDirEntry *d_native=stageDir(c);
"""
        + s
        + "  return stageDir(c);\n}"
    )
    # The input list is the same sorted, recursive CDirEntry tree used
    # by the shell. Output context is a direct reference into a separate
    # image, never a drive letter accepted by normal path resolution.
    s = fn("Adam/ABlkDev/ADskA", "CopyTree2")
    s = s[s.index("  I64 res=1;") :]
    s = s[: s.index("    st=MAlloc")] + """    if(stageOmit(tmpde)) {
      tmpde=tmpde->next;
      continue;
    }
""" + s[s.index("    if (tmpde->attr") :]
    s = s.replace(
        "DirMk(st,LinkedLstCnt(tmpde->sub));",
        """I64 count=gfLinkedLstCnt(tmpde->sub);
      if(count!=stageCountAt(pathDrive((char*)tmpde->full_name),tmpde->clus))return 0;
      CDirEntry *child=stageRedSeaMkDir(dst_dir,tmpde->name,
                          stageRoom(tmpde,count),tmpde->date);
      if(!child)return 0;""",
    )
    s = s.replace(
        "res+=CopyTree2(tmpde->sub,src_dir_len,dst_dir_len,dst_dir);",
        """I64 copied=stageCopyTree2(tmpde->sub,child);
      if(!copied)return 0;
      res+=copied;""",
    )
    s = s.replace(
        "CopySingle(tmpde->full_name,st)",
        "stageCopySingle(pathDrive((char*)tmpde->full_name),&tmpde->record,dst_dir,tmpde->name,FALSE)",
    ).replace("    Free(st);", "      else return 0;")
    pieces.append(
        "static I64 stageCopyTree2(GfEntry *tmpde,CDirEntry *dst_dir) {\n" + s
    )
    # A compressed list already carries checked names, filtered rows
    # and optional owned .Z payloads. Use the same CopyTree2 recursion.
    copy = pieces[-1].replace("stageCopyTree2", "distroCopyTree2")
    copy = copy.replace("if(count!=stageCountAt(pathDrive((char*)tmpde->full_name),tmpde->clus))return 0;", "")
    copy = copy.replace("stageCopySingle(pathDrive((char*)tmpde->full_name),&tmpde->record,dst_dir,tmpde->name,FALSE)",
                        "distroCopyNode(tmpde,dst_dir)")
    plan = fn("Adam/Opt/Boot/DskISORedSea","RedSeaISOPass1")
    plan = plan.replace("RedSeaISOPass1","distroSize").replace("CDirEntry","GfEntry")
    plan = plan.replace("LinkedLstCnt","gfLinkedLstCnt").replace("#assert CDIR_SIZE==64","")
    save("distrocopy","static "+plan+"\n"+copy)
    # Resolve the fixed CopyTree and DirMk ExePrint calls at build time.
    # Keep the actual ISO paths and both if-not-present conditions.
    s = fn("Misc/OSInstall", "InstallDrv")
    s = s.replace("U0 InstallDrv(U8 drv_let)", "static Bool stageInstallDrv(GfEntry *tree)")
    s = s.replace("U8 *st;", "char *st;")
    s = s.replace(
        r'ExePrint("CopyTree(\"::/\",\"%C:/\");",drv_let);',
        "if(!stageCopyTree2(tree,stageRoot))return FALSE;",
    )
    s = s.replace(r'\"', '"')
    s = re.sub(
        r'ExePrint\("DirMk\("%C:([^"]+)"\);",drv_let\);',
        r'if(!stageEnsureDir("\1"))return FALSE;',
        s,
    )
    s = re.sub(r'MStrPrint\("%C:([^"]+)",drv_let\)', r'"\1"', s)
    s = s.replace("FileFind(st)", "stageExists(st)")
    s = re.sub(r'Copy\(([^;]+)\);', r'if(!stageHomeCopy(\1))return FALSE;', s)
    s = s.replace("  Free(st);", "")
    assert s.count("stageEnsureDir(") == 3 and s.count("stageHomeCopy(") == 2
    pieces.append(s[:-1] + "  return TRUE;\n}")
    save("installstage", "\n\n".join(pieces))
