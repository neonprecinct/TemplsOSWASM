"""V5.03 RedSea copies, including whole-file compression changes."""

s = fn("Kernel/BlkDev/DskDirB", "IsDir")
text = "static " + s[: s.index("  U8 *mask")].replace("U8 *", "char *") + """
  char path[512];
  Bool res;
  if (dir_name && StrLen(dir_name)<=510 && dirNameAbs(dir_name,path)
      && readDirectory(path)) {
""" + s[s.index("    res=TRUE;") : s.index("  Free(mask);")] + "  return res;\n}\n"

unit = "Kernel/BlkDev/DskCopy"
s = fn(unit, "CopySingle")
text += re.search(r"#define COPY_BUF_BLKS.*", src(unit))[0] + "\n"
# Preserve the whole-file path for compressed names. Disk scratch also
# backs compression, so hold the source in a separate allocation.
convert = fn(unit, "CopySingleZ")
text += (
    """static Bool CopySingleZ(char *f1,char *f2,CDirEntry de,Bool recode){
  if(!fileIO(f1,NULL))return FALSE;
  I64 size=readSize,attr=readAttr;
  U8 *file_buf=MAlloc(size+1,NULL);
  if(!file_buf)return FALSE;
  memcpy(file_buf,readbuf,size+1);
  puts1("Copying ");puts1(f1);puts1(" to ");puts1(f2);RawPutChar(10);
  Bool c=accessMetadata(f2,(char*)file_buf,recode?FILE_RECODE:0,size,de.date,attr)!=NULL;
"""
    + convert[
        convert.index("      Free(file_buf);") : convert.index("    } else")
    ].replace("ToBool(c)", "c")
    + "}\n"
)
text += (
    """static Bool CopySingle(char *src, char *dst) {
  char f1[512],f2[512];
  if (!copyPath(src,f1)||!copyPath(dst,f2)||*f2=='M'||copySame(f1,f2))return FALSE;
  CDirEntry from,to;
  if(!copyInfo(f1,&from))return FALSE;
  if(*f1=='F' || *f2=='F' || (from.attr&RS_ATTR_COMPRESSED)||IsDotZ(f2)||
     (copyInfo(f2,&to)&&(to.attr&RS_ATTR_COMPRESSED)))
    return CopySingleZ(f1,f2,from,FALSE);
  I64 in_file,out_file,cnt,n,size;
  U8 *buf=MAlloc(COPY_BUF_BLKS<<BLK_SIZE_BITS,NULL);
  if (!buf)return FALSE;
  in_file=FOpen(f1,"rc",0);
"""
    + s[s.index("  if (in_file)") : s.index("    if (attr2")]
    + """
    out_file=FOpen(f2,"wc",cnt);
    if (out_file) {
      puts1("Copying ");puts1(f1);puts1(" to ");puts1(f2);RawPutChar(10);
"""
    + s[s.index("      while (cnt>0)") : s.index("      out_file->flags")]
)
text = re.sub(r"^\s*(?:i=|j-=).*?$", "", text, flags=re.M)
text = re.sub(r"(FBlk(?:Read|Write)\(.*?\));", r"if(!\1)goto failed;", text)
text += (
    """      if(!copyFinish(in_file,out_file))goto failed;
"""
    + s[s.index("      FClose(out_file);") : s.index("    } else\n      PrintErr")]
    + """
failed:
      FClose(out_file);
    }
    FClose(in_file);
  }
  Free(buf);
  return FALSE;
}
"""
)

unit = "Adam/ABlkDev/ADskA"
s = fn(unit, "Copy")
text += """static Bool Copy(char *src_files_find_mask,char *dst_files_find_mask) {
  char dirc[512],st[512],mask[512];
  if (!src_files_find_mask||!*src_files_find_mask||!dst_files_find_mask
      ||!fileNameAbs(src_files_find_mask,mask))return FALSE;
  Bool res=TRUE;
  DdFile *tmpde,*tmpde1;
""" + s[s.index("  if (!(tmpde1=") :]
text = (
    text.replace("FilesFind(src_files_find_mask,FUF_CLUS_ORDER)", "FilesFind(mask)")
    .replace(
        "dirc=DirContextNew(dst_files_find_mask,TRUE)",
        "dirNameAbs(dst_files_find_mask,dirc)",
    )
    .replace(
        "st=FileNameAbs(tmpde->name);",
        "if (!copyChild(st,dirc,tmpde->name))res=FALSE;\n          else",
    )
    .replace("Free(st);", "")
    .replace("DirContextDel(dirc);", "")
)
# Del in this port operates on a single exact filename. Do not attempt a
# wildcard move or delete a source whose copy failed.
s = fn(unit, "Move")
text += """
static Bool Move(char *f1,char *f2) {
  char path[512],target[512];
  if (!copyPath(f1,path)||*path=='M')return FALSE;
  if(*path=='F')return copyPath(f2,target) && fatMove(path,target);
  // Both spellings resolve to one logical RedSea file. Replace its slot
  // only after the new bytes are ready. Del would erase this same slot.
  if (copyPath(f2,target) && copySame(path,target) && !IsDir(target)) {
    CDirEntry old;
    return recodeSource(path,target,&old) && CopySingleZ(path,target,old,TRUE);
  }
""" + s[s.index("  if (Copy") :].replace(
    "    Del(f1);", "    if(!accessFile(path,NULL,3))return FALSE;"
)
text = re.sub(r"(?m)^[ \t]*\n", "", text)
save("fileutils", text + "\n")
