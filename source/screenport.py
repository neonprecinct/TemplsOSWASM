"""Lower the WinMgr desktop pass to its packed browser task ring."""


def wallpaper(s):
    # The page has one cooperative task ring and one combined memory
    # pool. There is no host stack introspection or CPU idle counter.
    # Refresh on the browser's status sample instead of an IRQ counter.
    s = s.replace("TEXT_ROWS", "text.rows")
    s = s[:s.index("  CHashTable *old_hash")] + s[s.index("  CCPU *c;"):]
    s = s.replace("  CDateStruct ds;", "")
    s = s[:s.index("  if (sys_data_bp)")] + s[s.index("  } else {")+10:]
    s = s.replace("  }\n  TextPrint(Fs,0,l--", "  TextPrint(Fs,0,l--", 1)
    s = s[:s.index("    if (winmgr.t->")] + s[s.index("    task=c->seth_task;"):]
    s = s[:s.index("      if (!(winmgr.updates&31))")] + s[s.index("wpd->alloced_u8s="):]
    s = s.replace("      }\n      TextPrint", "      TextPrint")
    s = s.replace("%010X %010X/%010X %04X:", "%010X/%010X %04X:")
    s = s.replace("task->task_title,task,j,", "task->task_title,task,")
    s = s[:s.index("    TextPrint(Fs,0,l--,BLUE<<4+WHITE,\"CPU")] + s[s.index("  }\n  TextPrint(Fs,0,l--,BLUE<<4+WHITE,\n\t"): ]
    s = s.replace("UnusedStk_\x1f", "")
    s = s[:s.index("  if (!(winmgr.updates")] + "  {\n    i=pageFree;\n" + s[s.index("    StrPrint(wall->top_line"): ]
    s = s.replace("ds.", "pageClock.").replace('\x1fCPU"', '"')
    s = s[:s.index("  for (i=0;",s.index("  if (scrncast.record)"))] + s[s.index("  st=ScanCode2KeyName"):]
    s = s.replace("st=ScanCode2KeyName(kbd.last_down_scan_code);", "st=pageKey;")
    s = s.replace("80-18", "text.cols-18")
    return s[:s.index("  Free(st);")]+"}"


