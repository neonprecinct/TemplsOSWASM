"""Data-only adaptations of the V5.03 debug source archive and drive profile."""

import re

CFG = "Demo/AcctExample/TOS/TOSCfg.HC"


def config(s):
    # Use the platform-neutral branch of TOSInit. T: and A: are RAM
    # volumes. M: is an optional read-only data image. The browser does
    # not expose boot devices or physical controller ports.
    from commjobs import DRIVES
    defaults=s[s.index("    default:"):]
    fields=re.findall(r'DefinePrint\("(\w+)",',defaults)
    assert fields==["CFG_RAM_DRVS","CFG_HARD_DRVS","CFG_DVD_DRVS","CFG_DSK_CACHE",
                    "TOS_HDS","TOS_MASTER_BOOT_DRVS"]
    ram,hard,dvd,cache,letters,boot=fields
    no_physical=defaults[defaults.index('      DefinePrint("'+hard):defaults.index('      DefinePrint("'+cache)]
    assert 'DefinePrint("'+dvd in no_physical
    return "{" + DRIVES + r"""
  CDrv *primary=Let2Drv('T',FALSE),*ram=Let2Drv('A',FALSE);
  if(!primary)return;
  if(ram)
    DefinePrint("%s","\"T\n%%d\nA\n%%d\n\"",primary->size*BLK_SIZE,ram->size*BLK_SIZE);
  else
    DefinePrint("%s","\"T\n%%d\n\"",primary->size*BLK_SIZE);
""" % (ram,ram) + no_physical + r"""  DefinePrint("%s","\"%%d\n\"",blkdev.cache_size);
  DefinePrint("%s","\"%%s\"",drives);
  DefinePrint("%s","\"\"");
}""" % (cache,letters,boot)


def subset(s):
    # Derive the selection from the original staged A: copy operations.
    # The compiler binary is excluded, as are TAD's private Sup1 boot
    # scripts which were never part of the public release.
    folders = re.findall(r'DirMk\("A:([^"]+)"\);', s)
    sources = re.findall(r'Copy\("C:([^"]+)"',s)
    files = [path for path in sources if ".BIN" not in path and not path.startswith("/Home/")]
    trees = re.findall(r'CopyTree\("C:([^"]+)"',s)
    assert folders == ["/Compiler","/Kernel","/Adam"]
    assert trees == ["/Kernel/BlkDev"] and len(files)==9
    # The RedSea data archive carries an empty Tmp with room for its
    # standard ScrnShots directory. Never copy the caller's scratch files.
    folders.append("/Tmp")
    rules = files+trees+[p+"/*" for p in trees]+folders
    assert len(";".join(rules)) < 510
    required = [p for p in files if "*" not in p] + trees
    checks = "".join('  if(!FileFind("T:'+path+'",,FUF_Z_OR_NOT_Z))return NULL;\n' for path in required)
    return ('{\n'+checks+'  return PortDistroImage("'+ ';'.join(folders)+
            '","/Tmp","","'+';'.join(rules)+'");\n}')


def outer(s,stage):
    # Keep the source's embedded debug volume. Both levels are ordinary
    # mountable RedSea data archives. No temporary drive is formatted.
    assert "  DbgDistroFilePrep;" in s
    return """{
  U8 *inner=DbgDistroFilePrep,*image;
  if(!inner)return NULL;
  RedSeaISO9660(inner,'T');
  image="""+stage[:-1]+""",0,inner);
  Free(inner);
  return image;
}"""


def placement(f, s):
    """Describe the actual embedded debug data image in the mounted disc.

    V5.03 calculated where that file fit between the physical kernel and
    the boot stack. Here the offsets delimit the file in the outer image,
    from its first byte to its exclusive end. No guest RAM is reserved.
    """
    if f.name == "TOSDbgDistro1":
        filename = re.search(r'/Tmp/DbgDistro\.BIN\.Z', s)[0].replace('.BIN.Z', '.ISO.C')
        header = s[s.index('  DefinePrint("TOS_DBG_DISTRO"'):]
        header = re.sub(r"SYS_KERNEL_END\+SLOP", "start", header)
        header = header[:header.index("(BOOT_RAM_LIMIT")] + "end,BLK_SIZE));\n" + header[header.index('  DefinePrint("CFG_DBG_DISTRO_FILE"'):]
        return (r'''{
  CDirEntry de;
  I64 start=0,end=0;
  U8 *inner="M:@FILE@",*check=NULL;
  if (Let2Drv('M',FALSE) && FileFind(inner,&de)) {
    check=RedSeaISORead(inner,"Kernel/KernelA.HH");
    if (check) {
      Free(check);
      start=de.clus*BLK_SIZE;
      end=start+de.size;
    }
  }
''' + header.replace("/Tmp/DbgDistro.BIN.Z","M:@FILE@")).replace("@FILE@",filename)
    # Re-evaluate whenever called, so a changed or ejected disc cannot
    # supply stale extents from a previous invocation. Keep the source's
    # block count conversion, hex encoding and newline-separated fields.
    return (s.replace("{", '''{
  I64 start,end;
  TOSDbgDistro1;
  start=Str2I64(Define("TOS_DBG_DISTRO"));
  end=Str2I64(Define("TOS_DBG_DISTRO_END"));''', 1)
            .replace('",TOS_DBG_DISTRO,','",start,')
            .replace('(TOS_DBG_DISTRO_END-TOS_DBG_DISTRO)', '(end-start)')
            .replace('",TOS_DBG_DISTRO);','",start);')
            .replace(r'\"a0x',r'\"M0x'))
