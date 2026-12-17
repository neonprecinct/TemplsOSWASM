"""Lower the V5.03 RAM block transfer and contiguous CFile branches.

The drive uses one block per cluster. FBlkRead and FBlkWrite accept an
optional block number, or FFB_NEXT_BLK for sequential access. Guest buffer
bounds are checked by the caller before reaching these internal operations.
"""


def lower_filehandles():
    header = Path("T/Kernel/KernelA.HH").read_text("latin1")
    disk = "Kernel/BlkDev/DskBlk"
    files = "Kernel/BlkDev/DskCFile"
    defs = re.findall(r"^#define (FF_\w+|FFB_NEXT_BLK)\s+(\w+)", header, re.M)
    body = "".join(f"#define {k} {v}\n" for k, v in defs).replace(
        "I64_MAX", "0x7fffffffffffffffLL"
    )
    clusters = fn("Kernel/BlkDev/DskClus", "Clus2Blk")
    body += (
        "static "
        + clusters.split("    case FSt_FAT32:")[0].replace("  DrvChk(dv);", "")
        + "    case 2: return c>=2 && c<dv->size-dv->data_area+dv->drv_offset ? dv->data_area+c*dv->spc : -1;\n"
        + "    default: return -1;\n  }\n}\n"
    )
    for name in ("BlkRead", "BlkWrite"):
        part = fn(disk, name)
        body += "static " + part.split("  Bool res=")[0]
        body += "  if(!driveOnline(dv)||!buf||blk<0||cnt<0||cnt>FH_BLOCK_LIMIT||blk>sizeof volume/BLK_SIZE-cnt)return FALSE;\n"
        body += (
            part[
                part.index("    if (dv->drv_offset") : part.index("      throw('Drv');")
            ]
            + "      return FALSE;\n"
        )
        ram = part.split("case BDT_RAM:")[1].split("break;")[0].strip()
        if name == "BlkWrite":
            body += "  if(dv!=&drive && dv!=&ramDrive)return FALSE;\n"
        body += (
            "  "
            + ram.replace("MemCpy", "memcpy").replace(
                "bd->RAM_dsk+blk<<BLK_SIZE_BITS", "driveBytes(dv)+(blk<<BLK_SIZE_BITS)"
            )
            + "\n  return TRUE;\n}\n"
        )
    # Use one BSS zero page instead of allocating a temporary 1 MiB buffer on
    # every file creation. No hardware progress reporting or yielding here.
    z = fn(disk, "BlkWriteZero")
    body += (
        "static "
        + z[: z.index("  U8 *z=")]
        + "  enum{ZERO_BUF_SIZE=1};static U8 z[BLK_SIZE];\n"
    )
    body += (
        z[z.index("  while (cnt>0)") : z.index("    if (show_progress)")] + "  }\n}\n"
    )
    validate = fn("Kernel/BlkDev/FileSysRedSea", "RedSeaValidate")
    body += (
        "static "
        + validate.replace(
            "dv=Let2Drv(drv_let,FALSE)", "dv=drv_let=='T'?&drive:(drv_let=='A'&&ramDrive.size)?&ramDrive:(drv_let=='M'&&archiveDrive.size)?&archiveDrive:NULL"
        ).replace("dv,&br,", "dv,(U8*)&br,")
        + "\n"
    )
    save("filehandlesdisk", body)

    code = "static " + fn(files, "FSize").replace("FSize(", "openSize(") + "\n"
    src = fn(files, "FOpen")
    code += "static Bool openRedSea(CFile *f,char *flags,I64 cnt){\n"
    code += src[
        src.index("  Bool contiguous=") : src.index("  full_name=FileNameAbs")
    ].replace("I64_MAX", "FFB_NEXT_BLK")
    # FOpen resolved f->dv from the validated absolute filename.
    code += (
        src[
            src.index("  if (f->dv->fs_type==FSt_REDSEA)") : src.index(
                "    if (f->dv->fs_type!="
            )
        ]
        + "  }\n"
    )
    code += src[
        src.index("  if (StrOcc(flags,'w'))") : src.index("    } else\n      Del(")
    ]
    code += "    }\n    f->flags|=FF_NEW_FILE;\n    return reserveFile(f,cnt,FALSE);\n  } else {\n"
    code += (
        src[src.rindex("    if (FileFind(") : src.index("  Free(f->clus_buf);")]
        + "  return FALSE;\n}\n"
    )
    code = (
        code.replace(
            "FileFind(full_name,&f->de,FUF_JUST_FILES)", "lookupEntry(f,&f->de)"
        )
        .replace("Free(full_name);", "")
        .replace("return f;", "return TRUE;")
    )
    code = code.replace(
        "(FSize(f)+BLK_SIZE-1)>>BLK_SIZE_BITS-1",
        "((openSize(f)+BLK_SIZE-1)>>BLK_SIZE_BITS)-1",
    )
    src = fn(files, "FClose")
    code += "static void closeRedSea(CFile *f){\n"
    code += src[
        src.index("    if (f->flags & FF_NEEDS_WRITE)") : src.index(
            "\tif (f->flags & FF_NEW_FILE)"
        )
    ]
    code = code.replace(
        "if (dirc=DirContextNew(f->de.full_name)) {",
        "f->dv->dir=f->directory;\n      if (canWrite(f->dv,f->de.name)) {",
    ).replace("f->de.datetime=Now;", "f->de.date=fileNow();")
    code += "        *slot=f->de;\n      }\n    }\n}\n"

    for name in ("FBlkRead", "FBlkWrite"):
        part = fn(files, name)
        code += "static Bool " + name + "(I64 handle,U8*buf,I64 blk,I64 cnt){\n"
        code += "  CFile *f=openFileByToken(handle);\n  if(!f||!buf||cnt<0||cnt>FH_BLOCK_LIMIT||!prepareTransfer(f))return FALSE;\n  CDrv*dv=f->dv;\n"
        branch = part[part.index("  if (blk==FFB_NEXT_BLK)") : part.index("  } else {")]
        branch = branch.replace(
            "if (blk+cnt-1>f->max_blk)",
            "if (blk<0||blk>FH_BLOCK_LIMIT-cnt||blk+cnt-1>f->max_blk)",
        )
        start = branch.index("    Blk")
        code += branch[:start]
        if name == "FBlkWrite":
            code += "    if(!reserveFile(f,blk+cnt,TRUE))return FALSE;\n"
        else:
            code += "    if(blk+cnt>(I64)((f->de.size+BLK_SIZE-1)>>BLK_SIZE_BITS))return FALSE;\n"
        code += (
            "    I64 c=f->de.clus;\n    if(!"
            + branch[start : branch.index(";", start)].strip()
            + ")return FALSE;\n"
        )
        if name == "FBlkRead":
            code += """    I64 tail=(blk+cnt)*BLK_SIZE-(I64)f->de.size;
    if(tail>0)memset(buf+cnt*BLK_SIZE-tail,0,tail);
"""
        code += branch[branch.index("    blk+=cnt;") :] + "  } else return FALSE;\n"
        code += part[part.rindex("  f->fblk_num=blk;") :].replace("f->fblk_num=blk;","f->fblk_num=blk;refreshFileView(f);") + "\n"
    save("filehandles", code)


lower_filehandles()