def adapt(f, s):
    if f.path=="Adam/Gr/GrPalette.HC" and f.name in ("GrPaletteColorSet","GrPaletteColorGet"):
        # Apply the same indexed-color boundary as mounted source, before
        # the generic AOT pass has stripped the interrupt state operations.
        import paletteport
        code=paletteport.adapt(f.head+"\n"+f.body,1)
        return code[code.index("{"):]
    if f.path == "Adam/Gr/GrInitB.HC" and f.name == "WinZBufFill":
        # The compositor owns the read-only rank buffer. Submit a checked
        # span after the source's clipping and border calculations.
        a=s.index("MemSetU16(gr.win_z_buf")
        b=s.index(";",a)
        return s[:a]+"PortScreen(30,task,y*TEXT_COLS+l,w,task->win_z_num)"+s[b:]
    if f.path == "Adam/Gr/GrInitB.HC" and f.name == "WinZBufUpdate":
        # TASK_SLOTS is under 64. Accumulate the set locally in one word
        # and publish it only once all screen cells have been examined.
        a=s.index("    MemSet(gr.win_uncovered_bitmap")
        b=s.index("    for (ptr=gr.win_z_buf")
        return ((s[:a]+s[b:]).replace("I64 i,z=1;","I64 i,z=1,left=64; U64 visible=0;")
                 .replace("z<0x10000","z<64 && --left")
                 .replace("Bts(gr.win_uncovered_bitmap,*ptr++);",
                          "visible|=1<<*ptr++;\n    PortScreen(31,visible);"))
    if f.name in ("GrInit2", "GrSetUpTables", "GrPaletteIndicesSet"):
        from layouts import extract_layouts
        constants = extract_layouts()[1]
        if f.name == "GrInit2":
            # The compositor owns the resizable text, image and window
            # buffers. Start with the already-zeroed packed CGrGlbls and
            # preserve the hooks installed by the desktop at boot.
            s = ("{\n  if(gr.sprite_hash)return;\n" +
                 s[s.index("  gr.sprite_hash="):s.index("  gr.text_base=")] + "}")
            return (s.replace("  fp_set_std_palette=&PaletteSetStd;", "")
                    .replace("SPHT_ELEM_CODE", str(constants["SPHT_ELEM_CODE"])))
        if f.name == "GrPaletteIndicesSet":
            # Fill one canvas RGBA entry from each same-index color.
            return ("{\n  I64 i;\n" +
                    s[s.index("  for (i=0;"):s.index("    OutU8(VGAP_ATTR_INDEX,i);")]
                    .replace("COLORS_NUM", str(constants["COLORS_NUM"])) +
                    "    PortScreen(11,i);\n  }\n}")
        # Keep the two byte-expansion tables and the zoom bit replicator.
        # The four brush banks use native opaque CDC handles. The initial
        # empty indexed canvas needs neither hardware probing nor clearing.
        s = (s[:s.index("  for (i=0;i<GR_PEN_BRUSHES_NUM")] +
             "  PortScreen(10,0);\n" + s[s.index("  for (i=1;i<=GR_SCRN_ZOOM_MAX"):])
        return (s.replace("  k=0;", "  if(gr.scrn_zoom_tables[1])return;\n  k=0;", 1)
                .replace("GR_SCRN_ZOOM_MAX", str(constants["GR_SCRN_ZOOM_MAX"]))
                .replace("Bt(&i,j)", "i&(1<<j)").replace("Bt(&j,k)", "j&(1<<k)")
                .replace("Bts(&m,l+k*i);", "m|=1<<(l+k*i);")
                .replace("m.u8[l]", "(m>>(8*l))&255"))
    if f.path == "Adam/AMouse.HC" and f.name == "DrawGrabMs":
        import re
        return re.sub(r'\$IB,"<\d+>",BI=(\d+)\$', r"grabImage\1", s)
    if f.path == "Adam/Win.HC" and f.name == "WinRefocus":
        # A focus-pointer assignment in WinRefocus preserves stack order.
        return s.replace("sys_focus_task=task;", "PortScreen(9,task);")
    if f.path == "Adam/WinMgr.HC" and f.name == "WinMgrTask":
        # Cooperative walks cannot be interrupted between yields. The
        # screen CDC already obtains its owner from Fs through gxOwner.
        assert s.count("SetRFlags(old_flags);")==6 and s.count("gr.dc->win_task=Fs;")==1
        return (s.replace("\tCLI\n","\n").replace("SetRFlags(old_flags);","")
                 .replace("old_flags=GetRFlags;","old_flags=0;")
                 .replace("gr.dc->win_task=Fs;",""))
    if f.path == "Adam/WinMgr.HC" and f.name == "WinQueIPMsgs":
        # The source's CD3I64 static lives in GuestWorld.
        return s.replace("static CD3I64 single_ms={0,0,0};", "")
    if f.path == "Adam/WinMgr.HC" and f.name == "WinCalcIdles":
        # Only one cooperative processor. Keep the measured slot in a
        # scalar instead of allocating a processor array on every frame.
        return (s.replace("idle_pt_hits[MP_PROCESSORS_NUM]", "idle_sample")
                 .replace("    idle_pt_hits[i]=", "    idle_sample=")
                 .replace("k=idle_pt_hits[i]-", "k=idle_sample-")
                 .replace("last_idle_pt_hits[i]=idle_pt_hits[i]", "last_idle_pt_hits[i]=idle_sample"))
    if f.path == "Adam/WinMgr.HC" and f.name == "WinMgrSleep":
        import re
        from pathlib import Path
        kernel = Path("T/Kernel/KernelA.HH").read_text("latin1")
        period = re.search(r"(?m)^#define WINMGR_PERIOD\s+(\S+)", kernel)[1]
        # The browser samples WinCalcIdles between events. The device owns its DC, so
        # refresh a recording snapshot by copying the device itself.
        s = s.replace("WINMGR_PERIOD", period).replace("  WinCalcIdles;", "")
        s = s.replace("Free(scrncast.dc->body);", "DCDel(scrncast.dc);")
        return s.replace("scrncast.dc->body=MAllocIdent(scrncast.dc2_alias->body);",
                         "scrncast.dc=DCCopy(scrncast.dc2_alias);")
    # A bad pull-down can raise LexExcept halfway through construction.
    # The caller still receives the exception, after each owner frees its
    # unlinked child, complete siblings, compiler control and source text.
    if f.path == "Adam/Menu.HC" and f.name == "MenuNewSub":
        return (s.replace("  if (cc->token==TK_IDENT)", "  try {\n  if (cc->token==TK_IDENT)")
                .replace("  return tmpme;", "  } catch {MenuDelSub(tmpme);}"
                         "\n  return tmpme;"))
    if f.path == "Adam/Menu.HC" and f.name == "MenuNew":
        return (s.replace("  CMenu *m;", "  CMenu *m=NULL;")
                .replace("  Lex(cc);", "  try {\n  Lex(cc);")
                .replace("  CmpCtrlDel(cc);", "  } catch {MenuDel(m);CmpCtrlDel(cc);}"
                         "\n  CmpCtrlDel(cc);"))
    if f.path == "Adam/Menu.HC" and f.name == "MenuFile":
        return s.replace("  m=MenuNew(st,flags,task);",
                         "  try {m=MenuNew(st,flags,task);} catch {Free(st);}")
    if f.path == "Adam/Menu.HC" and f.name == "DrawMenu":
        return s.replace("GR_WIDTH", "PortScreen(6,0)")
    if f.path == "Adam/WinMgr.HC" and f.name == "WinKeyNavMenu":
        # One cursor event per browser turn. Keep the original navigation
        # and clipping. The page owns the saved pointer and the release.
        import re
        move = s[s.index("      if (Bt(kbd.down_bitmap,SC_CURSOR_LEFT)") :
                 s.index("      WinMgrSleep(TRUE);\n      if (!sys_cur_submenu_entry)")]
        move = re.sub(r" *while \(Bt\(kbd.down_bitmap,SC_CURSOR_.*\n\s+WinMgrSleep\(TRUE\);", "", move)
        move = move.replace("GR_WIDTH", "PortScreen(6,0)").replace("GR_HEIGHT", "PortScreen(7,0)")
        return (s[:s.index("  if (Bt(kbd.down_bitmap,SC_GUI)")] +
                "  if (!focus || !(m=focus->cur_menu)) return FALSE;\n"
                "  new_pos.x=ms.pos.x; new_pos.y=ms.pos.y;\n" +
                move + "  return TRUE;\n}")

    if f.path == "Adam/WallPaper.HC":
        if f.name == "WallPaper":
            return wallpaper(s)
        return s.replace('$IB,"<1>",BI=1$', "pageTerm")
    if f.path == "Kernel/SerialDev/Mouse.HC" and f.name == "MsUpdate":
        # Keep graphics programs on their original 640x480 surface.
        # Desktop file drags use the whole browser grid.
        a = s.index("  ms.pos.x=ClampI64")
        b = s.index("  ms.pos_text.x=", a)
        desktop = s[a:b].replace("GR_WIDTH", "PortScreen(6,0)").replace(
            "GR_HEIGHT", "PortScreen(7,0)"
        )
        return s[:a] + "  if(PortScreen(8,0)){\n" + desktop + "  }else{\n" + s[a:b] + "}\n" + s[b:]
    if f.path == "Adam/Win.HC" and f.name == "DrawMs":
        # One event loop owns the input sample. Only the graphics branch
        # applies here, and the source calls the current HolyC function.
        return (
            s[: s.index("  PUSHFD")]
            + s[s.index("  x=ms.pos.x;") : s.index("  POPFD")]
            + "  if (ms.show) {\n"
            + s[s.index("      if (gr.fp_draw_ms)") : s.rindex("    }")]
            + "  }\n}"
        )
    if f.path == "Adam/Win.HC" and f.name == "WinFinalUpdate":
        # The retained document layer paints the menu.
        return (
            s[: s.index("  if (winmgr.show_menu)")].replace(
                "if (ms_grid.show)",
                "if (ms_grid.show && ms_grid.x>=1 && ms_grid.y>=1 && ms_grid.x_offset>=0 && ms_grid.y_offset>=0)",
            )
            + s[s.index("  DrawMs(dc);") :]
        )
    if f.path == "Kernel/KeyDev.HC" and f.name == "KeyDevInit":
        from pathlib import Path

        original = Path("T/Adam/Gr/GrEnd.HC").read_text("latin1")
        registration = original[
            original.index("CtrlAltCBSet('Z'") : original.index("U0 Scrn2Clip")
        ]
        return s[: s.rindex("}")] + registration + "}"
    if f.path == "Adam/Gr/GrDC.HC" and f.name == "DCScrnCapture":
        import displaypath
        return displaypath.capture(s)
    if f.path != "Adam/Gr/GrScrn.HC":
        return s
    if f.name in ("GrZoomInScrn","GrUpdateVGAGraphics"):
        import displaypath
        return displaypath.scale(s) if f.name == "GrZoomInScrn" else displaypath.present(s)
    if f.name == "GrUpdateTextModeText":
        return raw_text_plane(s)
    if f.name in ("GrUpdateTextBG", "GrUpdateTextFG"):
        return text_plane(s, f.name == "GrUpdateTextBG")
    if f.name == "GrFixZoomScale":
        return s.replace("GR_WIDTH", "PortScreen(6,0)").replace(
            "GR_HEIGHT", "PortScreen(7,0)"
        )
    if f.name == "GrScaleZoom":
        # Logical pointer samples are mapped before desktop hit testing.
        # Keep local ms.scale and ms.offset available to graphics programs.
        return (
            (s[: s.index("  s/=")] + s[s.index("  gr.sx=") :])
            .replace("gr.zoomed_dc->width", "PortScreen(6,0)")
            .replace("gr.zoomed_dc->height", "PortScreen(7,0)")
        )
    if f.name == "GrUpdateScrn":
        # A common color-indexed buffer replaces the split text and bit
        # planes. Render the retained text and image layers after the walk.
        return (
            "{\n"
            + s[s.rindex("    GrUpdateTasks;") : s.index("    DCBlotColor8(")]
            + "    PortScreen(5,Fs);\n}"
        )
    if f.name in ("GrUpdateTaskWin", "GrUpdateTaskODEs"):
        # A page cannot block for three seconds or flush a VGA device.
        # The ISO exception paths still inhibit the failing operation.
        s = s.replace("Sleep(3000);", "").replace("VGAFlush;", "")
    if f.name == "GrUpdateTaskWin":
        # TextBorder and TextRect write to the retained desktop, whereas
        # their ordinary guest API writes the application's text layer.
        # The native terminal's CDoc and the JIT table stay host-private.
        s = s.replace("  CDC *dc;\n  CD3I64 saved_scroll;", "")
        s = s[: s.index("      TextBorder(")] + """      PortScreen(0,task);
    PortScreen(1,task);
""" + s[s.index("    if (task==sys_winmgr_task)") :]
        s = s.replace(
            "if (gr.fp_wall_paper)\n\t(*gr.fp_wall_paper)(task);", "PortScreen(2,task);"
        )
        s = s.replace("DocUpdateTaskDocs(task);", "PortScreen(3,task);")
        a = s.index("      if (task->draw_it)")
        # DCAlias, the callback, controls and DCDel are emitted from this
        # same source by graphics.py for the local graphics child window.
        s = s[:a] + """      if (task->draw_it)
        PortScreen(4,task);
""" + s[s.index("    }\n  } catch", a) :]
    if f.name == "GrUpdateTasks":
        # Only a single cooperative ring exists in the browser. Keep
        # both walks and the task validation after each operation.
        s = s.replace(
            "task1=task=cpu_structs[i].seth_task;", "task1=task=sys_winmgr_task;"
        )
        s = s.replace(
            "GrUpdateTaskODEs(task);", "if (task->next_ode)" " GrUpdateTaskODEs(task);"
        )
        # This compositor has no hardware idle counter. The browser uses
        # the configured ODE budget instead of adapting it to an idle CPU.
        s = (
            s[: s.index("  ode_alloced_factor=")]
            + s[s.index("  sys_task_being_scrn_updated=NULL;") :]
        )
        s = s.replace('Dbg("Exception in WinMgr");', "")
    return s


