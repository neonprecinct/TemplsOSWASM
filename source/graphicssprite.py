"""Generate checked walkers and Sprite3 opcode cases for the packed file ABI."""


def lower_sprite(ports):
    unit = "Adam/Gr/SpriteNew"
    from pathlib import Path
    import re

    def entry(name):
        r = fn(unit, name)
        r = r.replace("elems-offset(CSprite.start)", "(CSprite*)elems").replace(
            "tmpg(U8 *)+=SpriteElemSize(tmpg);",
            "tmpg=(CSprite*)((U8*)tmpg+gxElemSize(tmpg,end));",
        )
        return r.replace("tmpg(U8 *)-tmpg1(U8 *)", "(U8*)tmpg-(U8*)tmpg1")

    sizes = {
        "Base": 1,
        "Color": 2,
        "DitherColor": 3,
        "T": 5,
        "Pt": 9,
        "PtPt": 17,
        "PtPtAng": 25,
        "PtRad": 13,
        "NumPtU8s": 13,
        "NumU8s": 5,
        "PtWHAng": 25,
        "PtWHAngSides": 29,
        "PtWHU8s": 17,
        "PtStr": 9,
        "MeshU8s": 9,
        "PtMeshU8s": 21,
    }
    base = [
        sizes.get(t, 0)
        for t in re.findall(
            r"sizeof\(CSprite(\w+)\)",
            src(unit)
            .split("sprite_elem_base_sizes[SPT_TYPES_NUM]={")[1]
            .split("};")[0],
        )
    ]
    out = "static const U8 gxSizes[SPT_TYPES_NUM]={" + ",".join(map(str, base)) + "};\n"
    r = entry("SpriteElemSize")
    r = r[r.index("  switch (tmpg->type") : r.index("  }\n  return i;")]
    r = (
        r.replace("tmpg->nu.num", "((I64)tmpg->x1)")
        .replace("tmpg->npu.num", "((I64)tmpg->x1)")
        .replace("sizeof(CD2I32)", "8")
        .replace("sizeof(CD3I32)", "12")
    )
    r = r.replace("sizeof(CMeshTri)", "16")
    for obj, off in (("mu", 1), ("pmu", 13)):
        r = r.replace(f"tmpg->{obj}.vertex_cnt", f"((I64)gxRead32(p+{off}))").replace(
            f"tmpg->{obj}.tri_cnt", f"((I64)gxRead32(p+{off+4}))"
        )
    r = r.replace("tmpg->pwhu.width", "((I64)tmpg->x2)").replace(
        "tmpg->pwhu.height", "((I64)tmpg->y2)"
    )
    r = r.replace("i+=StrLen(tmpg->ps.st)+1;", "while(i<end-p && p[i])i++; i++;")
    out += """static I64 gxElemSize(CSprite*tmpg,U8*end) {
 U8*p=(U8*)tmpg;
 if(p>=end)return 0;
 int type=tmpg->type&SPG_TYPE_MASK;
 if(type>=SPT_TYPES_NUM||!gxSizes[type]||end-p<gxSizes[type])return 0;
 I64 i=gxSizes[type];
 if(type==SPT_MESH||type==SPT_SHIFTABLE_MESH){
   int off=type==SPT_MESH?1:13;
   if((U32)gxRead32(p+off)>GX_VERTICES||(U32)gxRead32(p+off+4)>GX_FACES)return 0;
 }
 if(type==SPT_BITMAP && ((U32)tmpg->x2>4096 || (U32)tmpg->y2>4096))return 0;
 if((type==SPT_POLYLINE || type==SPT_POLYPT) && (U32)tmpg->x1>100000)return 0;
 if(type>=SPT_BSPLINE2&&type<=SPT_BSPLINE3_CLOSED&&(U32)tmpg->x1>GX_POINTS)return 0;
""" + r + "  }\n return i>0 && i<=end-p ? i:0;\n}\n"
    for name in ["SpriteSize", "SpriteTypeMask", "SpriteSelAll"]:
        r = (
            entry(name)
            .replace("U8 *elems", "U8 *elems,U8 *end")
            .replace("tmpg->type&SPG_TYPE_MASK>=", "(tmpg->type&SPG_TYPE_MASK)>=")
        )
        r = r.replace(
            "Bts(&res,tmpg->type&SPG_TYPE_MASK);",
            "res|=1LL<<(tmpg->type&SPG_TYPE_MASK);",
        ).replace(
            "BEqu(&tmpg->type,SPf_SEL,val);",
            "tmpg->type=(tmpg->type&SPG_TYPE_MASK)|(val?128:0);",
        )
        if name == "SpriteSize":
            r = r.replace(
                "while (tmpg->type&SPG_TYPE_MASK)",
                "while ((U8*)tmpg<end && (tmpg->type&SPG_TYPE_MASK)){ if(!gxElemSize(tmpg,end))return 0;",
            ).replace(
                "  return (U8*)", "  }if((U8*)tmpg>=end)return 0;\n  return (U8*)"
            )
        ports.setdefault(unit, []).append(name)
        out += "static " + r + "\n"
    save("graphicswalk", out)
    main = fn("Adam/Gr/GrSpritePlot", "Sprite3")
    cases = []
    for label in [
        "COLOR",
        "DITHER_COLOR",
        "THICK",
        "SHIFT",
        "TRANSFORM_ON",
        "TRANSFORM_OFF",
        "PLANAR_SYMMETRY",
        "PT",
        "FLOOD_FILL",
        "FLOOD_FILL_NOT",
        "LINE",
        "CIRCLE",
        "RECT",
        "ROTATED_RECT",
        "TEXT",
        "TEXT_BOX",
        "TEXT_DIAMOND",
        "ARROW",
        "POLYLINE",
        "POLYPT",
        "ELLIPSE",
        "POLYGON",
    ]:
        r = (
            main[main.index("      case SPT_" + label + ":") :].split("break;", 1)[0]
            + "break;\n"
        )
        r = re.sub(r"tmpg->(?:p|pp|ppa|pr|ps|pwha|pwhas)\.", "tmpg->", r)
        r = (
            r.replace("tmpg->radius", "gxRad(tmpg->x2)")
            .replace("tmpg->width", "gxRad(tmpg->x2)")
            .replace("tmpg->height", "gxRad(tmpg->y2)")
            .replace("tmpg->angle", "gxAngle(gxRead64(p+17))")
            .replace("tmpg->sides", "gxSides(gxRead32(p+25))")
        )
        r = (
            r.replace("tmpg->npu.x", "tmpg->y1")
            .replace("tmpg->npu.y", "tmpg->x2")
            .replace("tmpg->npu.num", "tmpg->x1")
            .replace("tmpg->nu.num", "tmpg->x1")
        )
        r = (
            r.replace("&tmpg->npu.u", "p+13")
            .replace("&tmpg->nu.u", "p+5")
            .replace("i<<1+1", "(i<<1)+1")
        )
        r = re.sub(r"ptr\[(.*?)\]", r"gxRead32(ptr+4*(\1))", r).replace(
            "BFieldExtU32(ptr,i,3)", "gxBits(ptr,i,k)"
        )
        r = r.replace("tmpg->st", "p+9").replace(
            'GrPrint3(dc,tmpg->x1+x,tmpg->y1+y,z,"%s",p+9);',
            "gxText3(dc,tmpg->x1+x,tmpg->y1+y,z,p+9,FALSE);",
        )
        if label in ["TEXT_BOX", "TEXT_DIAMOND"]:
            r = r.replace("p+9);", "p+9,2);")
        if label in ("COLOR", "DITHER_COLOR"):
            # In GrSpritePlot, the color bytes change but the caller's
            # raster operation survives. The DC stores the complete HolyC
            # CColorROPU32 in ink and a copy of c0.color in color.
            r = (r.replace("dc->color", "gxMeta(dc)->ink")
                  .replace("tmpg->c.color", "p[1]")
                  .replace("tmpg->d.dither_color.u8[0]", "p[1]")
                  .replace("tmpg->d.dither_color.u8[1]", "p[2]"))
            assert "COLORROP_COLORS_MASK" in r and "tmpg->" not in r
            # Only ordinary alternating pens can use the two-color brush.
            r = r.replace("break;", """dc->color=(U8)gxMeta(dc)->ink;
        gxAlt=(gxMeta(dc)->ink&~COLORROP_COLORS_MASK)==ROPF_DITHER
              ? (U8)(gxMeta(dc)->ink>>COLORROP_BITS) : -1;
        break;""")
        elif label == "THICK":
            r = r.replace("dc->thick=tmpg->t.thick;", "gxThick=ClampI64(tmpg->x1,1,63);")
        elif label == "FLOOD_FILL_NOT":
            # The original temporarily selects only the low CColorROP
            # while testing the boundary. Restore the full pen afterwards.
            r = r.replace("dc->color.c0", "((U16)dc->color)")
            r = r.replace("dc->color", "gxMeta(dc)->ink")
        r = (
            r.replace("GrLine3(dc,", "gxLine(dc,")
            .replace("GrRect3(dc,", "gxRect(dc,")
            .replace("GrCircle3(dc,", "gxCircle(dc,")
        )
        r = r.replace("GrEllipse3(dc,", "gxEllipse(dc,").replace(
            "GrRegPoly3(dc,", "gxPoly(dc,"
        )
        if label in ["TRANSFORM_ON", "TRANSFORM_OFF"]:
            r = (
                r.replace("dc->x", "gxMeta(dc)->x")
                .replace("dc->y", "gxMeta(dc)->y")
                .replace("dc->z", "gxMeta(dc)->z")
            )
            if label == "TRANSFORM_ON":
                r = r.replace(
                    "dc->flags|=DCF_TRANSFORMATION;",
                    "if(!gxMeta(dc)->r&&!gxMatrix(dc))return 0; dc->flags|=DCF_TRANSFORMATION;",
                )
        if label == "PLANAR_SYMMETRY":
            r = re.sub(r"tmpg->([xy][12])\+([xy])", r"graphicCoord(tmpg->\1+\2)", r)
        if label == "ARROW":
            r = r.replace("GrArrow3(dc,", "gxArrow(dc,")
        if label == "POLYLINE":
            r = r.replace("ptr=p+5;", "if(!tmpg->x1)break; ptr=p+5;")
        if label == "ROTATED_RECT":
            # Keep both temporary 4x4 matrices on the stack until the
            # triangle rasterizer completes, then restore the previous DC.
            r = r.replace(
                "case SPT_ROTATED_RECT:",
                """case SPT_ROTATED_RECT:{
              I64 *old_r=gxMeta(dc)->r,*r2,tmp[16],composed[16],z1;
              I64 old_flags=dc->flags,old_norm=gxMeta(dc)->r_norm;
              if(!old_r && !gxMatrix(dc))return 0;""",
            )
            r = r.replace("dc->r", "gxMeta(dc)->r")
            r = r.replace("r2=Mat4x4IdentNew;", "r2=Mat4x4IdentEqu(tmp);")
            r = r.replace(
                "Mat4x4MulMat4x4New(old_r,r2)", "Mat4x4MulMat4x4Equ(composed,old_r,r2)"
            )
            r = r.replace("Free(gxMeta(dc)->r);", "").replace("Free(r2);", "")
            r = r.replace(
                "DCMat4x4Set(dc,old_r);",
                "gxMeta(dc)->r=old_r; gxMeta(dc)->r_norm=old_norm;",
            )
            r = r.replace("break;", "break;}")
        if label in ["RECT", "ROTATED_RECT"]:
            r = r.replace("tmpg->x2-tmpg->x1", "(I64)tmpg->x2-tmpg->x1").replace(
                "tmpg->y2-tmpg->y1", "(I64)tmpg->y2-tmpg->y1"
            )
        cases.append(r)
    r = main[main.index("      case SPT_BITMAP:") : main.index("      case SPT_RECT:")]
    r = (
        r.replace("img=CAlloc(sizeof(CDC));", "img=&bitmap;")
        .replace("tmpg->pwhu.width", "tmpg->x2")
        .replace("tmpg->pwhu.height", "tmpg->y2")
        .replace("&tmpg->pwhu.u", "p+17")
        .replace("img->dc_signature=DCS_SIGNATURE_VAL;", "")
        .replace("tmpg->pwhu.", "tmpg->")
        .replace("Free(img);", "")
    )
    save("graphicssprite", "".join(cases) + r)
