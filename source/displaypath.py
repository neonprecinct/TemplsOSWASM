"""Adapt the V5.03 final screen pass to an indexed, retained canvas."""

import re


def capture(s):
    # The page already holds a composited surface. Never re-enter a
    # sleeping draw callback just to read it. If the command changed
    # zoom since the last paint, project it at the requested scale now.
    begin = s[:s.index("  U8 *dst;")]
    select = s[s.index("  if (include_zoom)"):s.index("  dst=MAlloc(")]
    select = select.replace("    dc=DCCopy(gr.scrn_image,task);", """  {
    GrFixZoomScale;
    if(gr.scrn_zoom!=1)GrZoomInScrn;
    dc=PortScreen(20,gr.scrn_zoom!=1,task);
  }""").replace("dc=DCCopy(gr.dc1,task);","dc=PortScreen(20,FALSE,task);")
    select = select.replace("  dc->flags", "  if(!dc)return NULL;\n  dc->flags")
    # One color byte per pixel. No plane conversion or VGA bitmap flag.
    return begin + select + s[s.index("  return dc;"):]


def scale(s):
    # Each unexpanded pixel already contains its four-bit color index.
    # Keep the ISO row and vertical repetition loops. The inner expansion
    # below writes one bounded span into the retained image.
    header=s[:s.index("  I64 plane,")]+"""  I64 row,k,l,z=gr.scrn_zoom,h=PortScreen(7,0),
    d4=PortScreen(6,0),d2=d4/z,d3=h/z,d7=h%z,
    src=gr.sx+gr.sy*d4,dst=0;
  PortScreen(27,0);
"""
    rows=s[s.index("    row=d3;"):s.index("\tsrc2=src;")]
    rows+="        PortScreen(25,src,dst++,d2,z,k);\n"
    rows+=s[s.index("      }\n      src+=d4;"):s.index("      *dst++=0;\n    src+=d6;")]
    return header+rows.replace("gr.scrn_zoom","z")+"      PortScreen(26,dst++);\n}"


def present(s):
    # Preserve both V5.03 row walks without the PC port writes. At
    # unit scale the second walk only visits the invalidated rows.
    head="""{
  I64 row,flush;
  GrFixZoomScale;
  flush=PortScreen(21,0);
  if(gr.scrn_zoom!=1) {
    GrZoomInScrn;
    return;
  }
"""
    rows=re.findall(r"row=gr\.zoomed_dc->height;\s+while \(row--\)\s+GrUpdateLine64(?:FlushCache)?\(&vga,&src,d,&dst\);",s)
    assert len(rows)==2 and "FlushCache" in rows[0]
    full=rows[0].replace("gr.zoomed_dc->height","PortScreen(7,0)").replace(
        "GrUpdateLine64FlushCache(&vga,&src,d,&dst)","PortScreen(22,row)")
    diff=rows[1].replace("gr.zoomed_dc->height","PortScreen(23,0)").replace(
        "GrUpdateLine64(&vga,&src,d,&dst)","PortScreen(24,row)")
    return head+"  if(flush){\n      "+full+"\n  }else{\n      "+diff+"\n  }\n}"


def emit(fn, src, save):
    # GrZoomInScrn's horizontal pixel replication, specialized to
    # indexed pixels and an unaligned final scanline remainder.
    zoom = fn("Adam/Gr/GrScrn", "GrZoomInScrn")
    run = zoom[zoom.index("\tsrc2=src;"):zoom.index("      }\n      src+=d4;")]
    run = run.replace("src3=&map[*src2++];", "U8 value=*src2++;")
    run = run.replace("*dst++=*src3;", "*dst++=value;").replace("src3+=256;", "")
    run = run.replace("gr.scrn_zoom","z")
    save("zoom", """static void expandZoomRow(U8 *dst,U8 *src,int d2,int z,int d5){
  U8 *src2;
  I64 col,l;
""" + run + "}\n")
    asm = src("Adam/Gr/GrAsm")
    line = asm[asm.index("_GR_UPDATE_LINE64::"):asm.index("_GR_UPDATE_LINE64_FLUSH_CACHE::")]
    assert "CMP\tU64 [RDI],RAX" in line and "MOV\tU64 [RDI],RAX" in line
