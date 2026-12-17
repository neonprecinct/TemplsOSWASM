"""Load GrInitB against the same mounted GrDC records as the caller."""
from pathlib import Path
from survey import mask


def pixel_ops():
    raw=Path("T/Adam/Gr/GrBitMap.HC").read_text("latin1")
    operations=[]
    for key in ("public Bool GrPlot0(","public I64 GrPeek0("):
        start=raw.index(key)
        end=raw.index("\n}",start)+2
        code=mask(raw[start:end])
        # GrBitMap comes later in MakeGr. Make the actual two functions
        # available to setup code, preserving the ISO defaults at call time.
        code=code.replace("CDC *dc=gr.dc", "CDC *dc=NULL")
        guard="""if (!dc) dc=gr.dc;
        if (!PortBuffer(dc,sizeof(CDC),FALSE) || MSize(dc)!=sizeof(CDC) ||
            dc->dc_signature!=DCS_SIGNATURE_VAL || x<0 || x>=dc->width ||
            y<0 || y>=dc->height ||
            !PortBuffer(dc->body,dc->width_internal*dc->height,TRUE)) return 0;"""
        code=code.replace("{","{"+guard,1)
        operations.append(" ".join(code.split()))
    return " ".join(operations)


def adapt(raw):
    start=raw.index("  if (!Bt(&sys_run_level")
    end=raw.index("  for (i=1;i<=GR_SCRN_ZOOM_MAX",start)
    # These surfaces use one index per pixel. Keep the whole image clear,
    # with no display register programming or physical alias.
    clear="  MemSet(gr.scrn_image->body,0,gr.scrn_image->width_internal*gr.scrn_image->height);"
    code=raw[:start]+clear+"\n"*raw[start:end].count("\n")+raw[end:]
    code=code.replace("\n\nU0 GrSetUpTables(", "\n"+pixel_ops()+"\nU0 GrSetUpTables(")
    # The first brush is the empty 0x0 member of each of the four banks.
    code=code.replace("dc=DCNew(i,i);","dc=DCNew(i,i,,!i);")
    # Never publish a transient JIT callback as the desktop reset hook.
    code=code.replace("  fp_set_std_palette=&PaletteSetStd;", "")
    code=code.replace("  gr.vga_text_cache=MAlloc(TEXT_ROWS*TEXT_COLS*sizeof(U16));","")
    code=code.replace("  DCFill;", "  DCFill(gr.dc);")
    assert code.count("dc=DCNew(i,i,,!i);")==4
    assert "OutU8" not in code and "GrPeek0(" in code and "vga" not in code
    assert code.count("\n")==raw.count("\n")
    # Screen storage lives for this source activation, not for every
    # future invocation of MakeAdam in the terminal. HolyC top-level
    # arrays use the program heap. Their extents freeze the grid even
    # when a nested call addresses a smaller application's display.
    layers=("dc1","dc2","dc_cache","zoomed_dc","scrn_image")
    declarations="""class CGrCellPixels { U64 rows[8]; };
      U32 gr_cells[TEXT_ROWS][TEXT_COLS];
      U16 gr_depth[TEXT_ROWS][TEXT_COLS];
      U8 gr_layer_dc[GR_WIDTH*GR_HEIGHT];
      CDC *GrLayerNew(U8 *pixels,I64 w,I64 h){
        CDC *dc=DCNew(w,h,,TRUE);
        if(!dc)return NULL;
        dc->body=pixels;
        dc->flags&=~DCF_DONT_DRAW;
        return dc;
      }
    """
    declarations+="".join("CGrCellPixels gr_layer_"+member+"[TEXT_ROWS][TEXT_COLS];" for member in layers)
    code=code.replace("U0 GrInit2()", " ".join(declarations.split())+" U0 GrInit2()")
    code=code.replace("gr.text_base=CAlloc(TEXT_ROWS*TEXT_COLS*sizeof(U32));","gr.text_base=gr_cells;")
    code=code.replace("gr.win_z_buf=MAlloc(TEXT_ROWS*TEXT_COLS*sizeof(U16));","gr.win_z_buf=gr_depth;")
    code=code.replace("gr.zoomed_dc\t =", "gr.zoomed_dc=")
    for member in (*layers,"dc"):
        key="gr."+member+"=DCNew(GR_WIDTH,GR_HEIGHT)"
        assert code.count(key)==1
        dims="GR_WIDTH,GR_HEIGHT" if member=="dc" else "TEXT_COLS*FONT_WIDTH,TEXT_ROWS*FONT_HEIGHT"
        code=code.replace(key,"gr."+member+"=GrLayerNew(gr_layer_"+member+","+dims+")")
    return code
