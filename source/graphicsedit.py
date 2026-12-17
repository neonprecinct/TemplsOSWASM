"""Lower the editor's V5.03 guest records against opaque display handles."""

import re
from pathlib import Path


def adapt(f, text):
    if f.path=="Demo/Graphics/Speedline.HC" and f.name=="SpeedLineDemo":
        # The ISO exits on the first keystroke. Reserve Ctrl-S/O for one
        # non-destructive drawing checkpoint in Home. A standard GR image
        # comes first so GRRead can show it. Keep the speed brush settings
        # in an optional trailer, written in one file with that image.
        text=text.replace("  CDC *dc=DCAlias;", """  CDC *dc=DCAlias,*copy;
  U8 *image,*file;
  I64 size,bytes,*tail;
  Bool okay;""")
        return text.replace("      case MSG_KEY_DOWN:\n\tbreak;", """
      case MSG_KEY_DOWN:
        if(arg1==CH_CTRLS) {
          arg1=0;
          okay=FALSE;
          if(image=DCSave(dc,&size)) {
            if(file=MAlloc(size+24)) {
              MemCpy(file,image,size);
              tail=file+size;
              tail[0]='BrushV1';tail[1]=dc->color;tail[2]=dc->thick;
              okay=ToBool(FileWrite("~/Speedline.GR",file,size+24));
              Free(file);
            }
            Free(image);
          }
          if(!okay)PopUpOk("Could not save ~/Speedline.GR");
        } else if(arg1==CH_CTRLO) {
          arg1=0;
          okay=FALSE;
          if(file=FileRead("~/Speedline.GR",&bytes)) {
            if(bytes>=56 && (copy=DCLoad(file,&size))) {
              if(size+24==bytes && dc->width_internal==copy->width_internal &&
                  dc->width==copy->width && dc->height==copy->height) {
                tail=file+size;
                if(tail[0]=='BrushV1' && 0<=tail[1]<16 &&
                     0<=tail[2]<=I32_MAX) {
                  DCFill;GrBlot(dc,0,0,copy);
                  dc->color=color=tail[1];
                  dc->thick=tail[2];
                  okay=TRUE;
                }
              }
              DCDel(copy);
            }
            Free(file);
          }
          if(!okay)PopUpOk("Could not open ~/Speedline.GR");
        }
        break;""")

    if f.path == "Adam/DolDoc/DocPopUp.HC" and f.name == "PopUpGetStr":
        # Use the original multiline document editor in the caller's
        # continuation. A synchronous nested compilation cannot await keys.
        return """{
  U8 *res;
  PortLine(9);
  res=PopUpGetStr2(header,Fs);
  PortLine(10);
  return res;
}"""
    if f.path == "Adam/Gr/SpriteMain.HC" and f.name == "SMTextFamily":
        return text.replace("StrCpy(tmpg->ps.st,st);", "StrCpy(&tmpg->ps.st,st);")
    if ((f.path == "Adam/Gr/GrPrimatives.HC" and f.name in ("GrPrint3", "GrVPrint3")) or
            (f.path == "Adam/Gr/GrComposites.HC" and f.name in ("GrTextBox3", "GrTextDiamond3"))):
        # Project the anchor through the active device callback, including
        # custom transforms installed by the calling HolyC application.
        if f.name == "GrTextDiamond3":
            # The AOT symbol table contains integer constants. Carry
            # this translation unit's F64 macro through unchanged.
            source = (Path("T") / f.path).read_text("latin1")
            limit = re.search(r"#define DIAMOND_SLOPE_MAX\s+([0-9.]+)", source)[1]
            text = text.replace("DIAMOND_SLOPE_MAX", limit)
        return text
    if f.path == "Adam/Gr/GrMath.HC":
        # The ISO plotting API permits both a stoppable Bool callback and
        # U0 callbacks. Explicitly preserve the distinction at the Wasm ABI.
        return text.replace("(*fp_plot)(aux_data,", "PortPlot(fp_plot,aux_data,")
    if f.path in ("Adam/Gr/SpriteMain.HC", "Adam/Gr/SpriteEd.HC") and f.name in (
            "PopUpSpriteMain", "PopUpSpriteEd"):
        # A queued PopUp task would not run until the calling command exits.
        # The ISO menu would then rebuild the sprite from a still-empty
        # sidebar. Run its picker as a nested form in the active task.
        start = text.index('  st=MStrPrint("SpriteSideBarTask(')
        end = text.index("  }\n", text.index("    Kill(pu_task);", start)) + 4
        return text[:start] + r'''  CDoc *side;
  I64 picked;
  DocPrint(doc,"\n$$MU-UL,\"Sprite SideBar\",LE=-65536$$\n");
  do {
    res=PopUpMenu(doc);
    if (res==-65536) {
      side=DocNew;
      SpriteSideBarPickNew(side,*_head,*_cur_elem_num);
      picked=PopUpMenu(side);
      if (picked>=0) {
        *_cur_elem_num=picked;
        *_head=SpriteSideBar2SpriteQue(side,*_head,_cur_elem_num);
      }
      DocDel(side);
    }
  } while (res==-65536);
''' + text[end:]
    if f.path not in ("Adam/Gr/SpriteEd.HC", "Adam/Gr/SpriteNew.HC",
                      "Adam/Gr/SpriteSideBar.HC", "Adam/Gr/SpriteCode.HC",
                      "Adam/Gr/SpriteMesh.HC"):
        return text

    if f.name in ("SpriteElem2Code", "SpriteElem2Summary", "SpriteElemSize"):
        # CSpritePtStr.st[0] names the bytes immediately following its header.
        text = text.replace("tmpg->ps.st", "&tmpg->ps.st")
    if f.name == "SpriteElem2Code":
        # Keep DocPrint within its four-value variadic service. The ISO's
        # floating suffix is printed separately from the four coordinates.
        text = text.replace('"{%d,(%d,%d):(%d,%d),%0.4f}",tmpg->pwhas.sides,',
                            '"{%d,",tmpg->pwhas.sides); DocPrint(doc,"(%d,%d):(%d,%d)",')
        text = text.replace('"{(%d,%d):(%d,%d),%0.4f}"', '"{(%d,%d):(%d,%d)"')
        text = re.sub(
            r",\s*180/ã\*Wrap", ');DocPrint(doc,",%0.4f}",180/ã*Wrap', text)
    if f.name == "Code2SpriteElem":
        # BFieldOrU32 writes an unaligned 32-bit window. Reserve padding
        # after the last PolyPt byte, excluded by SpriteElemSize on export.
        text = text.replace("res=CAlloc(size+(g.npu.num*3+7)>>3);",
                            "res=CAlloc(size+((g.npu.num*3+7)>>3)+4);")
        # SpriteQue2Sprite copies SpriteElemSize bytes, including the
        # padded rows. Reject incomplete edits before creating a too-small
        # queued element. Apply the same dimension limit as gxElemSize.
        anchor = "      g.type=SPT_BITMAP;"
        assert text.count(anchor)==1
        text = text.replace(anchor, anchor + """
      if (g.pwhu.width<1 || g.pwhu.width>4096 ||
          g.pwhu.height<1 || g.pwhu.height>4096 ||
          num1!=SpriteElemSize(&g)-sprite_elem_base_sizes[SPT_BITMAP]) {
        QueVectU8Del(tmpv);
        LexExcept(cc,"Invalid bitmap dimensions or pixel count at ");
      }""")
        # The raw digit and pixel streams each own a temporary vector.
        eof = """LexExcept(cc,"Expecting '}' at ");"""
        streams = text.index("    case SPT_POLYPT:")
        tail = text[streams:]
        assert tail.count(eof)==3
        text = text[:streams] + tail.replace(eof, "{QueVectU8Del(tmpv);"+eof+"}",2)
    if f.name == "Code2Sprite":
        # The guest lexer consumes a contiguous source, so snapshot the
        # locked document and let CmpCtrlDel release that owned buffer.
        text = text.replace("CmpCtrlNew(,CCF_DONT_FREE_BUF)", "CmpCtrlNew(DocSave(doc))")
        text = text.replace("  LexAttachDoc(cc,,doc);", "")
        text = text.replace("  if (okay) {\n    CmpCtrlDel(cc); //TODO: can crash",
                            "  CmpCtrlDel(cc);\n  if (okay) {")
    if f.name == "SpriteSideBarPickNew":
        # SPf_SEL is the bit number, not the address of a variable.
        text = text.replace("&SPf_SEL", "SPf_SEL")
    if f.name == "SpriteTransformBitMap":
        # An image in the ISO borrows a raw body pointer. Use a live,
        # offscreen DC instead, copying the padded rows and rotation matrix.
        start = text.index("  img=CAlloc")
        stop = text.index("  dc3->color", start)
        text = text[:start] + """  if(!dc3)throw('Graphics');
  img=DCNew(tmpg->pwhu.width,tmpg->pwhu.height);
  if(!img){DCDel(dc3);throw('Graphics');}
  MemCpy(img->body,&tmpg->pwhu.u,img->width_internal*img->height);

""" + text[stop:]
        text = text.replace("Free(dc3->r);", "Mat4x4Equ(dc3->r,r);")
        text = text.replace("DCMat4x4Set(dc3,r);", "DCMat4x4Set(dc3,dc3->r);")
        text = text.replace("Free(img);", "DCDel(img);").replace("  dc3->r=NULL;", "")
        text = text.replace("  tmpg1->type=tmpg->type;", "  Free(elems);\n  tmpg1->type=tmpg->type;")
    if f.name == "MPDrawIt":
        text = text.replace("Gs->num", "0")
        text = text.replace("MemCpy(&dc->ls,&e->dc->ls,sizeof(CD3I32));",
                            "dc->ls.x=e->dc->ls.x;dc->ls.y=e->dc->ls.y;dc->ls.z=e->dc->ls.z;")
    if f.name == "DrawIt":
        text = text.replace("  F64 d;", "  F64 d; CD3I32 ls;")
        for axis in "xyz":
            text = text.replace(f"dc->ls.{axis}={axis};", f"ls.{axis}={axis};")
            text = text.replace(f"dc->ls.{axis}*=d;", f"dc->ls.{axis}=ls.{axis}*d;")
        text = text.replace("D3I32Norm(&dc->ls)", "D3I32Norm(&ls)")
        text = text.replace('GrPrint(dc,0,0,"%6.3f%% (%d,%d,%d)",e->view_scale*100,x,y,z);',
                            'U8 info[128];StrPrint(info,"%6.3f%% (%d,%d,%d)",e->view_scale*100,x,y,z);GrPrint(dc,0,0,"%s",info);')
        # There is one CPU in the page. The worker completes synchronously
        # and clears its bit before the overlay pass.
        text = text.replace("for (i=0;i<mp_cnt;i++)\n    JobQue(&MPDrawIt,e,i);", "MPDrawIt(e);")
        text = text.replace("while (e->mp_not_done_flags)\n    Yield;", "if(e->mp_not_done_flags)throw('Mesh');")
    return text


