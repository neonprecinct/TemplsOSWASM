"""Mount GrDC against the ISO's actual packed, task-owned CDC record.

Body operations then compile to checked linear-memory accesses. Contexts
created by the separate window compositor remain opaque handles and are
not accepted as heap pointers. Final capture copies indexed pixels.
"""
from pathlib import Path
from survey import mask
import re


def adapt(raw):
    kernel=Path("T/Kernel/KernelA.HH").read_text("latin1")
    i=kernel.index("public class CDC\n")
    record=" ".join(mask(kernel[i:kernel.index("\n};",i)+3]).split())
    assert record.endswith("#assert !($$&7) };")
    # Insert the original layout into the existing blank line so every
    # diagnostic in the graphics unit keeps its original line number.
    source=raw.replace("\n\npublic U0 Mat4x4MulXYZ","\n"+record+"\npublic U0 Mat4x4MulXYZ")
    # Frames already contain the composed indexed bytes. Allocate the
    # result in the caller's guest heap with DCNew's own padded stride.
    start=source.index("  U8 *dst;",source.index("public CDC *DCScrnCapture"))
    end=source.index("  return dc;",start)
    replace="""  dc=DCNew(PortFrame(0),PortFrame(1),task);
  if (!dc) return NULL;
  if (!PortFrame(2+!!include_zoom,dc->body,dc->width_internal)) {
    DCDel(dc);
    return NULL;
  }
  dc->flags&=~DCF_SCRN_BITMAP;
"""
    source=source[:start]+replace+"\n"*(source[start:end].count("\n")-replace.count("\n"))+source[end:]
    # Validate full allocation boundaries, not just signatures at an
    # assumed offset. A stale context or an opaque handle has no record.
    validate="!PortBuffer(dc,sizeof(CDC),TRUE) || MSize(dc)!=sizeof(CDC) || dc->dc_signature!=DCS_SIGNATURE_VAL"
    source=source.replace("  DCRst(res);\n  res->dc_signature=DCS_SIGNATURE_VAL;",
                          "  res->dc_signature=DCS_SIGNATURE_VAL;\n  DCRst(res);")
    def guard(m):
        head=m[0]
        name=m[2]
        if name=="DCNew":
            # SpriteExtents requests an unbounded, metadata-only drawing
            # target. A real bitmap never receives this exception.
            return head+("if ((task && !TaskValidate(task)) || "
                         "(!((null_bitmap && !width && !height) || "
                         "(null_bitmap && width==I32_MAX && height==I32_MAX)) && "
                         "(width<=0 || height<=0 || width>4096 || height>4096)))return NULL;")
        if name=="DCLoad":
            return head+"if (!PortBuffer(src,offset(CDC.end),FALSE)) return NULL;"
        if not re.search(r"CDC\s*\*dc\b",m[3]): return head
        if name=="DCDepthBufAlloc":
            return head+("if ("+validate+" || !dc->body || dc->width<1 || dc->width>4096 || "
                         "dc->height<1 || dc->height>4096 || dc->width_internal!=((dc->width+7)&~7) || "
                         "!PortBuffer(dc->body,dc->width_internal*dc->height,TRUE)) return NULL;")
        ret="" if m[1]=="U0" else " 0"
        return head+"if ("+validate+") return"+ret+";"
    source=re.sub(r"public (\w+) \*?(\w+)\(([^)]*)\)\n\{",guard,source)
    # There is no addressable stride on the virtual extents canvas.
    source=source.replace("res->width_internal=(width+7)&~7;",
                          "if (null_bitmap && width==I32_MAX)res->width_internal=0;else res->width_internal=(width+7)&~7;")
    source=validate_storage(source)
    source=bitmap(source)
    assert "MSize(dc)!=sizeof(CDC)" in source
    assert source.count("\n")==raw.count("\n")
    return source


def validate_storage(source):
    # Alias pixel and depth allocations belong to the source CDC.
    # A freshly installed depth buffer belongs to the alias itself.
    release=("if (MSize(dc->depth_buf) && (!(dc->flags&DCF_ALIAS) || "
             "!PortBuffer(dc->alias,sizeof(CDC),FALSE) || "
             "dc->alias->depth_buf!=dc->depth_buf)) Free(dc->depth_buf);")
    assert source.count("Free(dc->depth_buf);")==2
    source=source.replace("Free(dc->depth_buf);",release)
    source=source.replace("  res=MAllocIdent(dc,task);",
                          "  res=MAllocIdent(dc,task);res->flags&=~DCF_ALIAS;res->alias=NULL;")
    # Preflight image geometry and all component sizes before any copy.
    header="""CDC *header=src;
      if ((_size && !PortBuffer(_size,8,TRUE)) || (task && !TaskValidate(task)) ||
          header->width<1 || header->width>4096 || header->height<1 || header->height>4096 ||
          header->width_internal!=((header->width+7)&~7)) return NULL;
      I64 head_size=offset(CDC.end);
      if (header->flags&DCF_PALETTE) head_size+=sizeof(CBGR48)*COLORS_NUM;
      I64 pixels=header->width_internal*header->height;
      if (header->flags&DCF_COMPRESSED) {
        if (!PortBuffer(src,head_size+sizeof(CArcCompress),FALSE)) return NULL;
        CArcCompress *a=src+head_size;
        if (a->expanded_size!=pixels || a->compressed_size<sizeof(CArcCompress) ||
            !PortBuffer(a,a->compressed_size,FALSE)) return NULL;
      } else if (!PortBuffer(src,head_size+pixels,FALSE)) return NULL;"""
    key="if (!PortBuffer(src,offset(CDC.end),FALSE)) return NULL;"
    source=source.replace(key,key+" ".join(header.split()))
    source=source.replace("res->body=ExpandBuf(arc,task);",
                          "res->body=ExpandBuf(arc,task);if(!res->body){Free(res);return NULL;}")
    source=source.replace("  if (dcsf_flags&DCSF_COMPRESSED) {",
        "  if (!PortBuffer(dc->body,body_size,FALSE) || (_size && !PortBuffer(_size,8,TRUE))) return NULL; if (dcsf_flags&DCSF_COMPRESSED) {")
    source=source.replace("arc=CompressBuf(dc->body,body_size);",
                          "arc=CompressBuf(dc->body,body_size);if(!arc)return NULL;")
    source=source.replace("  body_size=res->width_internal*res->height;",
                          "  res->flags&=~DCF_ALIAS;body_size=res->width_internal*res->height;")
    return source


