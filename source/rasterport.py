"""Portable HolyC bodies for the five GrAsm operations on guest arrays.

Use the ISO function declarations and the guest font and lookup tables.
The indexed row writer takes a caller-supplied linear-memory buffer. The
old hardware-specific bit reversal has no role on the canvas.
"""
import re


def adapt(raw):
    start=raw.index("asm {")
    records=re.findall(r"(public )?_extern (_[A-Z0-9_]+) ((?:U0|Bool) \w+\([^;]*\));",raw)
    assert [r[1] for r in records]==[
        "_GR_ROP_EQU_U8_NO_CLIPPING","_IS_PIX_COVERED0","_GR_UPDATE_LINE64",
        "_GR_UPDATE_LINE64_FLUSH_CACHE","_DC_BLOT_COLOR4"]
    signatures=[(pub+sig).replace("_vga","_surface") for pub,_,sig in records]
    code=signatures[0]+"""
{
  I64 i;
  U64 bits,mask,ink,*row;
  if (!dst || width_internal<FONT_WIDTH || width_internal>0x12492490) return;
  if (!PortBuffer(dst,(FONT_HEIGHT-1)*width_internal+FONT_WIDTH,TRUE) ||
      !PortBuffer(text.font,2048,FALSE) || !PortBuffer(gr.to_8_bits,2048,FALSE) ||
      !PortBuffer(gr.to_8_colors,2048,FALSE)) return;
  bits=text.font[ch&255];
  if (ch&ATTRF_UNDERLINE) bits|=0xff00000000000000;
  if (!bits) return;
  ink=gr.to_8_colors[(ch>>8)&255];
  for (i=0;i<FONT_HEIGHT;i++) {
    row=dst+i*width_internal;
    mask=gr.to_8_bits[bits&255];
    *row=(*row&~mask)|(ink&mask);
    bits>>=8;
  }
}
"""+signatures[1]+"""
{
  if (!TaskValidate(task)) return FALSE;
  x>>=3;
  y>>=3;
  if (x<0 || x>=TEXT_COLS || y<0 || y>=TEXT_ROWS) return FALSE;
  if (!PortBuffer(gr.win_z_buf,(y*TEXT_COLS+x+1)*2,FALSE)) return FALSE;
  return (task->win_z_num&65535)<gr.win_z_buf[y*TEXT_COLS+x];
}
"""
    for index in (2,3):
        code+=signatures[index]+"""
{
  U64 *surface,*src,*cache;
  I64 i;
  if (d<=0 || d>0xfffffff || !PortBuffer(_surface,8,TRUE) ||
      !PortBuffer(_src,8,TRUE) || !PortBuffer(_dst,8,TRUE)) return;
  surface=*_surface;
  src=*_src;
  cache=*_dst;
  if (!PortBuffer(surface,d*8,TRUE) || !PortBuffer(src,d*8,FALSE) ||
      !PortBuffer(cache,d*8,TRUE)) return;
  for (i=0;i<d;i++) {
    """+("if (cache[i]==src[i]) continue;" if index==2 else "")+"""
    cache[i]=src[i];
    surface[i]=src[i];
  }
  *_surface=surface+d;
  *_src=src+d;
  *_dst=cache+d;
}
"""
    # A software Color4 bitmap is four arrays of bytes. The low nibble
    # of each pixel contributes a bit to each corresponding packed byte.
    # A multiply gathers bits at offsets 0,8,...,56 into one byte.
    code+=signatures[4]+"""
{
  I64 i,p;
  U64 pixels,shuffled;
  if (cnt<=0 || cnt>0xfffffff || !PortBuffer(dst,cnt*4,TRUE) ||
      !PortBuffer(img,cnt*8,FALSE) || !PortBuffer(img_cache,cnt*8,TRUE)) return;
  for (i=0;i<cnt;i++) {
    pixels=img[i];
    if (pixels==img_cache[i]) continue;
    img_cache[i]=pixels;
    for (p=0;p<4;p++) {
      shuffled=((pixels>>p)&0x0101010101010101)*0x0102040810204080;
      dst[p*cnt+i]=shuffled>>56;
    }
  }
}
"""
    assert not re.search(r"(?i)\b(asm|_extern)\b|vga",code)
    padding=raw[start:].count("\n")-code.count("\n")
    assert padding>0
    return raw[:start]+code+"\n"*padding
