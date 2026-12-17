"""Adapt screen geometry and the write side of RedSea to the page."""


def pixel_coverage(s):
    # Inline the same clipped rank lookup as the mounted GrAsm.HC
    # IsPixCovered0. Only inline the side-effect-free coordinates below.
    import re
    def inline(match):
        x,y=match.groups()
        if y=="y+j": y="(y+j)"
        cell=f"(({y}>>3)*TEXT_COLS+({x}>>3))"
        return (f"(TaskValidate(win_task) && {x}>=0 && ({x}>>3)<TEXT_COLS && "
                f"{y}>=0 && ({y}>>3)<TEXT_ROWS && "
                f"PortBuffer(gr.win_z_buf,({cell}+1)*2,FALSE) && "
                f"(win_task->win_z_num&65535)<gr.win_z_buf[{cell}])")
    s,n=re.subn(r"IsPixCovered0\(win_task,(x\d?|k1),(y\d?|y\+j)\)",inline,s)
    assert n and "IsPixCovered0" not in s
    return s


def span_pixels(f,s):
    # An opaque alias may refer to page-owned storage. Keep the source
    # ray, depth, color, collision, dither and raster loops in HolyC.
    x,y={"GrHLine":("x1","y"),"GrVLine":("x","y1")}.get(f.name,("x3","y3"))
    access=f"PortPixel(dc,{x},{y},"
    s=pixel_coverage(s)
    for old in ("dst2=dc->body+d;", "dst=dst2+x3;", "dst=dc->body+d;"):
        s=s.replace(old,"")
    s=(s.replace("c=*dst;", "c="+access+"0);")
        .replace("c2=*dst;", "c2="+access+"0);")
        .replace("*dst=c;",access+"2,c);")
        .replace("*dst^=c;",access+"2,"+access+"0)^c);"))
    assert "dc->body" not in s and "=*dst" not in s and "*dst=" not in s
    return s


def bitmap_words(f,s):
    # A CDC can alias private storage. Keep byte indices for collision
    # tests and I64 word indices for the original mask/shift loops.
    import re
    s=re.sub(r"\breg ","",s)
    if f.name=="GrPutChar":
        s=pixel_coverage(s)
        s=s.replace("U8 *src,*dst,*font_ptr;", "U8 *src,*font_ptr; U8 glyph[10]; I64 dst;")
        # A left clip already advanced past the discarded columns.
        # Align the first word to this row, never the preceding row.
        s=s.replace("src=font_ptr;\n\t  if (bit_shift)","src=font_ptr;\n\t  if (bit_shift && !w1)")
        # The U16 alignment reads straddle the current font row. Pad
        # both edges so glyphs 0 and 255 never touch adjacent data.
        s=s.replace("font_ptr=&text.font(U8 *)[FONT_HEIGHT*ch+h1];",
                    "glyph[0]=glyph[9]=0; MemCpy(glyph+1,&text.font[ch],8); font_ptr=glyph+1+h1;")
    if f.name=="GrBlot":
        s=(s.replace("U8 *dst,*src;", "I64 dst,src;")
            .replace("src=img->body+kk&~7;","src=kk>>3;")
            .replace("img->body[k+i]", "PortPixel(img,k+i,0,6)")
            .replace("*src(U64 *)++", "PortPixel(img,src++,0,4)(U64)")
            .replace("*src(I64 *)++", "PortPixel(img,src++,0,4)")
            .replace("*src(I64 *)", "PortPixel(img,src,0,4)")
            .replace("src(I64 *)++", "src++")
            .replace("dc->depth_buf=NULL;", "if(db)PortPixel(dc,0,0,3,0);")
            .replace("dc->depth_buf=db;", "if(db)PortPixel(dc,0,0,3,db);"))
    s=(s.replace("U8 *dst;", "I64 dst;")
        .replace("dc->body[k1+i]", "PortPixel(dc,k1+i,0,6)")
        .replace("dst(I64 *)=dc->body+kk1&~7;", "dst=kk1>>3;")
        .replace("dst=dc->body+kk1&~7;", "dst=kk1>>3;")
        .replace("dst+=dc->width_internal;", "dst+=dc->width_internal>>3;"))
    read="PortPixel(dc,dst,0,4)"
    def store(m):
        advance,xor,rhs=m.groups()
        if xor: rhs=read+"^("+rhs+")"
        statement="PortPixel(dc,dst,0,5,"+rhs+");"
        return "{"+statement+" dst++;}" if advance else statement
    s,n=re.subn(r"\*dst\(I64 \*\)(\+\+)?(\^?)=([^;]*);",store,s)
    s=s.replace("*dst(I64 *)",read).replace("dst(I64 *)++","dst++")
    assert n and "->body" not in s and "dst(I64" not in s
    return s