def bitmap(source):
    # DocGR must not pass a heap pointer to the handle-based compositor.
    # Use SpriteNew's original converter with the concrete variable-sized
    # bitmap member. The payload starts immediately after the fixed header.
    sprite=Path("T/Adam/Gr/SpriteNew.HC").read_text("latin1")
    start=sprite.index("public U8 *DC2Sprite(")
    body=mask(sprite[start:sprite.index("\n}",start)+2])
    body=body.replace("CSprite *tmpg;", "CSpritePtWHU8s *tmpg;")
    body=body.replace("sprite_elem_base_sizes[SPT_BITMAP]","sizeof(CSpritePtWHU8s)")
    body=body.replace("sprite_elem_base_sizes[SPT_END]","sizeof(CSpriteBase)")
    body=body.replace("(U8 *)-offset(CSprite.start)","")
    body=body.replace("tmpg->pwhu.","tmpg->")
    body=body.replace("&tmpg->u","tmpg(U8 *)+sizeof(CSpritePtWHU8s)")
    body=body.replace("tmpg(U8 *)+offset(CSprite.start)","tmpg")
    body=body.replace("  tmpg=CAlloc","  if (!PortBuffer(tmpb,sizeof(CDC),FALSE) || "
        "MSize(tmpb)!=sizeof(CDC) || tmpb->dc_signature!=DCS_SIGNATURE_VAL || "
        "!PortBuffer(tmpb->body,tmpb->width_internal*tmpb->height,FALSE)) return NULL; tmpg=CAlloc")
    key='\n\n#help_index "Graphics/Sprite;Graphics/GR Files;'
    assert key in source and "MSize(tmpb)" in body
    source=source.replace(key, "\n"+" ".join(body.split())+key[1:])
    return source.replace("  DocSprite(doc,elems);","  if (elems) DocSprite(doc,elems);")


# The mounted GrDC record and the compositor's opaque CDC handles are
# distinct throughout. Keep the ISO layout under a private name in these
# AOT bodies so the ordinary CDC field service never sees a heap record.
UNIT="Adam/Gr/GrDC.HC"
PACKED={"DCNew","DCAlias","DCDel","DCRst","DCCopy","DCSave","DCLoad"}
DUAL={"DCTransform","DCLighting","DCMat4x4Set"}


def bindings(items):
    aliases=[]
    for name in sorted(DUAL|{"DCRst"}):
        i,=(i for i,f in enumerate(items) if f.path==UNIT and f.name==name)
        aliases.append(f'{{"PortPacked{name}",{i}}},')
    return aliases


def aot(f,original,layout):
    if f.path!=UNIT or f.name not in PACKED|DUAL:
        return original
    source=adapt(Path("T",UNIT).read_text("latin1"))
    start=source.index("{",source.index(f.head))
    code=source[start:source.index("\n}",start)+2]
    i=source.index("public class CDC ")
    record=source[i:source.index("public U0 Mat4x4MulXYZ",i)]
    # These compile-time assertions also hold in the mounted version.
    fields=layout["fields"]
    assert not layout["size"]%8 and fields["start"]["offset"]==0
    assert fields["end"]["offset"]==fields["palette"]["offset"]
    record=record.replace("#assert !($$&7)","")
    code=(code.replace("#assert !offset(CDC.start)","")
              .replace("#assert offset(CDC.end)==offset(CDC.palette)",""))
    head=original[:original.index("{")]
    if f.name in DUAL:
        # Calls from ordinary drawing code still take handles. The two
        # default callbacks and matrix setter also accept checked records.
        packed=re.sub(r"(?<!\.)\bdc\b","packed_dc",code[1:-1])
        packed="CGrPackedContext *packed_dc=dc;"+packed
        inner="if(PortBuffer(dc,sizeof(CGrPackedContext),TRUE)){"+packed+"\nreturn;}"
        return (re.sub(r"\bCDC\b","CGrPackedContext",record)+head+"{"+
                re.sub(r"\bCDC\b","CGrPackedContext",inner)+original[len(head)+1:])
    for name in sorted(DUAL|{"DCRst"}):
        code=re.sub(r"\b"+name+r"\b","PortPacked"+name,code)
    return re.sub(r"\bCDC\b","CGrPackedContext",record+head+code)
