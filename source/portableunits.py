"""Build source-level replacements for hardware-only parts of mounted demos."""

from pathlib import Path
import re
import minilecture
import singlecpu
import ostest

BALLOON = "Demo/Graphics/Balloon.HC"
PROGRESS = "Demo/Progress.HC"
# A wallpaper routine must outlive the command, including the byte
# attachments and global arrays used by its rendering loop.
WALLPAPERS = ("Demo/Graphics/WallPaperFish.HC", "Demo/Graphics/WallPaperCtrl.HC")


MUSIC = ("Demo/Snd/WaterFowl.HC", "Demo/AcctExample/TOS/TOSTheme.HC")
MINI="Demo/Lectures/MiniGrLib.HC"
PIXELS="Demo/Lectures/ScrnMemory.HC"
RATE="Demo/Lectures/GraphicsCPULoad.HC"
LECTURES=(MINI, PIXELS, RATE, minilecture.FILE)

def adapt(f, s):
    if f.path==ostest.FILE:
        return ostest.adapt(f,s)
    s = singlecpu.adapt(f, s)
    if f.path==minilecture.FILE:
        return minilecture.lower(f,s)
    if f.path=="Kernel/Display.HC" and f.name=="VGAFlush":
        # Invalidate the incremental browser raster. Nothing maps a
        # physical address or the former controller into guest memory.
        return s[:s.index("  LBts")]+"  PortBoot(5);\n}"
    if f.path==MINI:
        if f.name=="MGCircle":
            # The first radius is zero. Its circumference consists of the
            # center pixel. Skip the sine/cosine of an infinite angle.
            return s.replace("if (r<0) return;","if (r<0) return;\n  if (!r){MGPlot(x,y);return;}")
        if f.name=="MGUpdate":
            # The example itself constructs a packed monochrome bitmap,
            # leftmost pixel first. Expand each of the 256 byte patterns
            # once and blit from an ordinary indexed-colour CDC.
            return """{
  CDC *pic=DCNew(640,480);
  I64 i,j,pixels[256];
  U64 *row;
  if (!pic)return;
  for(i=0;i<256;i++) {
    pixels[i]=0;
    for(j=0;j<8;j++)
      if (i&(128>>j))pixels[i]|=15<<(8*j);
  }
  row=pic->body;
  for(i=0;i<640*480/8;i++)row[i]=pixels[image[i]];
  GrBlot(,0,0,pic);
  DCDel(pic);
}"""
        if f.name=="MiniGrLibDemo":
            return s.replace("Busy(1500000);","Sleep(1500);").replace("VGAFlush;", "DCFill;VGAFlush;")
    if f.path==PIXELS:
        if f.name=="PlotXY":
            return """{
  I64 ink=gr.dc->color;
  gr.dc->color=ink|GrPeek0(,x,y);
  GrPlot(,x,y);
  gr.dc->color=ink;
}"""
        if f.name=="Main":
            s=s[:s.index("  //This makes")]+"  DCFill(,BLACK);\n"+s[s.index("  OutU8(VGAP_DATA,RED)"):]
            s=re.sub(r"  OutU8\(VGAP_IDX,VGAR_MAP_MASK\);\n","",s)
            s=re.sub(r"  OutU8\(VGAP_DATA,(\w+)\);",r"  gr.dc->color=\1;",s)
            return s[:s.index("/*If you want")]+"""  Sleep(4000);
  gr.dc->color=BLUE;
  DCFill;
  VGAFlush;
}"""
    if f.path==RATE:
        if f.name=="VGAPattern":
            # Produce a repeated 64-pixel row for the two stock patterns.
            # Measure the guest fill and blit. Canvas uploads happen later.
            return s[:s.index("  I64 plane;")]+"""  CDC *pic=DCNew(640,480);
  I64 i,j;
  U8 *row;
  if (!pic)return 0;
  row=pic->body;
  for(i=0;i<8;i++)
    for(j=0;j<8;j++)row[i*8+j]=Bt(&p,i*8+7-j)*WHITE;
  for(i=64;i<640*480;i+=64)MemCpy(row+i,row,64);
  GrBlot(,0,0,pic);
  DCDel(pic);
  return Max(tS-start,0.000001);
}"""
        if f.name=="GrDemo":
            # Yield after timing so that each update can be presented.
            return s.replace("100*t*30.0;", "100*t*30.0;Sleep(16);").replace("VGAFlush;", "DCFill;VGAFlush;")

    if f.path in WALLPAPERS:
        return s.replace("GR_WIDTH", "PortScreen(6,0)").replace("GR_HEIGHT", "PortScreen(7,0)")
    if f.path != BALLOON or f.name != "Balloon":
        return s
    # The source draws a moving 24x20 monochrome stamp. Convert the
    # origin to pixel coordinates once at build time. Do not allocate
    # hardware memory or route I/O ports anywhere.
    base = int(re.search(r"\(I64\)\+(0x[0-9A-Fa-f]+)", s)[1], 0)
    y, x = divmod(base * 8, 640)
    delay = int(re.search(r"Busy\((\d+)\);", s)[1]) // 1000
    color = re.search(r"OutU8\(VGAP_DATA,(RED[^)]+)\);", s)[1]
    outer = s[s.index("  for (k=") : s.index("\n", s.index("  for (k="))]
    inner = s[s.index("    for (i=") : s.index("\t*(")]
    return s[: s.index("  CLI")] + f"""  I64 bit;
  CDC *dc=DCAlias;
  if(!dc)return;
  DCFill(,BLACK);
  dc->color={color};
{outer}
{inner}        for(bit=0;bit<8;bit++)
          if(a[i*3+j]&(0x80>>bit)) GrPlot(dc,{x}+8*j+bit,{y}+i+k);
    Sleep({delay});
    dc->color=BLACK;
    GrRect(dc,{x},{y}+k,24,20);
    dc->color={color};
  }}
  DCDel(dc);
  DCFill;
}}"""


