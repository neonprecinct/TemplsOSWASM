"""Browser implementation of the four V5.03 GrTextBase assembly entries.

The original signatures and the entire HolyC remainder remain in the unit.
Use the page's checked U32 attribute cells, so the same GrUpdateTextBG/FG
passes and dirty-cell handling apply to writes made by this module.
"""
import re


def adapt(raw):
    start=raw.index("asm {")
    stop=raw.index("public U0 TextPrint")
    # Keep the ISO's types, argument order and defaults.
    found=re.findall(r"public _extern (_TEXT_[A-Z_]+) (Bool Text\w+\([^;]+\));",raw[start:stop])
    assert [e for e,_ in found]==["_TEXT_CHAR","_TEXT_LEN_STR","_TEXT_LEN_ATTR_STR","_TEXT_LEN_ATTR"]
    signatures=["public "+s for _,s in found]
    code=signatures[0]+"""
{
  I64 border=0;
  if (!TaskValidate(task)) return FALSE;
  if (allow_border) border=1;
  x+=task->scroll_x>>3;
  y+=task->scroll_y>>3;
  if (x < -border || y < -border) return FALSE;
  x+=task->win_left;
  y+=task->win_top;
  if (x<0 || x>=TEXT_COLS || x>task->win_right+border ||
      y<0 || y>=TEXT_ROWS || y>task->win_bottom+border) return FALSE;
  if (!PortBuffer(gr.text_base,(y*TEXT_COLS+x+1)*4,TRUE)) return FALSE;
  gr.text_base[y*TEXT_COLS+x]=d;
  return TRUE;
}
"""
    # All three span operators clip the source offset and destination in
    # the same way. Compute maximum width before adding len to avoid wrap.
    clip="""
{
  I64 i=0,n,start;
  if (!TaskValidate(task) || len<1) return FALSE;
  x+=task->scroll_x>>3;
  y+=task->scroll_y>>3;
  if (y<0) return FALSE;
  y+=task->win_top;
  if (y<0 || y>=TEXT_ROWS || y>task->win_bottom) return FALSE;
  if (x<0) {
    if (x<=-len) return FALSE;
    i=-x;
    x=0;
  }
  x+=task->win_left;
  if (x<0) {
    if (x<=i-len) return FALSE;
    i-=x;
    x=0;
  }
  if (x>task->win_right || x>=TEXT_COLS) return FALSE;
  n=TEXT_COLS-x;
  if (n>task->win_right-x+1) n=task->win_right-x+1;
  if (n>len-i) n=len-i;
  start=y*TEXT_COLS+x;
  if (!PortBuffer(gr.text_base,(start+n)*4,TRUE)) return FALSE;
"""
    for signature,fill in zip(signatures[1:],(
        "gr.text_base[start++]=(attr & ~255)|s[i++];",
        "gr.text_base[start++]=_attr[i++];",
        """if (gr.text_base[start]&255) break;
    gr.text_base[start++]=attr;""")):
        check=""
        if "TextLenStr(" in signature:
            check="  if (!PortBuffer(s,i+n,FALSE)) return FALSE;\n"
        elif "TextLenAttrStr(" in signature:
            check="  if (i+n>0x3fffffff || !PortBuffer(_attr,(i+n)*4,FALSE)) return FALSE;\n"
        code+=signature+clip+check+"""  while (n-->0) {
    """+fill+"""
  }
  return TRUE;
}
"""
    assert not re.search(r"\b(asm|_extern)\b",code)
    padding=raw[start:stop].count("\n")-code.count("\n")
    assert padding>0
    # A clipped rectangle wholly to the right has negative width.
    # Skip it before the original MemSetU32 call.
    raw=raw.replace("if (w=r-l+1)", "if ((w=r-l+1)>0)")
    return raw[:start]+code+"\n"*padding+raw[stop:]
