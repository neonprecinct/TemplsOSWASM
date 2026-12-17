"""Compile mounted GrScrn with linear indexed contexts and checked output."""
import re


def adapt(raw):
    def rewrite(name,transform):
        nonlocal raw
        start=raw.index("\n{",raw.index("U0 "+name+"("))+1
        end=raw.index("\n}",start)+2
        original=raw[start:end]
        body=transform(original)
        # Diagnostics below this unit still point at the unmodified ISO.
        extra=original.count("\n")-body.count("\n")
        if extra<0:
            body=re.sub(r"\n\s*", " ",body,count=-extra)
            extra=original.count("\n")-body.count("\n")
        assert extra>=0,name
        raw=raw[:start]+body+"\n"*extra+raw[end:]
    # A browser owns only the cooperative processor. Preserve both task
    # walks and WinMgr exception handling without CPU idle feedback.
    for name in ("GrUpdateTaskWin","GrUpdateTaskODEs"):
        rewrite(name,lambda s:s.replace("VGAFlush;","").replace("Sleep(3000);",""))
    def tasks(s):
        s=s.replace("task1=task=cpu_structs[i].seth_task;", "task1=task=sys_winmgr_task;")
        s=s.replace("GrUpdateTaskODEs(task);","if(task->next_ode)GrUpdateTaskODEs(task);")
        return s[:s.index("  ode_alloced_factor=")]+s[s.index("  sys_task_being_scrn_updated=NULL;"):]
    rewrite("GrUpdateTasks",tasks)
    rewrite("GrFixZoomScale",lambda s:s.replace("GR_WIDTH","gr.dc1->width").replace("GR_HEIGHT","gr.dc1->height"))
    check="""Bool GrPackedSurfaceOK(CDC *dc)
{
  if(!PortBuffer(dc,sizeof(CDC),FALSE) || MSize(dc)!=sizeof(CDC) ||
      dc->dc_signature!=DCS_SIGNATURE_VAL || dc->width<1 || dc->width>4096 ||
      dc->height<1 || dc->height>4096 ||
      dc->width_internal!=((dc->width+7)&~7))return FALSE;
  return PortBuffer(dc->body,dc->width_internal*dc->height,TRUE);
}
Bool GrPackedScreenOK(CDC *dc)
{
  return GrPackedSurfaceOK(dc) && dc->width==TEXT_COLS*FONT_WIDTH && dc->height==TEXT_ROWS*FONT_HEIGHT;
}"""
    raw=raw.replace("\n\nU0 GrFixZoomScale(", "\n"+" ".join(check.split())+"\nU0 GrFixZoomScale(")
    def zoom(s):
        # Preserve the horizontal and vertical replication loops. A color
        # index already contains the whole pixel, so no plane or bit table.
        rows=s[s.index("    row=d3;"):s.index("    src+=d6;")]
        rows=rows.replace("src3=&map[*src2++];","value=*src2++;").replace("*dst++=*src3;","*dst++=value;").replace("src3+=256;","")
        # Replicate rows with the checked guest copy after the first
        # horizontal expansion. No per-pixel loop for a unit scale.
        rows=rows.replace("while (k--) {","while (k--) { if(k!=z-1){MemCpy(dst,dst-d4,d4);dst+=d4;continue;}")
        return """{
  if(!GrPackedScreenOK(gr.dc1)||!GrPackedScreenOK(gr.zoomed_dc))return;
  GrFixZoomScale;
  I64 row,col,k,l,z=gr.scrn_zoom,d4=gr.dc1->width_internal,d2=d4/z,
      d5=d4-d2*z,d3=gr.dc1->height/z,d7=gr.dc1->height%z*d4;
  U8 *src=gr.dc1->body+gr.sx+gr.sy*d4,*src2,value,*dst=gr.zoomed_dc->body;
  if(z==1){MemCpy(dst,src,d4*d3);return;}
"""+rows+"}"
    rewrite("GrZoomInScrn",zoom)
    def plane(s):
        # The source's RSI stores write eight adjacent 8-byte color runs.
        if "reg RSI" in s:
            assert s.count("MOV\tU64 [RSI],R13")==8 and s.count("ADD\tRSI,R12")==7
            s=s.replace("I64 reg RSI *dst=gr.dc2->body,reg R13 c","U8 *dst=gr.dc2->body; I64 c").replace("reg R12 ","")
            a,b=s.index("      MOV"),s.index("      dst(U8 *)+=w2;")
            s=s[:a]+"""      for (i=0;i<FONT_HEIGHT;i++) {
        U64 *row_ptr=dst+i*w1;
        *row_ptr=c;
      }
      dst+=7*w1;
"""+s[b:]
        else:
            s=s.replace("I64 i,j,cur_ch,*dst=gr.dc2->body,","U8 *dst=gr.dc2->body; I64 i,j,cur_ch,")
        s=s.replace("dst(U8 *)","dst")
        guard="""if(!GrPackedScreenOK(gr.dc2) || !PortBuffer(gr.text_base,TEXT_ROWS*TEXT_COLS*4,FALSE) ||
         !PortBuffer(gr.to_8_colors,2048,FALSE) || !PortBuffer(gr.to_8_bits,2048,FALSE))return;"""
        return s.replace("\n","\n  "+" ".join(guard.split())+" ",1)
    rewrite("GrUpdateTextBG",plane)
    rewrite("GrUpdateTextFG",plane)
    def blot(s):
        # The application's graphics layer remains at its native size.
        # Copy only the shared rectangle, preserving transparent pixels.
        s=s.replace("  U8  *src", "  if(!GrPackedSurfaceOK(dc)||!GrPackedSurfaceOK(img))return; U8  *src")
        s=s.replace("I64 j,k,d0=img->width_internal*img->height;",
                    "I64 j,k,y,d0=MinI64(dc->width,img->width),h=MinI64(dc->height,img->height);")
        s=s.replace("  for (k=0;", "  for(y=0;y<h;y++){src=img->body+y*img->width_internal;b0=dc->body+y*dc->width_internal;for (k=0;")
        return s[:-1]+"}}"
    rewrite("DCBlotColor8",blot)
    # Use the same glyphs and indexed cells for the raw console.
    rewrite("GrUpdateTextModeText",lambda s:"{GrUpdateTextBG;GrUpdateTextFG;}")
    def present(s):
        select=s[s.index("  if (gr.scrn_zoom==1)"):s.index("  dst=gr.scrn_image->body;")]
        return """{
  U8 *src;
  if(!GrPackedScreenOK(gr.dc1)||!GrPackedScreenOK(gr.zoomed_dc)||!GrPackedScreenOK(gr.scrn_image))return;
  GrFixZoomScale;
"""+select+"""  CDC *dest=gr.scrn_image;
  MemCpy(dest->body,src,dest->width_internal*dest->height);
  PortFrame(4,dest->body,dest->width_internal);
}"""
    rewrite("GrUpdateVGAGraphics",present)
    def update(s):
        draw=s[s.index("    GrUpdateTextBG;"):s.index("  }\n\n  dc=DCAlias(")]
        final=s[s.index("  dc=DCAlias("):s.rindex("  if (!Bt(&sys_run_level")]
        return """{
  CDC *dc;
  if (!GrPackedScreenOK(gr.dc2)||!GrPackedScreenOK(gr.dc1))return;
"""+draw+final.replace("  dc->flags","  if(!dc)return; dc->flags")+"""  MemCpy(gr.dc1->body,gr.dc2->body,gr.dc2->height*gr.dc2->width_internal);
  GrUpdateVGAGraphics;
}"""
    rewrite("GrUpdateScrn",update)
    assert not re.search(r"\b(MOV|ADD|OutU8|VGAFlush|reg|vga|vga_alias|vga_text_alias)\b",raw)
    return raw
