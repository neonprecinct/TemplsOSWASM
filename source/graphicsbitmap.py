"""Adapt V5.03 GrBitMap's per-pixel and flood-fill operations to indexed surfaces."""


def graphics_bitmap(ports, lib, calls):
    def source(name, unit="GrBitMap"):
        path = "Adam/Gr/" + unit
        ports.setdefault(path, []).append(name)
        return fn(path, name).replace("dc=gr.dc", "dc")

    def fields(s):
        s = re.sub(r"dc->(cur_[xy]|min_[xy]|max_[xy]|nearest_dist|db_z|collision_cnt)\b",
                   r"gxMeta(dc)->\1", s)
        return (s.replace("0<=gxMeta(dc)->db_z<=*db", "0<=gxMeta(dc)->db_z && gxMeta(dc)->db_z<=*db")
                .replace("0<=z<=*db2", "0<=z && z<=*db2")
                .replace("ToBool(", "!!("))

    out = []

    def put(s):
        out.append("static " + fields(s) + "\n")

    put(source("GrPeek0"))
    # The same source raster-operation tail is shared by the point, pen and
    # span writers. Its indexed target has a separate checked depth surface.
    r = source("GrPlot0")
    r = r[:r.index("  if (color.c1.rop")] + """  gxWritePixel(dc,dc->body+d,x,y);
  return TRUE;
}"""
    r = re.sub(r"  CColorROPU32 [^;]*;", "", r)
    put(r.replace("  U8 *dst;\n", ""))
    r = source("GrLinePlot0", "GrPrimatives")
    # DCClipLine already clipped these screen coordinates to the local
    # surface. Occlusion is applied once by the browser compositor.
    put(r[:r.index("  CTask")].replace("CDC *dc", "U8 *data") +
        "  CDC *dc=(CDC*)data;\n  if((U64)x<dc->width && (U64)y<dc->height){\n" +
        r[r.index("    dc->db_z="):])

    # The ISO tests the screen boundary once per eight pixels. DCNew also
    # accepts non-cell widths. Check the true edge on every pixel so neither
    # direction traverses padding. Keep both source loops and the returned
    # right endpoint, including a failed depth test at a region boundary.
    for name in ["GrRayLenMinus", "GrRayLen"]:
        r = source(name).replace("z=0,I32 *db=NULL", "z,I32 *db")
        r = r[:r.index("  CTask *win_task;")] + r[r.index("  x3=x;"):]
        r = r[:r.index("  if (dc->flags & DCF_SCRN_BITMAP)")] + r[r.index("  if (x3>=dc->width"):]
        if name == "GrRayLen":
            r = r.replace("  x3=x;\n  y3=y;", "  x2=x;\n  x3=x;\n  y3=y;")
            r = r.replace("Bool plot,dither,probability_dither,", "Bool plot,")
            r = re.sub(r"  CColorROPU32 [^;]*;", "  U8 c;", r)
            r = r[:r.index("  color=dc->color;")] + r[r.index("  dst2=dc->body+d;"):]
            r = re.sub(r"  if \(dc->flags & DCF_SCRN_BITMAP\)\s*\*x1=.*?;\s*else\s*\*x1=x-1;",
                       "  *x1=x-1;", r)
            r = re.sub(r"      c=color.c0.color;.*?      res\+\+;",
                       """      gxMarkFilled(dst-dc->body);
      gxWritePixel(dc,dst,x3,y3);
      res++;""", r, flags=re.S)
        r = re.sub(r"    x3=x;.*?    dst=dst2\+x3;", """    x3=x;
    if ((U64)x3>=dc->width) break;
    dst=dst2+x3;
    if (gxWasFilled(dst-dc->body)) break;""", r, flags=re.S)
        assert "win_task" not in r and "CColor" not in r
        put(r)
    save("graphicsbitmap", "".join(out))

    for i, (name, lo, hi, body) in enumerate([
        ("GrPlot0", 3, 3,
         "if(!gxReady(dc=gxTarget(a))||(U64)b>=dc->width_internal||(U64)c>=dc->height)return 0;"
         "return GrPlot0(dc,b,c);"),
        ("GrPeek0", 3, 3,
         "if(!(dc=gxLookup(a))||(U64)b>=dc->width_internal||(U64)c>=dc->height)return -1;"
         "return GrPeek0(dc,b,c);"),
        ("GrLinePlot0", 4, 4,
         "return gxReady(dc=gxTarget(a))?GrLinePlot0((U8*)dc,b,c,d):0;"),
        ("GrRayLen", 3, 5, """{
          if(!(dc=gxTarget(a)))return 0;
          U8 *p=checked(b,8,1);
          I32 *db=e?(I32*)checked(e,4LL*dc->width_internal*dc->height,1):NULL;
          if(!p||(e&&!db))return 0;
          I64 x=gxRead64(p),n=GrRayLen(dc,&x,c,d,db);
          memcpy(p,&x,8);
          return n;}"""),
        ("GrRayLenMinus", 3, 3,
         "return (dc=gxLookup(a))?GrRayLenMinus(dc,b,c):0;"),
    ], 3792):
        lib.append(f'{{"{name}",{i},{lo},{hi},0}},\n')
        calls.append(f"case {i}: {body}\n")