def text_plane(s, background):
    """Retarget GrScrn's cell loops to a resizable retained pixel surface."""
    import re
    # Private desktop cells carry document links and resolved colors.
    # Guest cells keep all 32 original bits. The active target supplies
    # the grid size and pan for these two passes, even on odd widths.
    head = """{
  I64 src=0,i,j,cur_ch,attr,span,w4=0,row,col;
  I64 num_cols=PortScreen(12,0),num_rows=PortScreen(12,1),cols=num_cols;
  I64 px=PortScreen(12,2),py=PortScreen(12,3);
  Bool blink_flag=PortScreen(12,4);
"""
    for axis, field, step in (("x", "col", 5), ("y", "row", 6)):
        # src is a cell index. Instead of advancing an untyped dst pointer,
        # the raster primitive derives the pixel position from that index.
        begin=s.index(f"  if (gr.pan_text_{axis}||gr.hide_{field})")
        clip=s[begin:s.index("      src+=",begin)]
        clip=clip.replace(f"gr.pan_text_{axis}",f"p{axis}").replace(
            f"gr.hide_{field}", f"PortScreen(12,{step})"
        )
        head+=clip
        head+="      src+=j;\n    }\n    w4=j;\n  }\n" if axis=="x" else (
            "      src+=cols*j;\n    }\n  }\n")
    # Advance past an unchanged run in one call. The low word holds the
    # first cell to be painted. Never skip over the end of a clipped row.
    loop=s[s.index("  for (row=num_rows;"):s.index("      cur_ch=*src++")]
    loop=loop.replace("for (col=num_cols;col--;)","for (col=num_cols;col>0;)") + """
      span=PortScreen(13,src,col);
      j=span>>32;
      col-=j;
      src+=j;
      if(!col)break;
      cur_ch=span&0xFFFFFFFF;
      col--;
      attr=(cur_ch>>8)&255;
"""
    # Retain the source attribute operations. Use a scalar for the byte
    # slice so a cell doesn't need an addressable stack slot.
    attrs=s[s.index("      if (cur_ch & ("):s.index(
        "      c=gr.to_8_colors" if background else "      if (i=cur_ch.u16"
    )].replace("cur_ch.u8[1]","attr")
    attrs=attrs.replace("attr=attr<<4+attr>>4;", "attr=(attr<<4+attr>>4)&255;")
    if background:
        paint="      PortScreen(14,src,attr,px,py);\n"
    else:
        # The two signed five-bit offsets are independent. Don't allow
        # horizontal carry or a negative pan to wrap into the next row.
        offset=s[s.index("      if (i=cur_ch.u16"):s.index("\ti=w1*i+j;")]
        offset=re.sub(r"i=cur_ch.u16.*?\) \{","i=(cur_ch>>16)&0x3FF) {",offset)
        paint="      j=0;\n"+offset+"""      }
      PortScreen(15,src,cur_ch&0x800000FF,attr,px+j,py+i);
"""
    return head+loop+attrs+paint+"      src++;\n    }\n    src+=w4;\n  }\n}"


