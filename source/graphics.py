"""TempleOS V5.03 drawing functions for indexed, offscreen DCs."""


def build_graphics():
    import json

    ports = {}
    out = []

    def original(unit, name, track=True):
        stem = "Adam/Gr/Gr" + unit
        if track:
            ports.setdefault(stem, []).append(name)
        return fn(stem, name)

    def put(s):
        s = (
            s.replace("not_color=FALSE)", "not_color)")
            .replace("CD3I32", "GXPoint")
            .replace("D3I32", "gxD3I32")
            .replace("dc=gr.dc", "dc")
            .replace("SqrI64(", "gxSquare(")
            .replace("Sqrt(", "__builtin_sqrt(")
            .replace("SwapI64(", "gxSwap(")
        )
        s = s.replace("MaxI64(", "gxMax(").replace("ToBool(", "!!(")
        out.append("static " + s + "\n")

    # Filled discs and triangle fans use the same depth-aware spans.
    # Their definitions follow the DC and ink helpers in graphics3d.
    for name in ["GrHLine", "GrVLine"]:
        r = original("BitMap", name)
        put(r[:r.index("{")].replace("z1=0", "z1").replace("z2=0", "z2").strip() + ";")
    r = original("Composites", "GrRectB")
    put(r)
    r = original("Composites", "GrBorder")
    put(
        r.replace("step=1", "step")
        .replace("start=0", "start")
        .replace("GrLine3(", "GrLine(")
        .replace(",0,", ",")
        .replace(",0,step", ",step")
    )
    # Preserve all four GrSetUpTables pen masks and their scan limits.
    # Each published CDC has a stable handle backed by Adam's heap.
    g = src("Adam/Gr/GrGlbls")
    n = int(re.search(r"#define GR_PEN_BRUSHES_NUM\s+(\d+)", g)[1])
    out.append(
        f"#define GR_PEN_BRUSHES_NUM {n}\nstatic int circle_lo[{n}][{n}],circle_hi[{n}][{n}];\n"
    )
    r = original("InitB", "GrSetUpTables")
    r = r[r.index("  for (i=0;i<GR_PEN") : r.index("  if (!Bt(&sys_run_level")]
    r = r.replace("x-1-i>>1", "x-1-(i>>1)").replace("gr.circle", "circle")
    from layouts import extract_layouts
    constants = extract_layouts()[1]
    for key in ("COLOR_MONO", "COLOR_INVALID"):
        r = r.replace(key, str(constants[key]))
    for bank, name in enumerate(("pen_brushes", "collision_pen_brushes",
                                 "even_pen_brushes", "odd_pen_brushes")):
        r = r.replace(f"dc=DCNew(i,i);\n    gr.{name}[i]=dc;",
                      f"""slot={bank}*GX_PEN_COUNT+i;
    gxBrushes[slot].handle=GX_PEN_BASE+slot;
    dc=gxDCInit(&gxBrushes[slot].dc,i,i,adam_task);
    if(!dc){{memoryFault=1;return;}}
    putWorld(world.graphics_coords+OFF_gr_{name}+8*i,gxHandle(dc),8);""")
    assert "dc=DCNew" not in r
    # Mirror the computed signed scan limits at the ISO offsets. Keep
    # the private copy for the compositor's unchecked brush reads.
    r += """
    for(i=0;i<GX_PEN_COUNT;i++)
      for(k=0;k<GX_PEN_COUNT;k++) {
        world.graphics_coords[OFF_gr_circle_lo+i*GX_PEN_COUNT+k]=circle_lo[i][k];
        world.graphics_coords[OFF_gr_circle_hi+i*GX_PEN_COUNT+k]=circle_hi[i][k];
      }
    """
    put("void gxPens(void){static Bool ready;if(ready)return;ready=TRUE;"
        "I64 i,k,x,y,rr,slot; CDC *dc;\n" + r + "}\n")
    for name in ["GrFillCircle", "GrFillSemiCircle"]:
        r = (
            original("Primatives", name)
            .replace("gr.circle", "circle")
            .replace("z=0", "z")
        )
        put(r.replace("if (diameter>=1)", "gxPens(); if (diameter>=1)"))
    for name in ["Ellipse", "RegPoly"]:
        r = original("Math", name)
        r = (
            r[: r.index("F64 rot_angle")]
            + "F64 rot_angle,I64 step,F64 start_radians,F64 len_radians)\n"
            + r[r.index("{") :]
        )
        r = (
            r.replace("1<<GR_SCALE1_BITS*", "(1<<GR_SCALE1_BITS)*")
            .replace("cx+x>>GR_SCALE2_BITS", "cx+(x>>GR_SCALE2_BITS)")
            .replace("cy+y>>GR_SCALE2_BITS", "cy+(y>>GR_SCALE2_BITS)")
        )
        put(
            r.replace("ã", "3.141592653589793")
            .replace("fp_plot,step)", "fp_plot,step,0)")
            .replace("_x,_y,", "_x=0,_y=0,")
            .replace("x<<=GR_SCALE2_BITS;", "x*=(1<<GR_SCALE2_BITS);")
            .replace("y<<=GR_SCALE2_BITS;", "y*=(1<<GR_SCALE2_BITS);")
        )
        r = original("Primatives", "Gr" + name)
        r = (
            r[: r.index("F64 rot_angle")]
            + "F64 rot_angle,I64 step,F64 start_radians,F64 len_radians)\n"
            + r[r.index("{") :]
        )
        put(r.replace("=" + name + "(dc,", "=" + name + "((U8*)dc,"))
    for name in ["D3I32Dist", "Bezier2", "Bezier3", "BSpline2", "BSpline3"]:
        r = original("Math", name, not name.startswith("D3I32"))
        r = r.replace("first=TRUE)", "first)").replace("closed=FALSE)", "closed)")
        # Do not retain scratch storage between calls. Control points are
        # independently checked and capped before the callbacks run.
        r = re.sub(r"c=MAlloc\(sizeof\(CD3I32\).*?;", "c=curveWork;", r).replace(
            "Free(c);", ""
        )
        # 3D curves routinely use depths near GR_Z_ALL. Widen midpoint sums.
        r = re.sub(r"\((ctrl|c)\[(.*?)\]\.([xyz])\+", r"((I64)\1[\2].\3+", r)
        put(r)
    for name in ["Gr2Bezier", "Gr3Bezier", "Gr2BSpline", "Gr3BSpline"]:
        r = original("Primatives", name)
        put(
            r.replace("closed=FALSE)", "closed)")
            .replace("(dc,ctrl", "((U8*)dc,ctrl")
            .replace(",&GrLinePlot);", ",&GrLinePlot,TRUE);")
            .replace("&GrLinePlot", "&gxLinePlot")
        )
    for name in ["GrBlot", "GrPutChar"]:
        r = original("BitMap", name)
        body = r[: r.index("{")] + "{I64 i,j,k,w1,h1,w2,h2;\n"
        if name == "GrBlot":
            body += "  gxWindowPan(dc,&x,&y);\n"
        q = r[r.index("  if (x<0)") :]
        body += q[: q.index("  if (dc->flags & DCF_SCRN_BITMAP)")]
        body += "  if(dc->flags & DCF_LOCATE_NEAREST)gxLocate(dc,x+(w2>>1),y+(h2>>1));\n"
        body += q[q.index("  if (x+w2>dc->width)") : q.index("  if (w1<w2<=")]
        extent = (
            "img->width,img->height" if name == "GrBlot" else "FONT_WIDTH,FONT_HEIGHT"
        )
        # SpriteExtents uses an unbounded scratch DC. Ordinary image and
        # glyph calls record only their visible extents after clipping.
        body = body.replace(
            "  if (x<0)", f"  if(dc==&gxMeasure.dc && gxRecord(dc,x,y,{extent}))return 1;\n  if (x<0)"
        )
        body += "  if(w1>=w2 || h1>=h2)return 0;\n"
        body += "  gxRecord(dc,x+w1,y+h1,w2-w1,h2-h1);\n"
        body += "  if(dc->flags & DCF_DONT_DRAW)return 1;\n"
        if name == "GrBlot":
            collision = r[r.index("\tcolor =dc->bkcolor.c0.color;"):r.index("      case ROPB_MONO:")]
            body += "  if(((gxMeta(dc)->ink>>8)&255)==ROPB_COLLISION){I64 k1,color,c;\n"
            body += (
                collision.replace("dc->bkcolor.c0.color", "(U8)gxMeta(dc)->bkcolor")
                .replace("dc->collision_cnt", "gxMeta(dc)->collision_cnt")
                .replace("TRANSPARENT", "255")
                .replace("break;", "return 1;")
            ) + "}\n"
            # Whole opaque words in the original use source, source AND
            # color_mask, or destination XOR source. Apply those operations
            # to individual bytes at both clipped ends of a Wasm scanline.
            # The remaining transparent and monochrome paths below retain
            # the source loops and their distinct 255 and zero tests.
            mono = r[r.index("      case ROPB_MONO:"):r.index("      case ROPB_EQU:")]
            mono = mono[mono.index("    for (j=h1;", mono.index("k=h1*img->width_internal;")):]
            mono = mono[:mono.index("\n\t  } else {")]
            body += """
  GXDevice *m=gxMeta(dc);
  U32 ink=m->ink;
  U8 op=ink>>8;
  int old_color=dc->color,c;
  if(img->flags & GX_DCF_NO_TRANSPARENTS) {
    for (j=h1;j<h2;j++) {
      U8 *src=img->body+j*img->width_internal;
      U8 *dst=dc->body+(y+j)*dc->width_internal+x+w1;
      for (i=w1;i<w2;i++,dst++) {
        U8 value=src[i];
        if(op==ROPB_MONO)value&=(U8)ink;
        if(op==ROPB_XOR)value^=*dst;
        *dst=value;
      }
    }
    return 1;
  }
  I32 *db=dc->depth_buf;
  dc->depth_buf=NULL;
  m->ink &= ~GX_ROPF_DITHER;
  k=h1*img->width_internal;
  if (op==ROPB_MONO) {
""" + mono + "\n  } else {\n"
            q = r[r.index("here1a:") :]
            body += (
                q[q.index("    for (j=h1;") : q.index("\n\t  } else {")]
                .replace("dc->color.c0.color=c;", "dc->color=c;")
                .replace("TRANSPARENT", "0xff")
            )
            body += "  }\n  m->ink=ink;dc->depth_buf=db;dc->color=old_color;\n"
        else:
            # Reduce the two packed mask passes to the clipped pixels.
            # GrPutChar's XOR toggles every glyph bit for a nonzero pen,
            # unlike GrPlot0's color XOR. Toggle all eight stored bits.
            body += """  U64 glyph=screenGlyph(ch);
  U8 op=gxMeta(dc)->ink>>8;
  for(j=h1;j<h2;j++)for(i=w1;i<w2;i++)if((glyph>>(j*8+i))&1){
    U8 *dst=dc->body+(y+j)*dc->width_internal+x+i;
    if(op==ROPB_COLLISION)gxWritePixel(dc,dst,x+i,y+j);
    else if(op==ROPB_XOR){
      if((U8)gxMeta(dc)->ink)*dst^=255;
    }else *dst=dc->color;
  }
"""
        put(body + " return 1;}")
    for name in ["GrPutS", "GrVPutS"]:
        r = original("BitMap", name)
        r = r.replace("*_s(U32 *)=='$$SY,'", "gxShift(_s,'Y')").replace(
            "*_s(U32 *)=='$$SX,'", "gxShift(_s,'X')"
        )
        put(r)
    r = original("Primatives", "GrPlot1")
    put(
        r[: r.index("  CTask *win_task")]
        + r[r.index("    if (0<=x<dc->width") :]
        .replace("0<=x<dc->width", "0<=x&&x<dc->width")
        .replace("0<=y<dc->height", "0<=y&&y<dc->height")
    )
    for name in ["GrTextBox3", "GrTextDiamond3"]:
        r = original("Composites", name)
        r = re.sub(
            r"  if \(dc->flags & DCF_TRANSFORMATION\)\n    .*?;\n",
            "  if (!gxTextAnchor(dc,&x1,&y1,&z1))return FALSE;\n", r
        ).replace("border=2", "border")
        r = re.sub(r"(res\|=GrLine\([^;]+)\);", r"\1,1,0);", r)
        r = r.replace("GrPrint(", "GrPutS(").replace(',"%s",', ",")
        r = (
            r.replace("y=y1-h>>1;", "y=y1-(h>>1);")
            .replace("border+h>>1", "border+(h>>1)")
            .replace("CH_SPACE", "32")
        )
        r = (
            r.replace("StrNew(_s);", "StrNew(_s,NULL);if(!s)return FALSE;")
            .replace("StrUtil(st,SUF_REM_LEADING|SUF_REM_TRAILING);", "gxTrim(st);")
            .replace("DIAMOND_SLOPE_MAX", "2.75")
        )
        put(r)
    # Preserve the original orientation of compressed points.
    r = src("Adam/Gr/GrMath")
    out.append(
        "static "
        + r[r.index("I64 gr_x_offsets") : r.index("gr_x_offsets2")].rstrip()[:-1]
        + ";\n"
    )
    # GrUpdateScrn's final transparent pass over the freshly drawn window.
    # Both page surfaces share the same stride. Keep color bytes indexed.
    put(original("Scrn", "DCBlotColor8").replace("TRANSPARENT", "255")
        .replace("*b0++=j;", "*b0++=j&15;"))
    save("graphicsbody", "".join(out))
    lower_sprite(ports)
    lib = []
    calls = ["CDC*dc;/* resolved by gxTarget for each graphics call */\n"]

    def add(name, minimum, maximum, expr, draw=True, noval=True):
        i = 600 + len(lib)
        lib.append(
            f'{{"{name}",{i},{minimum},{maximum},{int(noval)},{32 if i==600 else 0}}},\n'
        )
        calls.append(
            f"case {i}: "
            + ("if(!(dc=gxTarget(a)))return 0; " if draw else "")
            + ("b=graphicCoord(b);c=graphicCoord(c);gxWindowPan(dc,&b,&c); " if name in ("GrPutS", "GrVPutS", "GrPutChar") else "")
            + (
                "return " + expr + ";"
                if name not in ("GrBorder", "Sprite3", "SpriteSelAll")
                else expr + "; break;"
            )
            + "\n"
        )

    add(
        "GrEllipse",
        5,
        6,
        "GrEllipse(&demo,X,Y,gxRad(d),gxRad(e),gxAngle(f),1,0,GX_TAU)",
    )
    add(
        "GrRegPoly",
        6,
        6,
        "GrRegPoly(&demo,X,Y,gxRad(d),gxRad(e),gxSides(f),0,1,0,GX_TAU)",
    )
    add(
        "GrBorder",
        5,
        6,
        "GrBorder(&demo,X,Y,graphicCoord(d),graphicCoord(e),gxStep(f),0)",
    )
    add("GrRectB", 5, 5, "GrRectB(&demo,X,Y,graphicCoord(d),graphicCoord(e))")
    for name in ["GrHLine", "GrVLine"]:
        add(name, 4, 6, "gxReady(dc)?" + name + "(dc,X,Y,graphicCoord(d),(I32)e,(I32)f):0", noval=False)
    add("GrFillCircle", 5, 5, "gxReady(dc)?GrFillCircle(dc,X,Y,(I32)d,gxRad(e)):0", noval=False)
    add("GrFillSemiCircle", 6, 6, "gxReady(dc)?GrFillSemiCircle(dc,X,Y,(I32)d,gxRad(e),f):0", noval=False)
    add("GrFloodFill3", 4, 5, "gxReady(dc)?GrFloodFill3(dc,X,Y,(I32)d,e):0", noval=False)
    add("GrPutChar", 4, 4, "GrPutChar(&demo,X,Y,d)", noval=False)
    add("GrPutChar3", 5, 5, "gxReady(dc)?GrPutChar3(dc,X,Y,(I32)d,e):0", noval=False)
    for name in ["GrPutS", "GrVPutS"]:
        add(name, 4, 4, name + "(&demo,X,Y,(U8*)literal(d))")
        add(
            name.replace("PutS", "Print"),
            4,
            6,
            name + "(&demo,X,Y,gxFmt(literal(d),e,f))",
        )
        add(
            name.replace("PutS", "Print3"),
            5,
            6,
            "gxText3(&demo,X,Y,(I32)d,gxFmt(literal(e),f,0),"
            + ("TRUE" if name == "GrVPutS" else "FALSE") + ")",
        )
    for name in ["GrTextBox3", "GrTextDiamond3"]:
        add(name, 5, 6, name + "(&demo,X,Y,d,(U8*)literal(e),f?gxRad(f):2)")
    for i, name in enumerate(["Gr2Bezier", "Gr3Bezier", "Gr2BSpline", "Gr3BSpline"]):
        add(name, 2 if i < 2 else 3, 2 if i < 2 else 4, f"gxCurve(&demo,{i},b,c,d)")
    add("Sprite3", 5, 6, "gxSpriteWorld(&demo,b,c,d,e,f)")
    add("SpriteSize", 1, 1, "gxSpriteSize(a)", False, False)
    add("SpriteTypeMask", 1, 1, "gxSpriteMask(a)", False, False)
    add("SpriteSelAll", 2, 2, "gxSelect(a,b)", False)
    add("GrPlot3", 4, 4, "gxReady(dc)?GrPlot3(dc,X,Y,(I32)d):0",noval=False)
    add(
        "GrCircle3",
        5,
        6,
        "gxReady(dc)?GrCircle3(dc,X,Y,(I32)d,gxRad(e),gxStep(f),0,GX_TAU):0",
    )
    assert 600 + len(lib) == 629
    # The desktop already emits the text portion of GrUpdateTaskWin.
    # Its draw_it branch runs on the foreground surface at a frame boundary.
    update = fn("Adam/Gr/GrScrn", "GrUpdateTaskWin")
    branch = update[
        update.index("      if (task->draw_it)") : update.index(
            "      if (TaskValidate(task)) {", update.index("DCDel(dc);")
        )
    ]
    branch = (
        branch.replace("task->draw_it", "fp")
        .replace(
            "dc=DCAlias(gr.dc2,task);",
            "dc=DCAlias(&demo); if(!dc){J.inDraw=0;memoryFault=1;return 0;}",
        )
        .replace(
            "(*fp)(task,dc);", "gxDrawWindow(task,dc,fp);"
            "if(gxOverlayUsed)DCBlotColor8(dc,&gxScreen.dc);"
        )
    )
    calls.append(
        """case GX_DRAW_TASK: {
    if (J.drawOwner && !J.inDraw) {
      CTask *task=gxTaskByPtr(J.drawOwner);
      if(!TaskValidate(task))return 0;
      U64 fp=getWorld((U8*)J.drawOwner+OFF_tasks_draw_it,8);
      if (!fp) return 0;
      // A verified application library can install its linked DrawIt
      // callback. It must be synchronous and share the two-argument ABI.
      U64 k=fp-NATIVE_ID;
      Bool linked=k<ITEMS(nativeDecls) && tableSlot(k) && !suspends(k) &&
          ((loadedScope(nativeDecls[k].scope) && equal(nativeDecls[k].name,"DrawIt")) ||
           (nativeDecls[k].core && equal(nativeDecls[k].name,"GodDoodleDraw") &&
            equal(nativeDecls[k].file,"Adam/God/GodDoodle.HC"))) &&
          nativeDecls[k].params==2 && !nativeDecls[k].kind &&
          !nativeDecls[k].realMask && !nativeDecls[k].variadic;
      if (!linked && (fp>J.nfunc || J.functions[fp-1].type%8!=2)) {
        memoryFault=1;
        return 0;
      }
      gxBeginLayers();
      if(J.hasBackdrop==1) memcpy(demo.body,gxBackdrop,sizeof gxBackdrop);
      else memset(demo.body,((U8 *)J.drawOwner)[OFF_tasks_text_attr]>>4,sizeof gxBackdrop);
      J.inDraw=1;
"""
        + branch
        + """
      J.inDraw=0;
    }
    return 0;
}
case GX_FRAME_SLEEP:
case GX_FRAME_READY: {
  static U32 wait;
  if (id==GX_FRAME_SLEEP) {
    wait=a<1?1:a>0xffffffffULL?0xffffffffU:(U32)a;
    if(b>0 && b<=1000 && wait<b)wait=b;
    anim=1;
    if (J.drawOwner) svc(GX_DRAW_TASK,0,0,0,0,0,0);
    return 0;
  }
  if (!scanned && anim==1 && wait>1) {
    wait--;
    return 0;
  }
  wait=0;
  return 1;
}
"""
    )
    graphics_bitmap(ports, lib, calls)
    graphics_dc(ports, lib, calls)
    graphics_palette(ports, lib, calls)
    graphics3d(ports, lib, calls)
    Path("graphics-ports.json").write_text(
        json.dumps({k: " ".join(v) for k, v in ports.items()}, indent=2) + "\n"
    )
    save("graphicslib", "".join(lib))
    save(
        "graphicscalls",
        re.sub(
            r"\bY\b",
            "graphicCoord(c)",
            re.sub(
                r"\bX\b", "graphicCoord(b)", "".join(calls).replace("&demo,", "dc,")
            ),
        ),
    )


exec(Path("graphicssprite.py").read_text())
exec(Path("graphicsbitmap.py").read_text())
exec(Path("graphicsdc.py").read_text())
exec(Path("graphicspalette.py").read_text())
exec(Path("graphics3d.py").read_text())
build_graphics()