def sprite_plot(s):
    # Keep the ISO switch and cursor. Verify variable-length records
    # before multiplying their sizes or following any payload pointers.
    s=s.replace("  CSprite *tmpg=", "  if(!PortPixel(0,elems,just_one_elem,8))return;\n  CSprite *tmpg=")
    # The host DC stores symmetry as six scalars, not a packed CGrSym.
    fields=("sx","sy","sz","snx","sny","snz")
    s=s.replace("MemCpy(&old_sym,&dc->sym,sizeof(CGrSym));",
                "".join(f"old_sym.{k}=dc->sym.{k};" for k in fields))
    s=s.replace("MemCpy(&dc->sym,&old_sym,sizeof(CGrSym));",
                "".join(f"dc->sym.{k}=old_sym.{k};" for k in fields))
    # The bitmap element supplies pixels and dimensions; DCNew owns
    # its padded row allocation and DCDel releases that temporary DC.
    i=s.index("img=CAlloc(sizeof(CDC));")
    j=s.index("GrBlot3(dc,",i)
    s=s[:i]+"""img=DCNew(tmpg->pwhu.width,tmpg->pwhu.height);
        if(!img)break;
        MemCpy(img->body,&tmpg->pwhu.u,img->width_internal*img->height);
        """+s[j:]
    return s.replace("Free(img);","DCDel(img);")


