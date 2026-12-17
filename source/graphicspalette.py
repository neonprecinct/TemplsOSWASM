"""Lower the V5.03 palette and the window-related settings stack to indexed RGBA."""


def graphics_palette(ports, lib, calls):
    from layouts import extract_layouts

    layouts, constants = extract_layouts()
    unit = "Adam/Gr/GrPalette"
    src_pal = src(unit)
    out = []

    def get(path, name):
        ports.setdefault(path, []).append(name)
        return fn(path, name)

    for name in ["gr_palette_std", "gr_palette_gray"]:
        s = src_pal[src_pal.index("public CBGR48 " + name) :]
        out.append(
            s[: s.index("};") + 2]
            .replace("public CBGR48", "static U64")
            .replace("COLORS_NUM", "16")
        )
    # Rescale source color components at the original precision. The last
    # step produces packed canvas pixels in linear memory.
    s = get(unit, "GrPaletteColorSet")
    out.append(
        "static void GrPaletteColorSet(I64 color_num,U64 value){if((U64)color_num>=16)return; gxBGR bgr48={.v=value};\n"
    )
    for col, expr in re.findall(r"OutU8\(VGAP_PALETTE_DATA,(bgr48\.(\w)>>10)\);", s):
        out.append(f"gxColors[color_num].{expr}={col};")
    out.append("gxPaletteIndex(color_num);}")
    s = get(unit, "GrPaletteColorGet")
    out.append(
        "static U64 GrPaletteColorGet(I64 color_num){if((U64)color_num>=16)return 0; gxBGR res={0};"
    )
    for channel in re.findall(
        r"res\.(\w)=0xFFFF<<10\*InU8\(VGAP_PALETTE_DATA\)/0xFC00;", s
    ):
        out.append(f"res.{channel}=(0xFFFFu<<10)*gxColors[color_num].{channel}/0xFC00;")
    out.append("return res.v;}")
    for name in ("GrPaletteGet", "GrPaletteSet", "PaletteSetStd"):
        out.append(
            "static "
            + get(unit, name).replace("CBGR48", "U64").replace("COLORS_NUM", "16")
        )
    record = layouts["CTaskSettings"]
    out.append("typedef struct {")
    for key, f in record["fields"].items():
        typ = f["type"]
        typ = (
            "U64"
            if typ.endswith("*") or typ == "CBGR48"
            else "U8" if typ == "Bool" else typ
        )
        out.append(typ + " " + key + (f'[{f["count"]}]' if f["count"] else "") + ";")
    out.append(
        f'}} GXSettings; _Static_assert(sizeof(GXSettings)=={record["size"]},"CTaskSettings");'
    )
    out.append("static void savedWorkerFrame(U32 frame,I64 child,int song); static I64 checkedWorkerFrame(U8 *p,int field,U32 frame,I64 saved);")
    out.append(f'enum {{ GX_TSF_SAME_SONG={constants["TSF_SAME_SONG"]} }};')
    # The ISO fills the packed settings record, suspends children,
    # captures document flags and links the stack on its owning task.
    # Keep the slot-reuse guard in the worker, outside the guest record.
    out.append("""static GXSettings *gxSettingsPush(CTask *task,I64 flags){
 if(!TaskValidate(task))return NULL;
 U64 q=isoRoutine("SettingsPush",taskPtr(task),flags,0,0,0,0);
 if(!q||q>0xffffffffU||MSize((U8*)(U32)q)!=sizeof(GXSettings))return NULL;
 GXSettings *tmpse=(GXSettings*)(U32)q;
 if(!(flags&GX_TSF_SAME_SONG))
   savedWorkerFrame(q,tmpse->song_task,1);
 savedWorkerFrame(q,tmpse->animate_task,0);
 tmpse->autocomplete=acEnabled;
 return tmpse;}""")
    out.append("""static void gxSettingsPop(CTask *task,I64 flags){
 if(!TaskValidate(task))return;
 U8 *p=(U8*)taskPtr(task);
 U64 q=getWorld(p+OFF_tasks_next_settings,8);
 if(q>0xffffffffU||MSize((U8*)(U32)q)!=sizeof(GXSettings))return;
 GXSettings *tmpse=(GXSettings*)(U32)q;
 tmpse->animate_task=checkedWorkerFrame(p,OFF_tasks_animate_task,q,tmpse->animate_task);
 if(!(flags&GX_TSF_SAME_SONG))
  tmpse->song_task=checkedWorkerFrame(p,OFF_tasks_song_task,q,tmpse->song_task);
 // A temporary draw_it surface belongs to the settings frame. When
 // returning to a text task, restore any drawing that preceded it.
 // Explicit Sprite and DocSprite entries live in the document itself.
 if(J.drawOwner==(U32)p && J.hasBackdrop && !tmpse->draw_it){
   if(J.hasBackdrop==1) memcpy(demo.body,gxBackdrop,sizeof gxBackdrop);
   else graphicActive=0;
   J.hasBackdrop=0;
   gxOverlayUsed=0;
 }
 // The linked ISO code unlinks and frees the settings, restores
 // directory and callbacks, switches workers and runs both redraws.
 isoRoutine("SettingsPop",(U32)p,flags,0,0,0,0);
 task->text_attr=p[OFF_tasks_text_attr];
 task->border_attr=p[OFF_tasks_border_attr];
 task->title_src=p[OFF_tasks_title_src];
 task->border_src=p[OFF_tasks_border_src];
 task->win_inhibit=getWorld(p+OFF_tasks_win_inhibit,4);
 memcpy(task->task_title,p+OFF_tasks_task_title,sizeof task->task_title-1);
 task->task_title[sizeof task->task_title-1]=0;
 WinZBufUpdate();}""")
    save("graphicspalette", "\n".join(out))
    for id, name, n, m, void in [
        (641, "GrPaletteColorSet", 2, 2, 1),
        (642, "GrPaletteColorGet", 1, 1, 0),
        (643, "GrPaletteGet", 1, 1, 1),
        (644, "GrPaletteSet", 1, 1, 1),
        (645, "PaletteSetStd", 0, 0, 1),
        (646, "WinBorder", 0, 2, 0),
        (647, "SettingsPush", 0, 2, 0),
        (648, "SettingsPop", 0, 2, 1),
    ]:
        lib.append(f'{{"{name}",{id},{n},{m},{void}}},\n')
    calls.append("""
case GX_WAIT_KEY: gxWaiting=1;gxResumeWait=gxKeyActive||anim==2?a:0;gxWaitPC=a;anim=2;
 if(J.drawOwner)svc(GX_DRAW_TASK,0,0,0,0,0,0);
 return 0;
case GX_WAIT_PC:return gxWaitPC;
case 641:case 642:case 643:case 644:case 645:case 646:case 647:case 648:case 649:return gxPaletteService(id,a,b,c);
""")