def units(scopes, quote, items):
    """Link top-level statements to AOT bodies after checking mounted bytes."""
    ostest.unit(quote)
    import numberdemos
    numberdemos.units(quote)
    with Path("sysunits.inc").open("a") as out, Path("wallhooks.inc").open("w") as hooks:
        for file in (BALLOON, PROGRESS, *WALLPAPERS, *LECTURES, *MUSIC, *singlecpu.DEMOS):
            text = Path("T", file).read_bytes().decode("latin1")
            if file in WALLPAPERS:
                # Check all mounted bytes, including the packed images. Only
                # code from the source section becomes the entry expression.
                source = text.partition("\0")[0]
                calls = source[source.rindex("}") + 1 :]
                def slot(field):
                    m = re.search(field + r"\s*=\s*&(\w+)\s*;", source)
                    if not m:
                        return "0"
                    index, = (i for i,f in enumerate(items) if f.path == file and f.name == m[1])
                    return f"NATIVE_ID+{index}"
                fields = [slot(r"gr\.fp_wall_paper")] + [
                    slot(r"->" + key) for key in ("draw_it", "update_derived_vals", "left_click")
                ]
                assert fields[0] != "0" or all(v != "0" for v in fields[1:])
                hooks.write("{" + ",".join(fields) + "},\n")
            elif file==BALLOON or file in LECTURES or file in MUSIC or file in singlecpu.DEMOS:
                source = text.partition("\0")[0]
                calls = source[source.rindex("}") + 1 :]
            else:
                # Preserve all four original interactive stages. The
                # final counter used assembly to publish each decrement
                # and yield. Work in batches between browser wakeups.
                calls = "\n".join(re.findall(r"(?m)^Main[0-9]+;", text))
                assert calls.count("Main") == 4
                # Only the last write before yielding can be observed by
                # the wallpaper on this cooperative processor. Preserve
                # that exact counter value, including the final 1.
                start = int(re.search(r"_PROGRESS_DEMO::\s+MOV\s+RCX,(\d+)",text)[1])
                assert start==12000000
                calls += r"""
"\nCooperative counter in WebAssembly.\n"
"Watch the progress on the wallpaper.\n";
WinBorder(ON);
PressAKey;
U0 AsmProgressDemo() {
  I64 i=12000000;
  while(i>0) {
    i-=24000;
    progress1=i+1;
    Yield;
  }
  progress1=0;
}
AsmProgressDemo;
"""
            calls = singlecpu.signallectures.entry(file,calls)
            calls = singlecpu.lessonmath.declarations(file,text)+calls
            # These units export callable replacements to the including
            # file. Expose only the original unit's data and class scope
            # after the complete source comparison in prelinkedUnit.
            standalone = int(file in (PROGRESS,singlecpu.signallectures.NEG,
                                      singlecpu.lessonmath.MUL,singlecpu.lessonmath.ONE,
                                      singlecpu.lessonmath.TWO))
            fields = ("", "", "T:/" + file, "T:/" + file + ".Z", text, calls)
            out.write(
                "{"
                + ",".join(map(quote, fields))
                + f",{len(text)},{scopes[file]},0,{standalone}"
                + "},\n"
            )
        import appglobals
        appglobals.registry_library(out, scopes, quote)