def library(loader, items, scopes, quote):
    """Bind a declaration-only group to its checked, per-file AOT scopes.

    The loader's own code (including Cd and #include) always runs. No
    application statements are supplied here. Verify that omitting the
    declarations at runtime cannot swallow an executable initializer.
    """
    from survey import mask, paired

    source = Path("T", loader).read_text("latin1")
    target = Path("sysunits.inc")
    base = len(target.read_text().splitlines())
    includes = re.findall(r'(?m)^#include "([^"]+)"', source)
    needs = 0
    assert base + len(includes) <= 64
    with target.open("a") as out:
        for i, name in enumerate(includes, base):
            path = str(Path(loader).with_name(name + ".HC"))
            data = Path("T", path).read_bytes().decode("latin1")
            assert "\0" not in data
            text = mask(data)
            pairs = paired(text)
            for f in items:
                if f.path != path:
                    continue
                pos = text.index(mask(f.head))
                brace = text.index("{", pos + len(f.head))
                text = text[:pos] + " " * (pairs[brace]+1-pos) + text[pairs[brace]+1:]
            text = re.sub(r"(?m)^#define\s+\w+[ \t]+\d+\s*$", "", text)
            text = re.sub(r"\bclass\s+\w+\s*\{[^{}]*\}\s*(?:\*\w+)?\s*;", "", text)
            assert not text.strip(), (path, text.strip()[:100])
            fields = ("T:/" + loader, "T:/" + loader + ".Z",
                      "T:/" + path, "T:/" + path + ".Z", data, "")
            out.write("{" + ",".join(map(quote, fields))
                      + f",{len(data)},{scopes[path]},{needs}}},\n")
            needs |= 1 << i
