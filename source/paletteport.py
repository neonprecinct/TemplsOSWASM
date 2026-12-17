"""Keep V5.03 palette math and cooperative locking in mounted and AOT HolyC."""
import re


def adapt(raw,expected=3):
    def port(m):
        name=m[1]
        body=m[2]
        a=body.index("  PUSHFD")
        b=body.index("  while (LBts")
        c=body.index("    Yield;")+len("    Yield;")
        d=body.index("  LBtr(")
        # There is no hardware run-level bit in the page. Shared palette
        # state is synchronous, and a contended semaphore retains Yield.
        lead=body[:body.index("  if (!Bt(")]
        if name=="GrPaletteIndicesSet":
            paint="  for (i=0;i<COLORS_NUM;i++)\n    PortPalette(2,i);"
        elif name=="GrPaletteColorSet":
            rgb=re.findall(r"OutU8\(VGAP_PALETTE_DATA,(bgr48\.\w>>10)\);",body)
            assert rgb==["bgr48.r>>10","bgr48.g>>10","bgr48.b>>10"]
            paint="  PortPalette(1,color_num,"+",".join(rgb)+");"
        else:
            assert name=="GrPaletteColorGet"
            lead+="  CBGR48 color;\n"
            paint="  color=PortPalette(0,color_num);\n"
            for channel in "rgb":
                component=re.search(r"res\."+channel+r"=[^;]+;",body)[0]
                paint+="  "+component.replace("InU8(VGAP_PALETTE_DATA)","color."+channel)+"\n"
        assert a<b<c<d
        code=lead+body[b:c]+"\n"+paint+"\n"+body[d:].replace("  POPFD\n","")
        pad=body.count("\n")-code.count("\n")
        assert pad>=0
        return name+code+"\n"*pad
    edited,n=re.subn(r"(GrPalette(?:IndicesSet|ColorSet|ColorGet))(\([^)]*\)\n\{.*?\n\})",port,raw,flags=re.S)
    assert n==expected and not re.search(r"\b(CLI|POPFD|PUSHFD|InU8|OutU8)\b",edited)
    return edited