def raw_text_plane(s):
    """Run the V5.03 raw attribute and cache passes on 8x8 canvas cells."""
    # The source uses two pointers for a hardware text page and a saved
    # image. One checked glyph store updates pixels and retained cells.
    # Preserve bit 15 because all sixteen background colors are available.
    s = s[:s.index("  U32 *src=")] + """  I64 src=0,cur_ch,skip,span,i=PortScreen(16,0);
  Bool blink_flag=PortScreen(16,2);
  if (PortScreen(16,1)) {
""" + s[s.index("    while (i--)"):]
    s = s.replace("0x7FFF", "0xFFFF")
    s = s.replace("cur_ch=*src++;", "cur_ch=PortScreen(17,src);", 1)
    s = s.replace("*dst++=*dst2++=cur_ch&0xFFFF;", "PortScreen(19,src++,cur_ch&0xFFFF);")
    s = s.replace("cur_ch=*src++;", """span=PortScreen(17,src,i+1);
      skip=span>>32;
      if(skip>i)break;
      i-=skip;
      src+=skip;
      cur_ch=span&0xFFFFFFFF;""")
    s = s[:s.index("      if (*dst2!=cur_ch)")] + """      if (PortScreen(18,src)!=cur_ch)
        PortScreen(19,src,cur_ch);
      src++;
    }
  }
}"""
    assert s.count("cur_ch.u8[1]") == 16 and "vga" not in s.lower()
    return s
