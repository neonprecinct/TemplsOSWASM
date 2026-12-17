# Loaded by build.py. Keep only the integer and plain-buffer paths.
save(
    "tasks",
    unlocked(
        fn("Kernel/Sched", "TaskQueIns") + fn("Kernel/Sched", "TaskQueRem")
    ).replace("pred=NULL", "pred"),
)
# The linked TaskEnd releases guest drives and queues. These same ISO
# statements unlink the corresponding window from the host task list.
end_task = fn("Kernel/KTask", "TaskEnd")
end_task = (
    "static void detachTerminal(CTask *task) {\n"
    + end_task[
        end_task.index("  if (sys_focus_task==task)") : end_task.index(
            "    if (!Gs->num)"
        )
    ]
    + "    sys_focus_task=NULL;\n  }\n"
    + end_task[
        end_task.index("  TaskQueRem(task);") : end_task.index(
            "  LBtr(&task->srv_ctrl.flags"
        )
    ]
    + "}\n"
)
save("taskend", end_task)
exec(Path("lex.py").read_text())
exec(Path("lexparse.py").read_text())
red = "Kernel/BlkDev/FileSysRedSea"
s = fn(red, "RedSeaFileFind")
s = (
    s[: s.index("  U8 dname")]
    + """
  I64 ch;
  Bool res=FALSE;
  U8 *dname=name;
  ptr=(CDirEntry*)(volume+cur_dir_clus*512);
  CDirEntry*end=ptr+ptr->size/64;
"""
    + s[s.index("      while (TRUE)") : s.index("rsff_done:")]
    + """rsff_done:return res;}\n"""
)
s = (
    s.replace("fuf_flags=0", "fuf_flags")
    .replace("while (TRUE)", "while (ptr<end)")
    .replace("ptr(U8 *)+=CDIR_SIZE", "ptr++")
    .replace("MemCpy(&_res->attr,&ptr->attr,CDIR_SIZE);", "*_res=*ptr;")
)
# Run the same lookup on archives only after their complete directory
# structure and extent ownership have been checked against their length.
save("isofind", s.replace("Bool RedSeaFileFind(CDrv *dv,", "static Bool isoFind(U8 *image,")
     .replace("volume+cur_dir_clus", "image+cur_dir_clus"))
r = fn(red, "RedSeaFileRead")
s += (
    r[: r.index("  DrvChk")]
    + r[r.index("      cur_dir_clus=") : r.index("      DrvUnlock")]
    + " return buf; }"
)
s = (
    s.replace("Name2DirClus(dv,cur_dir)", "dv->dir")
    .replace("MAlloc(blk_cnt<<BLK_SIZE_BITS+1)", "readbuf")
    .replace(
        "c=BlkRead(dv,buf,c,blk_cnt);",
        "if(c+blk_cnt>dv->size+dv->drv_offset || de.size>=sizeof readbuf)return NULL; memcpy(buf,volume+c*512,de.size);",
    )
    .replace("FileAttr(de.name,de.attr)", "de.attr")
)
# Both volumes use the same validated contiguous directory layout.
save("redsea", s.replace("volume+", "driveBytes(dv)+"))
