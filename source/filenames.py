"""Lower file/drive separation before searching a directory on the T: and published M: drives."""

unit = "Kernel/BlkDev/DskStrA"
text = "\n".join(
    fn(unit, name) for name in ["FileExtDot", "FileExtRem", "IsDotZ", "IsDotC"]
)
text = text.replace("U8 *", "char *").replace("dst=NULL", "dst")
body = fn("Kernel/BlkDev/DskDirContext", "DirContextNew")
text += """\nstatic int DirContextNew(char *mask,char*dir,char*part){
  char buf[512];
  if(StrLen(mask)>510)return -1;
"""
# A drive label only selects a drive. Its following slash determines the root.
text += (
    body[body.index("  if (*mask && mask[1]") : body.index("  if (*mask=='~'")]
    .replace("Fs->cur_dv!=Let2Drv(*mask) && !Drv(*mask)", "*mask!='T' && *mask!=':'")
    .replace("valid=FALSE;", "return -1;")
)
text += '  StrCpy(buf,mask);\n  StrLastRem(buf,"/",part);\n'
text += body[body.index("  if (*mask=='/'") : body.index("//If began with Dir")]
text += """  if(*buf){if(!resolve(dir,buf))return -1;return 1;}
  StrCpy(dir,Fs->dir+2);
  return 0;
}
"""
save("filenames", text)

# A boot or named drive starts at its root for FileNameAbs. This precedes
# DirContextNew on both the compiler's #include path and Kernel/FileRead.
d = fn(unit, "DirNameAbs")
a = d[d.index("  if (*dirname &&") : d.index("  buf2=StrNew(dirname);")]
a = (
    a.replace("blkdev.boot_drv_let", "'T'")
    .replace("*blkdev.home_dir", "'T'")
    .replace('buf=StrNew("/");', 'StrCpy(buf3,"/");')
    .replace("buf=StrNew(Fs->cur_dir);", 'StrCpy(buf3,Fs->dir[0]?Fs->dir+2:"/");')
    .replace("Free(buf);", "")
)
b = d[d.index("  while (*buf2)") : d.index("  Free(buf);", d.index("  while (*buf2)"))]
b = (
    b.replace("Free(buf3);", "")
    .replace("buf3=MAlloc(StrLen(blkdev.home_dir+2)+1+StrLen(buf2)+1);", "")
    .replace("blkdev.home_dir+2", '"/Home"')
    .replace("*blkdev.home_dir", "'T'")
    .replace('CatPrint(buf3,"/");', 'StrCpy(buf3+StrLen(buf3),"/");')
    .replace("CatPrint(buf3,buf4);", "StrCpy(buf3+StrLen(buf3),buf4);")
    .replace(
        '      if (StrCmp(buf3,"/"))',
        '      if(StrLen(buf3)+StrLen(buf4)>506)return 0;\n      if (StrCmp(buf3,"/"))',
    )
)
text += (
    """static int dirNameAbs(char*dirname,char*res){
  char drv[3]="T:",buf2[512],buf3[512],buf4[512];
  if(StrLen(dirname)>510)return 0;
  if(Fs->dir[0]=='M'||Fs->dir[0]=='A'||Fs->dir[0]=='F')*drv=Fs->dir[0];
"""
    + a
    + "  if(*drv=='t'||*drv=='m'||*drv=='a'||*drv=='f')*drv-=32; if(*drv!='T'&&(*drv!='F'||!driveOnline(&fatDrive))&&(*drv!='M'||!driveOnline(&archiveDrive))&&(*drv!='A'||!driveOnline(&ramDrive)))return 0; StrCpy(buf2,dirname);\n"
    + b
    + """
  StrCpy(res,drv);StrCpy(res+2,buf3);return 1;
}
"""
)
f = fn(unit, "FileNameAbs")
text += (
    """static int fileNameAbs(char*filename,char*res){
  char free_buf[512],buf_file[512],buf_dir[512],*buf=free_buf;
  while(*filename==' '||*filename=='\\t')filename++;
  if(StrLen(filename)>510)return 0;
  StrCpy(free_buf,filename);
"""
    + f[f.index("  if (*buf &&") : f.index("  buf_dir=DirNameAbs")].replace(
        "  buf_file=MAlloc(StrLen(free_filename)+1);", ""
    )
    + """
  if(!dirNameAbs(free_buf,buf_dir)||StrLen(buf_file)+StrLen(buf_dir)>509)return 0;
"""
    + f[f.index("  StrCpy(res,buf_dir);") : f.index("  Free(buf_file);")]
    .replace('CatPrint(res,"/");', 'StrCpy(res+StrLen(res),"/");')
    .replace("CatPrint(res,buf_file);", "StrCpy(res+StrLen(res),buf_file);")
    + "  return 1;\n}\n"
)
r = fn(unit, "ExtDft")
text += (
    "static void ExtDft(char *res,char *filename,char *extension){\n"
    + r[r.index("  StrCpy(res,filename);") : r.index("  return res;")].replace(
        'CatPrint(res,".%s",extension);',
        '{ StrCpy(res+StrLen(res),".");StrCpy(res+StrLen(res),extension); }',
    )
    + "}\n"
)
save("filenames", text)
text = text.replace('StrLastRem(buf3,"/");', 'StrLastRem(buf3,"/",NULL);')
text = re.sub(r'StrCmp\((buf[34]),(".*?")\)', r"StrCmp((U8*)\1,(U8*)\2)", text)
save("filenames", text)
