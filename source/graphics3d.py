"""Lower GrDC's 32.32 transforms and the original polygon scan converter."""


def graphics3d(ports, lib, calls):
    from layouts import extract_layouts

    _, constants = extract_layouts()
    out = []
    # WinMgrTask ordinarily samples the pointer in nested sleep loops.
    # Emit the original per-axis expressions for discrete browser samples
    # instead. The foreground surface belongs to the focused task.
    mgr = src("Adam/WinMgr").split("//grab scroll", 1)[1].split("goto wmt_start;", 1)[0]
    assert "z=ms.pos.z-task->scroll_z;" in mgr and "task->scroll_z=ms.pos.z-z;" in mgr
    grab = []
    for axis in "xy":
        anchor = re.search(rf"{axis}=(ms\.pos\.{axis}-task->scroll_{axis});", mgr)[1]
        update = re.search(rf"task->scroll_{axis}=([^;]+);", mgr)[1]
        anchor = anchor.replace(f"ms.pos.{axis}", "pos").replace(f"task->scroll_{axis}", "scroll")
        update = update.replace(f"ms.pos.{axis}", "pos").replace(f"-{axis}", "-origin")
        grab.append((anchor, update))
    assert grab[0] == grab[1]
    save("graphicsgrab", f"""
enum {{ GX_SCF_CTRL={constants["SCF_CTRL"]},
       GX_WIF_FOCUS_TASK_GRAB_SCROLL={constants["WIF_FOCUS_TASK_GRAB_SCROLL"]} }};
static I64 gxGrabStart(U64 pos,U64 scroll){{return {grab[0][0]};}}
static I64 gxGrabMove(U64 pos,U64 origin){{return {grab[0][1]};}}
""")

    # WinMgrTask normally suspends inside the held-button loops. Keep
    # the ISO guard, per-button fields, capture bits and wheel expression
    # in one-step form at the browser pointer and wheel entry points.
    controls = src("Adam/WinMgr").split("if (!Bt(&task->win_inhibit,WIf_SELF_CTRLS)", 1)[1]
    controls = controls[:controls.index("my_ms_z=ms.pos.z;")]
    guard = "if (!Bt(&task->win_inhibit,WIf_SELF_CTRLS)" + controls[:controls.index("if (ms.lb")].strip()
    guard = (guard.replace("&task->win_inhibit", "&task_mask")
                  .replace("&sys_focus_task->win_inhibit", "&focus_mask")
                  .replace("WIf_SELF_CTRLS", str(constants["WIf_SELF_CTRLS"]))
                  .replace("WIf_FOCUS_TASK_CTRLS", str(constants["WIf_FOCUS_TASK_CTRLS"])))
    capture = re.findall(r"if \(c->flags&(CTRLF_CAPTURE_\w+_MS)\)", controls)
    clicks = re.findall(r"\(\*c->(\w+_click)\)\(c,ms.pos.x-left,ms.pos.y-top,(\w+)\);", controls)
    assert len(capture)==2 and len(clicks)==8
    for i in (0,4):
        assert clicks[i:i+4] == [(clicks[i][0],down) for down in ("TRUE","FALSE","TRUE","FALSE")]
    wheel,change = re.search(r"\(\*c->(wheel_chg)\)\(c,([^;]+)\);",controls).groups()
    change = change.replace("ms.pos.z","z")
    border = controls[controls.index("if (c->flags&CTRLF_BORDER)"):].split("}",1)[0]+"}"
    border = border.replace("c->flags&CTRLF_BORDER","flags&GX_CTRLF_BORDER")
    save("graphicscontrols", f"""
static int gxControlsEnabled(U8 *owner) {{
  U32 task_mask=getWorld(owner+OFF_tasks_win_inhibit,4),focus_mask=0;
  if (TaskValidate(sys_focus_task))
    focus_mask=getWorld((U8 *)taskPtr(sys_focus_task)+OFF_tasks_win_inhibit,4);
  {guard}
    return TRUE;
  }}
  return FALSE;
}}
static void gxClickControl(U8 *c,I64 flags,int right,int down,int x,int y) {{
  int left=0,top=0;
  {border}
  int member=right?GX_CTRL_{clicks[4][0]}:GX_CTRL_{clicks[0][0]};
  gxControlCall(c,member,4,x-left,y-top,down);
}}
static int gxCaptureBit(int right) {{
  return right?GX_{capture[1]}:GX_{capture[0]};
}}
static void gxWheelControl(U8 *c,U64 z,U64 my_ms_z) {{
  gxControlCall(c,GX_CTRL_{wheel},2,{change},0,0);
}}
""")

    def source(unit, name):
        stem = "Adam/Gr/Gr" + unit
        if name not in ports.setdefault(stem, []):
            ports[stem].append(name)
        return (
            fn(stem, name)
            .replace("dc=gr.dc", "dc")
            .replace("dc=NULL", "dc")
            .replace("(*dc->transform)", "gxTransform")
            .replace("CD3I32", "GXPoint")
        )

    def put(s):
        out.append("static " + s + "\n")

    # GrPlot0's raster operation follows clipping and the depth test. Keep
    # the full byte in every drawing CDC so XOR can restore TRANSPARENT
    # and collision logic can distinguish a white pixel from a hole.
    plot = fn("Adam/Gr/GrBitMap", "GrPlot0")
    # Keep the V5.03 cursor-distance tests before clipping and the depth
    # test. The primary screen uses local coordinates inside its window.
    def locate(body):
        a = body.index("  if (dc->flags & DCF_LOCATE_NEAREST)")
        b = body.index("\n  }", a) + 4
        return (
            body[a:b]
            .replace("dc->cur_", "m->cur_")
            .replace("dc->nearest_dist", "m->nearest_dist")
            .replace("x<=m->cur_x<=x+w", "x<=m->cur_x && m->cur_x<=x+w")
            .replace("y<=m->cur_y<=y+h", "y<=m->cur_y && m->cur_y<=y+h")
            .replace("x+w>>1", "x+(w>>1)")
            .replace("y+h>>1", "y+(h>>1)")
        )
    reset = fn("Adam/Gr/GrSpritePlot", "Sprite3")
    reset = reset[reset.index("  if (dc->flags & DCF_LOCATE_NEAREST)"):reset.index("  while (tmpg->type")]
    reset = reset.replace("dc->nearest_dist=I64_MAX", "gxMeta(dc)->nearest_dist=0x7fffffffffffffffLL")
    # Keep the two original packed color channels. Materialize the
    # destination once in the caller so the same code covers clipped
    # scanlines, points and the leftward/rightward flood-fill passes.
    paint = plot[plot.index("  if (color.c1.rop"):plot.index("  return TRUE;\n}")]
    paint = (
        paint.replace("dst=dc->body+d;", "")
        .replace("switch [color.c0.rop]", "switch (color.c0.rop)")
        .replace("case ROPB_EQU:", "default:\n    case ROPB_EQU:")
        .replace("TRANSPARENT", "255")
        .replace("bkcolor.c0.color", "(U8)m->bkcolor")
        .replace("dc->dither_probability_u16", "m->probability")
        .replace("dc->collision_cnt", "m->collision_cnt")
        .replace("RandU16<", "RandU16()<")
    )
    save("graphicsrop", f"""
static void gxLocate(CDC *dc,I64 x,I64 y){{
  GXDevice *m=gxMeta(dc);
  I64 dist;
{locate(plot)}
}}
static void gxLocateRect(CDC *dc,I64 x,I64 y,I64 w,I64 h){{
  GXDevice *m=gxMeta(dc);
  I64 dist;
{locate(fn("Adam/Gr/GrBitMap","GrRect"))}
}}
static void gxLocateBegin(CDC *dc){{
{reset}}}
#define GX_DCF_NO_TRANSPARENTS {constants["DCF_NO_TRANSPARENTS"]}
#define GX_ROPF_DITHER {constants["ROPF_DITHER"]}
#define ROPB_EQU {constants["ROPB_EQU"]}
#define ROPB_MONO {constants["ROPB_MONO"]}
#define ROPBF_PROBABILITY_DITHER {constants["ROPBF_PROBABILITY_DITHER"]}
#define ROPBF_DITHER {constants["ROPBF_DITHER"]}
#define ROPB_XOR {constants["ROPB_XOR"]}
#define ROPB_COLLISION {constants["ROPB_COLLISION"]}
static Bool gxSpecialInk(U32 ink){{
  U8 op=ink>>8;
  return op==ROPB_XOR||op==ROPB_COLLISION||(ink&0xc0000000U);
}}
static void gxWritePixel(CDC *dc,U8 *dst,I64 x,I64 y){{
  GXDevice *m=gxMeta(dc);
  GXPen color={{.raw=m->ink}};
  color.c0.color=dc->color;
  U8 c;
{paint}}}
""")
    for key in [
        "DCF_TRANSFORMATION",
        "DCF_SCRN_BITMAP",
        "DCF_SYMMETRY",
        "DCF_JUST_MIRROR",
        "ROPF_DITHER",
        "ROPF_PROBABILITY_DITHER",
        "COLORROP_BITS",
        "COLORROP_COLORS_MASK",
        "ROPF_TWO_SIDED",
        "ROPF_HALF_RANGE_COLOR",
    ]:
        out.append(f"#define {key} {constants[key]}\n")
    r = source("DC", "Mat4x4MulXYZ")
    # Use modular products to preserve HolyC fixed-point arithmetic.
    r = re.sub(r"(r\[.*?\])\*", r"(U64)\1*", r)
    for k in "xyz":
        r = r.replace(k + "1=(", k + "1=(I64)(")
    put(r)
    r = source("DC", "Mat4x4IdentEqu").replace(".i32[1]=1;", "=4294967296LL;")
    put(r.replace("  MemSet(r", "  if(!r)return NULL; MemSet(r"))
    put(
        source("DC", "Mat4x4IdentNew")
        .replace("mem_task=NULL", "mem_task")
        .replace("Equ(MAlloc", "Equ((I64*)MAlloc")
    )
    r = source("DC", "Mat4x4NormSqr65536")
    r = re.sub(r"(r\[.*?\])\*", r"(U64)\1*", r).replace("SqrI64((", "SqrI64((I64)(")
    put(r)
    r = source("DC", "DCMat4x4Set")
    put(
        r.replace("if (!dc)   dc=gr.dc;", "")
        .replace("if (!dc)   dc;", "")
        .replace("dc->r", "gxMeta(dc)->r")
    )
    r = source("DC", "DCTransform")
    for x in ["r", "x", "y", "z"]:
        r = r.replace("dc->" + x, "gxMeta(dc)->" + x)
    put(r)
    for name in ["DCSymmetrySet", "DCReflect"]:
        r = source("Math", name).replace("dc->sym.", "gxMeta(dc)->sym.")
        r = re.sub(r"(\w+)\.i32\[1\]", r"(\1>>32)", r)
        r = re.sub(r"\*_(\w)<<32", r"(*_\1*4294967296LL)", r)
        r = re.sub(
            r"([xyz]+2?)>>16\s*-(gxMeta\(dc\)->sym\.s.)<<16", r"(\1>>16)-(\2*65536)", r
        )
        if name == "DCReflect":
            # The original code uses signed wraparound for high products.
            r = r.replace(
                "  I64 x=",
                "  if(*_x < -65535 || *_x > 65535 || *_y < -65535 || *_y > 65535 || *_z < -2147483648LL || *_z > 2147483647)return;\n  I64 x=",
            )
            r = re.sub(r"=d\*(gxMeta\(dc\)->sym\.sn.)>>15", r"=(I64)((U64)d*\1)>>15", r)
            r = r.replace("SqrI64(", "gxDistanceSqr(")
        put(r)
    r = source("DC", "DCDepthBufRst").replace(
        "MemSetU32(dc->depth_buf,I32_MAX", "MemSetU32((U8*)dc->depth_buf,0x7fffffff"
    )
    put(r)
    r = (
        source("DC", "DCDepthBufAlloc")
        .replace("dc->mem_task", "gxOwner(dc)")
        .replace("=MAlloc", "=(I32*)MAlloc")
        .replace("Free(dc->depth_buf);", "if(!gxMeta(dc)->sharedDepth)Free((U8*)dc->depth_buf); gxMeta(dc)->sharedDepth=0;")
    )
    put(r)
    # Geometric conversion works on offscreen device coordinates. Keep
    # original precision, orientation selection and signed span clipping.
    for axis in ("H", "V"):
        primary, secondary = ("x", "y") if axis == "H" else ("y", "x")
        r = source("BitMap", "Gr" + axis + "Line")
        r = r.replace("z1=0", "z1").replace("z2=0", "z2")
        s = r[: r.index("  U8 *dst;")] + "  I32 *db; Bool plot=TRUE;\n"
        s += """  if(dc->flags & DCF_RECORD_EXTENTS) {
    gxRecord(dc,%s,1,1);
    if(gxRecord(dc,%s,1,1))return 0;
  }
""" % (("x1,y", "x2,y") if axis == "H" else ("x,y1", "x,y2"))
        s += r[
            r.index("  if (!dc->depth_buf)") : r.index(
                "  if (dc->flags & DCF_SCRN_BITMAP)"
            )
        ]
        s += r[r.index(f"  if ({secondary}<0) goto gr_done;") : r.index("  j=0;") + 7]
        s += r[
            r.index(f"  if ({primary}1>=dc->") : r.index(
                "  if (dc->flags & DCF_LOCATE_NEAREST)"
            )
        ]
        # For depth spans use the nearest pixel on the clipped segment.
        span = locate(r).replace(
            f"{primary}1<=m->cur_{primary}<={primary}2",
            f"{primary}1<=m->cur_{primary} && m->cur_{primary}<={primary}2",
        ).replace("SqrI64(", "gxSquare(")
        s += "  GXDevice *m=gxMeta(dc);\n" + span + "\n  if(dc->flags & DCF_DONT_DRAW)goto gr_done;\n"
        s += r[
            r.index(f"  while ({primary}1<={primary}2)") : r.index("      if (plot) {")
        ].replace("    if (char_clear) {", "    {")
        s += f"""      if(plot){{ gxWritePixel(dc,dc->body+d,{primary}1,{secondary});res++; }}
    }}
"""
        p = "    d++;" if axis == "H" else "    d+=dc->width_internal;"
        s += (
            r[r.index(p) : r.index("    z+=dz;") + 10]
            + "\n  }\ngr_done:\n  return res;\n}"
        )
        s = (
            s.replace("SwapI64(", "gxSwap(")
            .replace("0<=z.i32[1]<=*db", "0<=(z>>32)&&(z>>32)<=*db")
            .replace("z.i32[1]", "(z>>32)")
            .replace("(z2-z1)<<32/", "(I64)((U64)(z2-z1)<<32)/")
            .replace("z+=i*dz;", "z+=(U64)i*dz;")
            .replace("z=z1<<32;", "z=z1*4294967296LL;")
        )
        s = s.replace(
            "if (!dc->depth_buf)",
            "if (!dc->depth_buf && !gxSpecialInk(gxMeta(dc)->ink))",
        ).replace("I32 *db; Bool plot=TRUE;", "I32 *db; Bool plot=TRUE; z=dz=0;")
        put(s.replace("z+=dz;", "z+=(U64)dz;"))
    r = source("Primatives", "GrFillTri0")
    r = re.sub(
        r"    if \(dc->flags & DCF_SCRN_BITMAP\) \{.*?\n    \}", "", r, flags=re.S
    )
    r = r.replace("CTask *win_task;", "").replace("SwapI64(", "gxSwapPt(")
    r = re.sub(r"(\w+)\.i32\[1\]", r"(\1>>32)", r)
    r = re.sub(r"(\(p\d->\w-p\d->\w\)|p\d->\w)<<32", r"(\1*4294967296LL)", r)
    r = r.replace(
        "  I64 x1,x2,",
        "  if(!gxTriValid(p1,p2,p4))return 0;\n  I64 x1,x2,",
    )
    # Final scanline increments may advance past the signed 32.32 range.
    r = re.sub(r"(z[12])\+=(dz[12]);", r"\1+=(U64)\2;", r)
    put(r)
    put(
        source("Composites", "GrFillPoly3").replace(
            "GrFillTri0(dc,", "gxMeshTriangle(dc,"
        )
    )
    put(source("Composites", "GrRect3"))
    # GrPlot3B ignores pen thickness. GrPlot3 also supports the V5.03
    # recursive reflection, alternate pen masks and thick extent policy.
    put(source("Primatives", "GrPlot3B").replace("GrPlot1(", "gxPlotThin(")
        .replace("dc->db_z", "gxMeta(dc)->db_z"))
    r = source("Primatives", "GrPlot3")
    r = r.replace("CColorROPU32 old_color=dc->color;",
                  "GXPen pen={.raw=gxMeta(dc)->ink}; pen.c0.color=dc->color;")
    r = r.replace("dc->color=old_color;", "").replace("dc->color.", "pen.")
    r = r.replace("dc->thick", "gxThick").replace("dc->brush", "gxMeta(dc)->brush")
    r = r.replace("GrPlot1(", "gxPlotThin(").replace("TRANSPARENT", "255")
    r = r.replace("dc->bkcolor.c0.color", "(U8)gxMeta(dc)->bkcolor")
    r = re.sub(r"dc->(min_[xy]|max_[xy]|cur_[xy]|nearest_dist|db_z)\b",
               r"gxMeta(dc)->\1", r)
    for mask, parity in [("even_",0), ("odd_",1), ("collision_",-2), ("",-1)]:
        r = re.sub(r"GrBlot3?\(dc,x-w,y-w,(?:z,)?\s*gr\."+mask+r"pen_brushes\[gxThick\]\)",
                   f"gxPenBlot(dc,x-w,y-w,pen,{parity},NULL)", r)
    r = re.sub(r"      if \(dc->flags & DCF_SCRN_BITMAP\) \{.*?\n      \}",
               "      gxWindowPan(dc,&x,&y);", r, flags=re.S)
    put(r)
    r = (
        source("Primatives", "GrLine3")
        .replace("step=1", "step")
        .replace("start=0", "start")
    )
    a = r.index("    if (step==1")
    b = r.index("    was_symmetry=TRUE;")
    c = r.index("  if (step==1", b)
    d = r.index("gr_done:", c)
    put(
        r[:a]
        + "    res=gxEdge(dc,_x1,_y1,_z1,_x2,_y2,_z2,step,start);\n"
        + r[b:c]
        + "  res|=gxEdge(dc,x1,y1,z1,x2,y2,z2,step,start);\n"
        + r[d:]
    )
    # ISO mesh faces store a color and three signed indices. Keep the
    # default light vector from DCRst, widening cross products on wasm32.
    reset = fn("Adam/Gr/GrDC", "DCRst")
    ls = reset[reset.index("  dc->ls.x="):reset.index("  dc->x=")]
    put("GXPoint *gxLight(CDC *dc){GXDevice *m=gxMeta(dc);if(!m->lsReady){\n"
        + ls.replace("dc->ls.", "m->ls.")
        + " m->lsReady=1;} return &m->ls;}")

    r = (
        source("DC", "DCLighting")
        .replace("CColorROPU32", "U32")
        .replace("GXPoint v1,v2;", "struct {I64 x,y,z;} v1,v2;")
    )
    r = re.sub(r"=p(\d)->", "=(I64)p" + r"\1->", r)
    r = r.replace("dc->ls.", "gxLight(dc)->")
    r = r.replace("SqrI64(", "gxNormalSquare(").replace("d=1<<16/d", "d=65536.0/d")
    r = r.replace("color.c0.rop", "color").replace("ROPBF_", "ROPF_")
    r = r.replace(
        "dc->color=ROPF_PROBABILITY_DITHER+color<<16+BLACK;",
        "gxMeta(dc)->ink=ROPF_PROBABILITY_DITHER+(color<<16);",
    )
    r = r.replace(
        "dc->color=ROPF_PROBABILITY_DITHER+(color^8)<<16+color;",
        "gxMeta(dc)->ink=ROPF_PROBABILITY_DITHER+((color^8)<<16)+color;",
    )
    r = r.replace("dc->dither_probability_u16", "gxMeta(dc)->probability")
    r = r.replace(
        "  struct {I64 x,y,z;}",
        "  if(!gxTriValid(p1,p2,p3))return;\n  struct {I64 x,y,z;}",
    )
    put(r.rstrip()[:-1] + "  dc->color=gxMeta(dc)->ink&15;\n}")
    r = (
        source("Composites", "Gr3Mesh")
        .replace("CMeshTri", "GXFace")
        .replace("(*dc->lighting)", "gxLighting")
    )
    r = r.replace(
        "CColorROPU32 old_color=dc->color;",
        "U32 old_color=dc->color,old_ink=gxMeta(dc)->ink;",
    )
    r = r.replace(
        "dc->color=old_color;", "dc->color=old_color; gxMeta(dc)->ink=old_ink;"
    )
    # Bounded scratch storage is live only through one synchronous draw.
    r = r.replace(
        "pt=MAlloc(sizeof(GXPoint)*vertex_cnt)", "pt=gxMeshTransformed"
    ).replace("pt_sym=MAlloc(sizeof(GXPoint)*vertex_cnt)", "pt_sym=gxMeshMirrored")
    r = r.replace("Free(pt);", "").replace("Free(pt_sym);", "")
    r = re.sub(r"gxLighting\(([^;]+)\);", r"if(!gxLighting(\1))return res;", r)
    r = r.replace("res+=GrFillTri0", "res+=gxMeshTriangle")
    put(r)
    # The 3D plotting callback honors symmetry, depth and the current pen.
    for name in ["GrEllipse3", "GrCircle3", "GrRegPoly3"]:
        r = source("Primatives", name)
        r = re.sub(r"=(?:2\*ã|[01])(?=[,)])", "", r)
        r = re.sub(r"\b(Ellipse|Circle|RegPoly)\(dc,", r"\1((U8*)dc,", r)
        r = r.replace("&GrPlot3", "&gxArcPlot").replace(
            "Abs(Sin(", "__builtin_fabs(Sin("
        )
        r = r.replace("m1/0x10000,m2/0x10000", "gxRad(m1/0x10000),gxRad(m2/0x10000)")
        put(r)
    put(source("Primatives", "GrPutChar3").replace(
        "return GrPutChar(dc,", "gxWindowPan(dc,&x,&y);return GrPutChar(dc,"
    ))
    put(source("Primatives", "GrFloodFill3").replace("not_color=FALSE", "not_color"))
    r = source("Composites", "GrArrow3")
    r = r.replace("w=2.75", "w").replace("step=1", "step").replace("start=0", "start")
    r = (
        r.replace("Line(dc,", "gxEdge(dc,")
        .replace(",&GrPlot3,step);", ",step,0);")
        .replace(",&GrPlot3,step,start);", ",step,start);")
    )
    r = r.replace("dc->thick", "gxThick").replace(
        "dx*dx+dy*dy", "(F64)dx*dx+(F64)dy*dy"
    )
    put(r)
    r = (
        source("Math", "DCSymmetry3Set")
        .replace("dc->sym.", "gxMeta(dc)->sym.")
        .replace("dc->r", "gxMeta(dc)->r")
    )
    put(r.replace("Sqr(", "gxNormalSquare("))
    r = (
        source("Math", "DCThickScale")
        .replace("dc->r_norm", "gxMeta(dc)->r_norm")
        .replace("dc->thick", "gxThick")
    )
    put(
        r.replace("d.i32[1]", "ClampI64(d>>32,1,63)").replace(
            "d=gxThick*", "d=(U64)gxThick*"
        )
    )
    for i, name in enumerate(
        ["Gr2Bezier3", "Gr3Bezier3", "Gr2BSpline3", "Gr3BSpline3"], 1410
    ):
        count = str(i - 1407) if i < 1412 else "cnt"
        r = source("Primatives", name).replace("closed=FALSE", "closed")
        r = re.sub(r"ctrl([23])=MAlloc\(.*?;", r"ctrl\1=gxControl\1;", r)
        r = r.replace("Free(ctrl2);", "").replace("Free(ctrl3);", "")
        r = re.sub(r"(Bezier[23]|BSpline[23])\(dc,", r"\1((U8*)dc,", r)
        r = r.replace("&GrPlot3);", "&gxStrokeZ,TRUE);").replace(
            "&GrPlot3,closed);", "&gxStrokeZ,closed);"
        )
        r = r.replace(
            "    res=", f"    if(!gxCurveValid(ctrl3,{count}))goto gr_done;\n    res="
        )
        r = r.replace(
            "  res|=", f"  if(!gxCurveValid(ctrl,{count}))goto gr_done;\n  res|="
        )
        put(r)
        n, m = (2, 2) if i < 1412 else (3, 4)
        lib.append(f'{{"{name}",{i},{n},{m},0}},\n')
        calls.append(f"case {i}:return gxCurveService({i},a,b,c,d);\n")
    lib.append('{"DCThickScale",1414,0,1,1},\n')
    calls.append("""case 1414:
      if(gxReady(dc=gxLookup(a))){
        gxThick=gxMeta(dc)->thick;
        DCThickScale(dc);
        gxMeta(dc)->thick=gxThick;
      }
      return 0;
     case GX_CIRCLE3:case GX_ELLIPSE3:case GX_REGPOLY3:
       return gxArcService(id,a,b,c,d,e,f);
     case GX_ARROW3:
       if(!gxReady(dc=gxTarget(a)))return 0;
       return GrArrow3(dc,(I32)b,(I32)(b>>32),(I32)c,(I32)(c>>32),(I32)d,(I32)(d>>32),gxArrowWidth(e),(I32)f,(I32)(f>>32));
     case GX_SYMMETRY3:
       if(!gxReady(dc=gxLookup(a)))return 0;
       return DCSymmetry3Set(dc,graphicCoord((I32)b),graphicCoord((I32)(b>>32)),graphicCoord((I32)c),graphicCoord((I32)(c>>32)),graphicCoord((I32)d),graphicCoord((I32)(d>>32)),graphicCoord((I32)e),graphicCoord((I32)(e>>32)),graphicCoord(f));
    """)
    # Use the original local matrix composition and restore both the old
    # transform and its enabled state after the packed sprite walk.
    for i, name in enumerate(
        ["Sprite3B", "Sprite3Mat4x4B", "Sprite3XB", "Sprite3YB", "Sprite3ZB"], 1420
    ):
        r = (
            source("SpritePlot", name)
            .replace("U8 *elems", "I64 elems")
            .replace("MemCpy(", "memcpy(")
        )
        r = re.sub(r"F64 ([^ ]+?)=0\)", r"F64 \1)", r)
        r = re.sub(r"[^\x00-\x7f]", "theta", r)
        r = r.replace(
            "Sprite3(dc,0,0,0,elems);", "gxSpriteValidated(dc,0,0,0,elems,0);"
        )
        r = re.sub(r"dc->([xyzr])\b", r"gxMeta(dc)->\1", r)
        if name == "Sprite3Mat4x4B":
            # A HolyC projection may read dc->r while plotting. Give that
            # temporary composed matrix a checked, guest-visible allocation.
            r = r.replace("I64 r[16],*old_r=", """I64 local_r[16];
  I64 *r=gxMeta(dc)->transform?(I64*)MAlloc(128,gxOwner(dc)):local_r;
  if(!r){memoryFault=1;return;}
  I64 *old_r=""")
            r = r.replace("gxMeta(dc)->r=old_r;", """gxMeta(dc)->r=old_r;
  if(r!=local_r)Free((U8*)r);""")
        put(r)
        lib.append(
            f'{{"{name}",{i},{6 if i==1421 else 5},{5 if i==1420 else 6},1,{32 if i>1421 else 0}}},\n'
        )
        calls.append(f"case {i}: if(!gxReady(dc=gxTarget(a))||!gxMatrix(dc))return 0; ")
        if i == 1421:
            calls.append("if(!checked(f,128,0))return 0; ")
        arg = "" if i == 1420 else ",(I64*)(U32)f" if i == 1421 else ",gxAngle(f)"
        calls.append(f"{name}(dc,(I32)b,(I32)c,(I32)d,e{arg});return 0;\n")
    for i, name in enumerate(["TEXT_COLS", "TEXT_ROWS"], 1366):
        lib.append(f'{{"{name}",{i},0,0,0}},\n')
        calls.append(f"case {i}:return {'gxCols' if i==1366 else 'gxRows'}();\n")
    lib.append('{"GrRopEquU8NoClipping",3850,3,3,1},\n')
    calls.append("case 3850: GrRopEquU8NoClipping(a,b,c);return 0;\n")
    for i,(name,n) in enumerate((("TextChar",5),("TextLenStr",6),
                                 ("TextLenAttrStr",5),("TextLenAttr",5)),1442):
        lib.append(f'{{"{name}",{i},{n},{n},0}},\n')
        calls.append(f"case {i}:return gxTextWrite({i},a,b,c,d,e,f);\n")
    for flag in ("ATTRF_SEL", "ATTRF_INVERT", "ATTRF_BLINK", "ATTRF_UNDERLINE"):
        out.append(f"#define GX_{flag} {constants[flag]}U\n")
    # Use the ISO foreground and background pass's shared attribute logic.
    fg = fn("Adam/Gr/GrScrn", "GrUpdateTextFG")
    flags = fg[fg.index("      if (cur_ch &"):fg.index("      if (i=cur_ch.u16")]
    flags = flags.replace("ATTRF_", "GX_ATTRF_").replace("cur_ch.u8[1]", "attr")
    flags = flags.replace("attr<<4+attr>>4", "(attr<<4)|(attr>>4)")
    put("U8 gxTextAttr(U32 cur_ch,Bool blink_flag) { U8 attr=cur_ch>>8;\n"
        + flags + "  return attr;\n}")
    # Retain the two original 32.32 sample grids. The raster step stores
    # an indexed pixel in the device instead of touching the VGA aperture.
    r = source("Primatives", "GrBlot3").replace("reg ", "")
    r = r.replace("CColorROPU32 old_color=dc->color;", "U32 old_color=gxMeta(dc)->ink;")
    r = r.replace("last_x,last_y,res=0;", "last_x=0,last_y=0,res=0;")
    for prefix in ("_", ""):
        start = r.index("if ((color=GrPeek(img")
        stop = r.index("first=FALSE;", start)
        r = r[:start] + f"""color=GrPeek(img,x.i32[1],y.i32[1]);
            if(color>=0) gxBlotPixel(dc,{prefix}x2.i32[1],{prefix}y2.i32[1],{prefix}z2.i32[1],color,old_color);
          }}
          """ + r[stop:]
    r = re.sub(r"(\w+)\.i32\[1\]", r"(\1>>32)", r)
    r = re.sub(r"([a-z0-9]+)<<32/(d[12])", r"((I64)((U64)\1<<32))/\2", r)
    r = re.sub(r"(\w+)<<=32;", r"\1=(U64)\1<<32;", r)
    r = re.sub(r"(\w+)\+=(d\w+);", r"\1+=(U64)\2;", r)
    r = r.replace("if (d1) {", """if(d1>65536 || d2>65536 || d1*d2>67108864)goto gr_done;
      if (d1) {""")
    # The original 32.32 sampling increments divide with truncation to
    # zero. Every sample therefore lies inside the integer parallelogram's
    # bounding box, unless an endpoint can wrap its signed high word.
    for prefix, label in (("_", "normal_image"), ("", "gr_done")):
        begin = r.index(f"dx1={prefix}x2-{prefix}x1;")
        at = r.index("if (d1) {",begin)
        r = r[:at] + f"""if (d1 && d2 && gxBlotOutside(dc,{prefix}x1,{prefix}y1,dx1,dy1,dx2,dy2)) {{
        res=1;
        goto {label};
      }}
      """ + r[at:]
    r = r.replace("  dc->color=old_color;", "")
    put("""Bool gxBlotOutside(CDC *dc,I64 x,I64 y,I64 dx,I64 dy,I64 ex,I64 ey) {
      if ((I32)x!=x || (I32)y!=y)return FALSE;
      I64 l=x+(dx<0?dx:0)+(ex<0?ex:0), r=x+(dx>0?dx:0)+(ex>0?ex:0);
      I64 t=y+(dy<0?dy:0)+(ey<0?ey:0), b=y+(dy>0?dy:0)+(ey>0?ey:0);
      if ((I32)l!=l || (I32)r!=r || (I32)t!=t || (I32)b!=b)return FALSE;
      gxWindowPan(dc,&l,&t);
      gxWindowPan(dc,&r,&b);
      return r<0 || b<0 || l>=dc->width || t>=dc->height;
    }""")
    put(f"""void gxBlotPixel(CDC *dc,I64 x,I64 y,I64 z,I64 color,U32 pen) {{
      gxWindowPan(dc,&x,&y);
      if((U64)x>=dc->width || (U64)y>=dc->height)return;
      if(((pen>>8)&255)=={constants["ROPB_MONO"]}) {{
        if(!color)return;
        color=pen&255;
      }} else if(color==255)return;
      if(dc->flags&DCF_LOCATE_NEAREST)gxLocate(dc,x,y);
      if(gxRecord(dc,x,y,1,1)||(dc->flags&DCF_DONT_DRAW))return;
      int k=y*dc->width_internal+x;
      if(dc->depth_buf) {{
        if(z<0 || z>dc->depth_buf[k])return;
        dc->depth_buf[k]=z;
      }}
      if(((pen>>8)&255)==ROPB_XOR)color^=dc->body[k];
      dc->body[k]=color;
    }}""")
    put(r)
    lib.append('{"GrBlot3",1441,5,5,0},\n')
    calls.append("""case 1441:{
      CDC *img=gxLookup(e);
      if(!img || !gxReady(dc=gxTarget(a)))return 0;
      return GrBlot3(dc,graphicCoord(b),graphicCoord(c),(I32)d,img);
    }\n""")
    save("graphics3d", "".join(out))
    for i, (name, n, m, void) in enumerate(
        [
            ("Mat4x4IdentEqu", 1, 1, 0),
            ("Mat4x4IdentNew", 0, 1, 0),
            ("Mat4x4MulXYZ", 4, 4, 1),
            ("Mat4x4NormSqr65536", 1, 1, 0),
            ("DCMat4x4Set", 2, 2, 1),
            ("DCTransform", 4, 4, 1),
            ("DCSymmetrySet", 5, 5, 0),
            ("DCReflect", 4, 4, 1),
            ("DCDepthBufAlloc", 1, 1, 0),
            ("DCDepthBufRst", 1, 1, 0),
            ("GrFillPoly3", 3, 3, 0),
            ("GrRect3", 6, 6, 0),
            ("GrPlot3B", 4, 4, 0),
            ("GrFillTri0", 4, 4, 0),
            ("Gr3Mesh", 5, 5, 0),
            ("DCLighting", 5, 5, 1),
        ]
    ):
        lib.append(f'{{"{name}",{1350+i},{n},{m},{void}}},\n')
        calls.append(f"case {1350+i}: ")
    calls.append("return gxSpaceService(id,a,b,c,d,e,f);\n")
