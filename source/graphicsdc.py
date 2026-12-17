"""Adapt CDC lifecycle and bounds recording to the offscreen indexed target."""


def graphics_dc(ports, lib, calls):
    def get(unit, name, record=True):
        stem = "Adam/Gr/" + unit
        if record:
            ports.setdefault(stem, []).append(name)
        return fn(stem, name)

    def dc(name):
        return get("GrDC", name)

    s = []

    def append(r):
        s.append("static " + r + "\n")

    for name in ["DCFill", "DCClear"]:
        r = dc(name)
        append(
            r.replace("dc=NULL", "dc")
            .replace("CColorROPU32 val=TRANSPARENT", "I64 val")
            .replace("dc=gr.dc", "dc=&demo")
        )
    r = dc("DCRst").replace("=BLACK;", "=0;")
    append(
        r[: r.index("  dc->bkcolor")]
        + " memcpy(gxMeta(dc)->palette,gr_palette_std,sizeof gr_palette_std);\n gxMeta(dc)->bkcolor=0;gxMeta(dc)->collision_cnt=0;\n gxMeta(dc)->thick=1; gxMeta(dc)->lighting=0; gxMeta(dc)->transform=0; gxMeta(dc)->lsReady=0;\n gxMeta(dc)->ink=0; gxMeta(dc)->r_norm=GR_SCALE;\n dc->flags=0;gxMeta(dc)->x=gxMeta(dc)->y=gxMeta(dc)->z=0;\n if(gxMeta(dc)->r)Mat4x4IdentEqu((I64*)checked((U32)gxMeta(dc)->r,128,1));\n}"
    )
    r = dc("DCExtentsInit")
    r = (
        r.replace("CDC *dc=NULL", "GXDevice *dc")
        .replace("if (!dc)   dc=gr.dc;", "")
        .replace("dc->flags|=DCF_RECORD_EXTENTS;", "dc->dc.flags|=DCF_RECORD_EXTENTS;")
    )
    append(
        r.replace("I64_MAX", "__INT64_MAX__").replace("I64_MIN", "(-__INT64_MAX__-1)")
    )
    r = dc("DCNew")
    body = (
        r[r.index("  res->width=width;") : r.index("  if (null_bitmap)")]
        + r[r.index("    res->body=CAlloc") : r.index("  res->r=MAlloc")]
    )
    append(
        """CDC *gxDCInit(CDC *res,I64 width,I64 height,CTask *task){
"""
        + body
        + """
 if(!res->body){gxMeta(res)->handle=0;return NULL;}
 gxMeta(res)->owner=task; DCRst(res);return res;}"""
    )
    append("""CDC *gxDCNewFor(I64 width,I64 height,CTask *task){
 if(width<1||height<1||width>4096||height>4096)return NULL;
 CDC *res=gxReserve();if(!res)return NULL;
 if(!task)task=Fs==&program?sys_focus_task:Fs;
 return gxDCInit(res,width,height,task);}""")
    append("CDC *DCNew(I64 w,I64 h){return gxDCNewFor(w,h,NULL);}")
    # A page surface already uses local window coordinates. The compositor
    # owns the scroll offset and clipping against overlapping windows.
    r = get("GrBitMap", "DCExt")
    r = r[:r.index("  if (dc->flags")] + r[r.index("  res=DCNew"):]
    append(
        r.replace("dc=gr.dc", "dc").replace("task=NULL", "task")
        .replace("CTask *win_task;", "").replace("SwapI64(", "gxSwap(")
        .replace("res=DCNew(", "res=gxDCNewFor(")
        .replace("DCFill(res);", "if(!res)return NULL; DCFill(res,255);")
    )
    # Compare just visible bytes, skipping storage padding after odd widths.
    append("""Bool gxRowsEqual(CDC *a,CDC *b,I64 y) {
  for(I64 i=0;i<a->width;i++)
    if(GrPeek0(a,i,y)!=GrPeek0(b,i,y))return FALSE;
  return TRUE;
}""")
    r = get("GrBitMap", "DCDiff")
    r = r[:r.index("  U32 *ptr_base")] + """  CDC *res;
  while(y1<=y2 && gxRowsEqual(base,update,y1))y1++;
  if(y1>y2)return NULL;
  while(y2>y1 && gxRowsEqual(base,update,y2))y2--;
""" + r[r.index("df_x1:"):]
    append(
        r.replace("DCExt(update,x1,y1,x2,y2);", "DCExt(update,x1,y1,x2,y2,NULL);if(!res)return NULL;")
        .replace("res->x0", "gxMeta(res)->x0").replace("res->y0", "gxMeta(res)->y0")
    )
    r = get("GrPrimatives", "GrLinePlot")
    append(
        r.replace("GrLinePlot(CDC *dc", "gxLinePlot(U8 *raw")
        .replace("dc->db_z=z;", "CDC *dc=(CDC*)raw;gxMeta(dc)->db_z=z;")
        .replace("GrPlot1(dc,x,y);",
                 "gxPlotThin(dc,x,y);")
    )
    r = dc("DCAlias")
    append(
        """CDC *DCAlias(CDC*dc){
  CDC*res=gxReserve();if(!res)return NULL;
"""
        + r[r.index("  MemCpy(res,") : r.index("  res->win_task")].replace(
            "MemCpy", "memcpy"
        )
        + """
  res->depth_buf=NULL;DCRst(res);gxMeta(res)->alias=1;return res;}"""
    )
    r = dc("DCDel")
    append(
        r[: r.index("  if (dc->dc_signature")]
        + """  GXDevice*m=gxMeta(dc); if(!m->handle||gxPenHandle(m->handle))return;
  if(!m->alias)
"""
        + r[r.index("    Free(dc->body);") : r.index("  Free(dc->depth_buf);")]
        + """
  if(!m->sharedDepth)Free((U8*)dc->depth_buf);
  Free((U8*)m->ownR);
  memset(m,0,sizeof *m);
}"""
    )
    # Frame and presented image are separate. The latter doubles as
    # the retained pixel cache while the user has zoom turned off.
    append("U8 screenImage[4096*4096];")
    # The page surfaces are not heap nodes. Make an aligned, owned
    # copy of their indexed pixels just as MAllocIdent does for a guest DC.
    append("""U8 *gxCopyBody(CDC *src,CDC *dst,CTask *task) {
  if(src->body!=frame.body&&src->body!=screenImage&&src->body!=demo.body&&src->body!=gxOverlay)
    return MAllocIdent(src->body,task);
  dst->width_internal=(src->width+7)&~7;
  U8 *p=CAlloc(dst->width_internal*dst->height,task);
  if(p)for(I64 y=0;y<dst->height;y++)
    memcpy(p+y*dst->width_internal,src->body+y*src->width_internal,src->width);
  return p;
}""")
    r = dc("DCCopy").replace("task=NULL", "task")
    # Preserve the newly allocated handle and detach all owned allocations
    # before taking a failure path. Matrices can point into guest arrays.
    r = r[:r.index("  if (dc->dc_signature")] + """
  if(!task)task=Fs==&program?sys_focus_task:Fs;
  if(!gxReady(dc)||!(res=gxReserve()))return NULL;
  GXDevice *m=gxMeta(res),*src=gxMeta(dc);
  U32 handle=m->handle;
  *m=*src;
  m->handle=handle;m->alias=m->primary=m->sharedDepth=0;m->owner=task;m->ownR=m->r=NULL;
  *res=*dc;res->body=NULL;res->depth_buf=NULL;
  if(dc==&demo)memcpy(m->palette,gr_palette_std,sizeof gr_palette_std);
  if(src->r){
    m->ownR=(I64*)MAlloc(128,task);
    if(!m->ownR){DCDel(res);return NULL;}
    memcpy(m->ownR,src->r,128);
    DCMat4x4Set(res,m->ownR);
  }
""" + r[r.index("  res->body=MAllocIdent"):]
    append(
        r.replace("MAllocIdent(dc->body,task)", "gxCopyBody(dc,res,task)")
        .replace("MAllocIdent(dc->depth_buf,task)", "(I32*)MAllocIdent((U8*)dc->depth_buf,task)")
        .replace("  return res;", """  if(!res->body||(dc->depth_buf&&!res->depth_buf)){
    DCDel(res);return NULL;
  }
  return res;""")
    )
    r = dc("DCSize")
    append(
        r.replace("MSize2(dc)+", "sizeof(GXDevice)+").replace(
            "+MSize2(dc->depth_buf)", "+MSize2((U8*)dc->depth_buf)"
        )
    )
    r = get("SpriteNew", "DC2Sprite")
    r = (
        r.replace("sprite_elem_base_sizes", "gxSizes")
        .replace("tmpg=CAlloc(", "tmpg=(CSprite*)CAlloc(")
        .replace(
            "gxSizes[SPT_END])\n  (U8 *)-offset(CSprite.start);",
            "gxSizes[SPT_END],NULL);if(!tmpg)return NULL;",
        )
    )
    append(
        r.replace("tmpg->pwhu.width", "tmpg->x2")
        .replace("tmpg->pwhu.height", "tmpg->y2")
        .replace("tmpg->pwhu.", "tmpg->")
        .replace("MemCpy(&tmpg->u", "memcpy((U8*)tmpg+17")
        .replace("tmpg(U8 *)+offset(CSprite.start)", "(U8*)tmpg")
    )
    # Signed coordinates are native to this extent visitor. Avoid creating
    # a fake 2GiB bitmap and the corresponding positive-origin translation.
    r = get("GrSpritePlot", "SpriteExtents")
    append(
        """Bool SpriteExtents(I64 id,I64*min_x,I64*max_x,I64*min_y,I64*max_y){
 GXDevice*dc=&gxMeasure;
 DCExtentsInit(dc);
 if(!gxSprite(&dc->dc,0,0,0,id,0))return FALSE;
"""
        + r[r.index("  if (min_x)") : r.index("  DCDel(dc);")]
        + """
 return dc->min_x<=dc->max_x && dc->min_y<=dc->max_y;}"""
    )
    r = get("GrSpritePlot", "Sprite2DC")
    append(
        r.replace("U8 *elems", "I64 elems")
        .replace("  SpriteExtents(", "  if(!SpriteExtents(")
        .replace("&max_y);", "&max_y))return NULL;")
        .replace("  Sprite3(res,", "  if(!res)return NULL;gxSprite(res,")
        .replace(",0,elems);", ",0,elems,0);")
    )
    for name in ["DCMono", "DCColorChg"]:
        append(dc(name).replace("=TRANSPARENT", "").replace("true_color=0", "true_color")
               .replace("=COLOR_MONO", ""))
    # Keep the V5.03 histogram, scan order and tie breaking. The
    # inner raster pass runs beside GrPeek and GrPlot so it needs no
    # guest service call per neighbor or unbounded loop budget.
    raw=fn("Adam/God/GodDoodle","GodDoodleSmooth")
    scan=raw[raw.index("  I64 i,x,y,x1,y1,c,"):raw.index("  DCDel(dc);")]
    scan=scan.replace("best=BLACK", "best=0").replace("god.doodle_dc","target").replace("0<=c<=15","(U64)c<=15")
    scan=scan.replace("MemSet(histogram,0,sizeof(histogram));","memset(histogram,0,sizeof(histogram));")
    append("U0 gxDoodleSmooth(CDC *target,CDC *dc,I64 num){\n"+scan+"}\n")
    save("graphicsdc", "".join(s))
    # 631 is DCDel, already in the built-in function table.
    calls.append("case 631: if(gxProjecting)memoryFault=1;else if(a)DCDel(gxLookup(a));return 0;\n")

    def more(i, name, lo, hi, expr, nv=0):
        lib.append(f'{{"{name}",{i},{lo},{hi},{nv}}},\n')
        calls.append(f"case {i}: {expr}\n")

    # Use the ISO header between CDC.start and CDC.end. The live browser
    # context is an opaque handle, never a guest-native structure overlay.
    codec = """
#define DCSF_COMPRESSED 1
#define DCSF_PALETTE_GET 2
#define DCF_COMPRESSED 1
#define DCF_PALETTE 2
typedef struct __attribute__((packed)) {
  I64 cdt;
  I32 x0,y0,width,width_internal,height,flags;
} GXDiskHeader;
_Static_assert(sizeof(GXDiskHeader)==32,"V5.03 GR header");
static int MemCmp(U8 *a,U8 *b,int n);
"""
    r = dc("DCSave")
    r = (
        r.replace("I64 *_size=NULL,I64 dcsf_flags=DCSF_COMPRESSED", "I64 *_size,I64 dcsf_flags")
        .replace("CBGR48", "U64").replace("COLORS_NUM", "16")
        .replace("body_size);\n    body_size=arc", "body_size,NULL);\n    if(!arc)return NULL;\n    body_size=arc")
        .replace("body=arc;", "body=(U8*)arc;")
        .replace("offset(CDC.end)-offset(CDC.start)", "sizeof(GXDiskHeader)")
        .replace("MemCmp(palette,gr_palette_std", "MemCmp((U8*)palette,(U8*)gr_palette_std")
        .replace("&dc->palette", "dc==&demo?gr_palette_std:gxMeta(dc)->palette")
        .replace("MemCpy", "memcpy").replace("Free(arc)", "Free((U8*)arc)")
        .replace("ptr=res=MAlloc(total_size);", "ptr=res=MAlloc(total_size,NULL);")
    )
    r = r[:r.index("#assert")] + """
  if(!res){Free((U8*)arc);return NULL;}
  GXDevice *m=gxMeta(dc);
  GXDiskHeader hdr={m->cdt,m->x0,m->y0,dc->width,dc->width_internal,dc->height,flags};
  memcpy(ptr,&hdr,sizeof hdr);
  ptr+=sizeof hdr;
""" + r[r.index("  if (flags&DCF_PALETTE)"):]
    codec += "static " + r + "\n"

    r = dc("DCLoad")
    r = r.replace("I64 *_size=NULL,CTask *task=NULL", "I64 *_size,CTask *task,I64 len")
    # Check file-controlled dimensions, stride, optional palette and archive
    # before reserving a surface. An input buffer can contain multiple records.
    r = r[:r.index("  if (!task)")] + """
  if(len<sizeof(GXDiskHeader))return NULL;
  GXDiskHeader hdr;
  memcpy(&hdr,ptr,sizeof hdr);
  ptr+=sizeof hdr;
  if(hdr.width<1||hdr.height<1||hdr.width>4096||hdr.height>4096||
     hdr.width_internal!=((hdr.width+7)&~7)||
     (hdr.flags & ~(DCF_COMPRESSED|DCF_PALETTE)))return NULL;
  I64 offset=sizeof hdr+((hdr.flags&DCF_PALETTE)?sizeof gr_palette_std:0);
  if(len<offset)return NULL;
  body_size=hdr.width_internal*hdr.height;
  if(hdr.flags&DCF_COMPRESSED){
    arc=(CArcCompress*)(src+offset);
    if(!validArchive(arc,len-offset)||arc->expanded_size!=body_size)return NULL;
  }else if(len-offset<body_size)return NULL;
  if(!task)task=Fs==&program?sys_focus_task:Fs;
  res=gxReserve();
  if(!res)return NULL;
  DCRst(res);
  GXDevice *m=gxMeta(res);
  m->cdt=hdr.cdt;m->x0=hdr.x0;m->y0=hdr.y0;
  res->width=hdr.width;res->width_internal=hdr.width_internal;
  res->height=hdr.height;res->flags=hdr.flags;
""" + r[r.index("  if (res->flags&DCF_PALETTE)"):]
    r = (
        r.replace("CBGR48", "U64").replace("COLORS_NUM", "16")
        .replace("&res->palette", "m->palette").replace("MemCpy", "memcpy")
        .replace("arc=ptr;", "arc=(CArcCompress*)ptr;")
        .replace("    memcpy(res->body", "    if(res->body)memcpy(res->body")
    )
    # DCRst initializes the pen and fixed-point transform defaults above.
    # The identity matrix uses the same lazy allocation as DCNew.
    r = r[:r.index("  res->thick=1;")] + """
  if(!res->body){DCDel(res);return NULL;}
""" + r[r.index("  if (_size)"):]
    codec += "static " + r + "\n"
    save("graphicscodec", codec)
    more(1435, "DCLoad", 1, 3, """{
 I64 len=available(a,0),n=0;
 CTask *owner=c?gxTaskByPtr(c):NULL;
 U8 *out=b?checked(b,8,1):NULL;
 if(len<32||(b&&!out)||(c&&!owner))return 0;
 dc=DCLoad((U8*)(U32)a,&n,owner,len);
 if(dc&&out)memcpy(out,&n,8);
 return gxHandle(dc);}""")
    more(1436, "DCSave", 1, 3, """{
 I64 n=0;
 U8 *out=b?checked(b,8,1):NULL;
 if((b&&!out)||!(dc=gxLookup(a)))return 0;
 U8 *data=DCSave(dc,&n,c);
 if(data&&out)memcpy(out,&n,8);
 return (U32)data;}""")
    more(1437, "DCMono", 1, 4, "if((dc=gxTarget(a)))DCMono(dc,b,c,d);return 0;", 1)
    more(1438, "DCColorChg", 2, 3, "return (dc=gxTarget(a))?DCColorChg(dc,b,c):0;")
    more(1439, "DCCopy", 1, 2, """{
 CTask *owner=b?gxTaskByPtr(b):NULL;
 return b&&!owner?0:gxHandle(DCCopy(gxLookup(a),owner));}""")
    more(3995, "PortDoodleSmooth", 3, 3, """{
 CDC *copy=gxLookup(b);
 if((dc=gxLookup(a)) && copy && dc!=copy && dc->width==copy->width &&
    dc->height==copy->height && (U64)c<=9)
   gxDoodleSmooth(dc,copy,c);
 return 0;}""",1)
    more(1431, "DCExt", 5, 6, """{
 CTask *owner=f?gxTaskByPtr(f):NULL;
 if((f&&!owner)||!(dc=gxLookup(a)))return 0;
 return gxHandle(DCExt(dc,(I32)b,(I32)c,(I32)d,(I32)e,owner));}""")
    more(1432, "DCDiff", 2, 2, """{
 CDC *update=gxLookup(b);dc=gxLookup(a);
 if(!dc||!update||dc->width!=update->width||dc->height!=update->height)return 0;
 return gxHandle(DCDiff(dc,update));}""")
    more(1434, "GrPlot1", 3, 3,
         "return gxReady(dc=gxTarget(a))?gxLinePlot((U8*)dc,(I32)b,(I32)c,gxMeta(dc)->db_z):0;")
    more(1433, "GrLinePlot", 4, 4,
         "return gxReady(dc=gxTarget(a))?gxLinePlot((U8*)dc,(I32)b,(I32)c,d):0;")
    more(632, "DCNew", 2, 3, """{
 CTask *owner=c?gxTaskByPtr(c):NULL;
 if(c&&!TaskValidate(owner))return 0;
 return gxHandle(gxDCNewFor(a,b,owner));}""")
    more(633, "DCClear", 0, 1, "if((dc=gxTarget(a)))DCClear(dc);return 0;", 1)
    more(634, "DCRst", 1, 1, "if(gxProjecting)memoryFault=1;else if((dc=gxLookup(a)))DCRst(dc);return 0;", 1)
    more(
        635,
        "DCExtentsInit",
        0,
        1,
        "if((dc=gxTarget(a)))DCExtentsInit(gxMeta(dc));return 0;",
        1,
    )
    more(636, "DCSize", 1, 1, "return DCSize(gxLookup(a));")
    more(637, "DC2Sprite", 1, 1, "return (dc=gxLookup(a))?(U32)DC2Sprite(dc):0;")
    more(638, "SpriteExtents", 1, 5, "return gxExtents(a,b,c,d,e);", 1)
    more(639, "Sprite2DC", 1, 1, "return gxHandle(Sprite2DC(a));")
    more(640, "GrBlot", 4, 4, "return gxBlot(a,b,c,d);")
    calls.append(
        """case GX_FIELD_GET:case GX_FIELD_SET:return gxField(a,b,c,id==GX_FIELD_SET);
case GX_OFFSETS:if((U64)b>7){memoryFault=1;return 0;}return a?gr_y_offsets[b]:gr_x_offsets[b];
case GX_WIN_Z:return (U32)windowOwners;
case GX_LINE3:
 if(gxReady(dc=gxTarget(a)))
  return GrLine3(dc,(I32)b,(I32)(b>>32),(I32)c,(I32)(c>>32),(I32)d,(I32)(d>>32),e,f);
 return 0;
"""
    )