def adapt(f, s):
    if f.path=="Adam/Gr/GrSpritePlot.HC" and f.name=="Sprite3":
        return sprite_plot(s)
    if f.path=="Adam/Gr/GrSpritePlot.HC" and f.name=="SpriteExtents":
        # Signed bounds on the compositor's reusable measurement surface
        # need neither a temporary positive origin nor a huge allocation.
        a=s.index("  CDC *dc=")
        b=s.index("  if (min_x)")
        return s[:a]+"""  CDC *dc=PortPixel(0,0,0,7);
  DCExtentsInit(dc);
  Sprite3(dc,0,0,0,elems);
"""+s[b:].replace("  DCDel(dc);","")
    if f.path=="Adam/Gr/GrBitMap.HC" and f.name in ("GrBlot","GrRect","GrPutChar"):
        return bitmap_words(f,s)
    if f.path=="Adam/Gr/GrPrimatives.HC" and f.name=="GrPlot":
        # Temporarily detach the depth plane without changing whether
        # the device owns or borrows it. No yield occurs in this loop.
        return (pixel_coverage(s).replace("dc->depth_buf=NULL;", "if(db)PortPixel(dc,0,0,3,0);")
                .replace("dc->depth_buf=db;", "if(db)PortPixel(dc,0,0,3,db);"))
    if f.path=="Adam/Gr/GrPrimatives.HC" and f.name in ("GrPlot1","GrPeek","GrLinePlot0"):
        return pixel_coverage(s)
    if f.path=="Adam/Gr/GrBitMap.HC" and f.name in ("GrRayLen","GrRayLenMinus","GrHLine","GrVLine"):
        return span_pixels(f,s)
    if f.path=="Adam/Gr/GrBitMap.HC" and f.name=="GrPeek0":
        return s.replace("dc->body[dc->width_internal*y+x]","PortPixel(dc,x,y,0)")
    if f.path=="Adam/Gr/GrBitMap.HC" and f.name=="GrPlot0":
        # Preserve the depth, nearest, bounds, dither and raster operations
        # in the original procedure. The surface may be a private alias,
        # so check the row before touching the Z array and transfer a byte
        # without handing the compositor buffer to arbitrary guest code.
        return (s.replace("  U8 *dst;", "  if(!PortPixel(dc,x,y,1))return FALSE;")
                 .replace("  dst=dc->body+d;", "")
                 .replace("*dst=color.c0.color;", "PortPixel(dc,x,y,2,color.c0.color);")
                 .replace("c=*dst;", "c=PortPixel(dc,x,y,0);")
                 .replace("*dst^=color.c0.color;", "PortPixel(dc,x,y,2,PortPixel(dc,x,y,0)^color.c0.color);"))
    if f.path == "Adam/TaskSettings.HC" and f.name == "SettingsPop":
        # There is no concurrent screen copy in the page. Publish the
        # restored stacking order between the original two passes. Do
        # not suspend a nested caller for a vertical retrace.
        assert s.count("Refresh(,TRUE);") == 1
        return s.replace("Refresh(,TRUE);", "WinZBufUpdate;")
    if f.path=="Adam/Win.HC" and f.name=="WinFocus":
        # Publish the assignment before the V5.03 WinToTop call. The page
        # owns sys_focus_task and also reads it for keyboard dispatch.
        return s.replace("WinToTop(sys_focus_task=task);", "PortScreen(9,task);WinToTop(task);")
    if f.path=="Adam/Win.HC" and f.name=="WinToTop":
        # The live scheduler shares the packed CTask ring with the window
        # order. Apply the source's manipulation first, then publish one
        # complete, validated permutation to the private compositor list.
        return (s.replace("CTask *task1;", "CTask *task1,*focus=NULL;")
                 .replace("  if (!TaskValidate(task) || task->gs->num)",
                          "  if (!PortWindowStack(task,FALSE) || !TaskValidate(task) || task->gs->num)")
                 .replace("sys_focus_task=task;", "focus=task;")
                 .replace("while (task1!=&task->next_child_task)",
                          "while (task1 && task1(U8 *)+offset(CTask.next_sibling_task)!=&task->next_child_task)")
                 .replace("  if (res && update_z_buf)",
                          "  if(!PortWindowStack(focus,TRUE))return 0;\n  if (res && update_z_buf)"))
    if f.path == "Adam/Ctrls/CtrlsA.HC" and f.name == "DrawCtrls":
        # A border control temporarily expands the window on all four
        # sides. Let the control's existing alias address the extra cells.
        s = s.replace(
            "WinDerivedValsUpdate(task);",
            "WinDerivedValsUpdate(task);PortWindowSync(task,FALSE,dc);",
        )
    if f.path == "Kernel/KTask.HC" and f.name == "TaskDerivedValsUpdate":
        # The control list belongs to this task. Serialize its updates with
        # window changes, then publish cell and pixel geometry to the compositor.
        a = s.index("  if (fp_update_ctrls)")
        b = s.index("  LBtr(&task->task_flags", a)
        s = s[:a] + """  if(task->next_ctrl && task->next_ctrl!=&task->next_ctrl)
    CtrlsUpdate(task);
  PortWindowSync(task,update_z_buf);
""" + s[b:]
        s = s.replace(
            "  while (LBts(&task->task_flags,TASKf_TASK_LOCK))\n    PAUSE",
            "  if(!TaskValidate(task)||LBts(&task->task_flags,TASKf_TASK_LOCK))return;",
        )
    if f.path == "Kernel/BlkDev/DskCopy.HC" and f.name == "Del":
        # Match the VFAT path and release the exact record on this drive.
        s = s[:s.index("      case FSt_FAT32:")] + """
      case FSt_FAT32:
        res=PortReleaseRecord(dirc->dv,Name2DirClus(dirc->dv,Fs->cur_dir),-1,dirc->mask,Fs->cur_dir);
        break;
""" + s[s.index("      default:") :]
    if f.path == "Kernel/BlkDev/FileSysRedSea.HC" and f.name == "RedSeaFilesDel":
        # Use the directory header to size a bounded buffer. Keep pointers
        # inside their allocations even for the first record. Directory
        # scans and pattern matching remain in ISO code. Only commit through
        # the drive boundary, after checking the original record.
        a = s.index("  Bool unlock_break;")
        b = s.index("    while (TRUE)")
        s = s[:a] + """  I64 length,skip=offset(CDirEntry.start);
  cur_dir_clus=Name2DirClus(dv,cur_dir);
  if(!cur_dir_clus)return 0;
  buf2=MAlloc(BLK_SIZE+skip);
  if(!buf2)return 0;
  if(!BlkRead(dv,&buf2->start,cur_dir_clus,1)){Free(buf2);return 0;}
  length=buf2->size;
  Free(buf2);
  if(length<BLK_SIZE || length>0x2000000 || length&(BLK_SIZE-1))return 0;
  buf=MAlloc(length+skip);
  if(!buf)return 0;
  if(!BlkRead(dv,&buf->start,cur_dir_clus,length>>BLK_SIZE_BITS)){
    Free(buf);return 0;
  }
  ptr=buf;
""" + s[b:]
        s = s.replace("    while (TRUE)", "    while (j*BLK_SIZE+i*CDIR_SIZE<length)")
        a = s.index("if (!(ptr->attr & RS_ATTR_DIR)) res++;")
        b = s.index("      }\n      ptr(U8 *)+=CDIR_SIZE;", a)
        s = (
            s[:a]
            + """if (PortReleaseRecord(dv,cur_dir_clus,j*n+i,&ptr->start,cur_dir)) {
          if (!(ptr->attr & RS_ATTR_DIR)) res++;
          if (print_msg)
            "Del %s\\n",ptr->name;
        }
"""
            + s[b:]
        )
        s = s.replace("ptr(U8 *)+=CDIR_SIZE;", "ptr=ptr(U8 *)+CDIR_SIZE;")
        s = s[: s.index("    DrvUnlock(dv);")] + "  return res;\n}"
    return s
