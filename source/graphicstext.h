// The assembly entry points in GrTextBase.HC address U32 attribute cells.
// Use checked guest pointers and task-relative clipping in the same units.
// GrAsm.HC _GR_ROP_EQU_U8_NO_CLIPPING accepts the entire ink byte.
// Only the canvas compositor restricts foreground colors to four bits.
static void GrRopEquU8NoClipping(I64 ch,I64 dst,I64 width) {
  if(width<FONT_WIDTH || width>(0x7fffffff-FONT_WIDTH)/(FONT_HEIGHT-1)){
    memoryFault=1;
    return;
  }
  U8 *target=checked(dst,(FONT_HEIGHT-1)*width+FONT_WIDTH,1);
  U8 *masks=checked(getWorld(world.graphics_coords+OFF_gr_to_8_bits,8),2048,0);
  U8 *inks=checked(getWorld(world.graphics_coords+OFF_gr_to_8_colors,8),2048,0);
  if(!target || !masks || !inks)return;
  U64 bits=screenGlyph(ch&255);
  if(ch&GX_ATTRF_UNDERLINE)bits|=0xff00000000000000ULL;
  rasterForeground(bits,getWorld(inks+8*((ch>>8)&255),8),masks,target,width);
}

static int wallSampling;
static I64 wallString(I64 x, I64 y, I64 n, I64 attr, I64 address);
static I64 gxTextWrite(int op, I64 task, I64 b, I64 c, I64 d, I64 e, I64 f) {
  CTask *t = gxTaskByPtr(task);
  if (!TaskValidate(t))
    return 0;
  if (wallSampling && t == sys_winmgr_task && op == 1443)
    return wallString(b, c, d, e, f);
  U8 *p = (U8 *)taskPtr(t);
  I64 sx=getWorld(p+OFF_tasks_scroll_x,8),sy=getWorld(p+OFF_tasks_scroll_y,8);
  if (op==1442) {
    int at=textCellIndex(c,d,sx,sy,getWorld(p+OFF_tasks_win_left,8),
                         getWorld(p+OFF_tasks_win_top,8),getWorld(p+OFF_tasks_win_right,8),
                         getWorld(p+OFF_tasks_win_bottom,8),!!(U8)b,gxCols(),gxRows());
    if(at<0)return 0;
    gxTextActive=gxTextDirty[at]=1;
    gxTextBase[at]=e;
    return 1;
  }
  I64 x=(I64)(I32)b+((I32)sx>>3), y=(I64)(I32)c+((I32)sy>>3);
  int l = getWorld(p + OFF_tasks_win_left, 8),
      r = getWorld(p + OFF_tasks_win_right, 8);
  int top = getWorld(p + OFF_tasks_win_top, 8),
      bot = getWorld(p + OFF_tasks_win_bottom, 8);
  x += l;
  y += top;
  if ((U64)y >= gxRows() || y < top || y > bot)
    return 0;
  I64 n = d;
  if (n < 1 || n > 0x7fffffff)
    return 0;
  I64 first = l;
  if (first < 0)
    first = 0;
  I64 end = (I64)r + 1;
  if (end > gxCols())
    end = gxCols();
  I64 skip = x < first ? first - x : 0;
  if (n > end - x)
    n = end - x;
  if (n <= skip)
    return 0;
  U8 *src = NULL;
  if (op == 1443 && !(src = checked(f, n, 0)))
    return 0;
  if (op == 1444 && !(src = checked(e, n * 4, 0)))
    return 0;
  gxTextActive = 1;
  for (I64 i = skip; i < n; i++) {
    U32 *cell = &gxTextBase[y * gxCols() + x + i];
    gxTextDirty[cell - gxTextBase] = 1;
    if (op == 1443)
      *cell = ((U32)e & ~255U) | src[i];
    else if (op == 1444)
      memcpy(cell, src + i * 4, 4);
    else if (*cell & 255)
      break;
    else
      *cell = e;
  }
  return 1;
}

// The same linked HolyC passes draw the desktop and a graphics window.
// Pixel pointers always stay in this module. The HolyC side sees only
// the grid dimensions, packed words and bounded cell indices.
typedef struct {
  U8 *body;
  int stride, cols, rows, pitch, desktop;
} TextPlane;
static TextPlane *textPlane;

static void paintTextPlanes(U8 *body, int stride, int cols, int rows, int desktop) {
  if (!desktop && !gxTextActive) return;
  int savedFuel=fuel;
  fuel=2000000;
  TextPlane surface={body,stride,cols,rows,desktop?cols:gxCols(),desktop};
  TextPlane *prior=textPlane;
  textPlane=&surface;
  isoRoutine("GrUpdateTextBG",0,0,0,0,0,0);
  isoRoutine("GrUpdateTextFG",0,0,0,0,0,0);
  textPlane=prior;
  fuel=savedFuel;
}

static I64 textRasterService(I64 op,I64 at,I64 c,I64 d,I64 e,I64 f) {
  // An explicit GrUpdateTextBG/FG call paints the 640x480 gr.dc2
  // surface. It can use a wider source pitch than a draw callback.
  TextPlane direct={demo.body,demo.width_internal,80,60,gxCols(),0};
  TextPlane *plane=textPlane?textPlane:&direct;
  int desktop=plane->desktop, cols=plane->cols, rows=plane->rows;
  int width=cols*8, height=rows*8, stride=plane->stride;
  if (!plane->body || cols<1 || rows<1 || cols>512 || rows>512 ||
      stride<width || plane->pitch<cols || (!desktop && rows>gxRows()))
    return 0;
  if (op==12) {
    switch(at) {
    case 0:
      if(!textPlane) {
        graphicStart();
        refreshRasterTables();
      }
      return cols;
    case 1: return rows;
    case 2: return desktop?panTextX:textPan(0);
    case 3: return desktop?panTextY:textPan(1);
    case 4: return ((U64)clockms()/200)&1;
    case 5: return desktop?hideTextCol:world.graphics_coords[OFF_gr_hide_col];
    case 6: return desktop?hideTextRow:world.graphics_coords[OFF_gr_hide_row];
    }
    return 0;
  }
  if ((U64)at>=cols*rows) return 0;
  int col=at%cols, row=at/cols;
  int index=row*plane->pitch+col;
  if (op==13) {
    if ((U64)c>cols-col) return 0;
    I64 n=0;
    U32 word=0;
    for(;n<c;++n) {
      if(desktop) {
        U32 cell=cells[index+n];
        if(!fullPaint && painted[index+n]==cell)continue;
        // DolDoc keeps a link ID in the bit positions that a guest
        // text cell uses for offsets. Repack only its signed Y shift.
        word=(cell&65535) | ((cell&UNDERLINE)?GX_ATTRF_UNDERLINE:0)
             | ((ddShift(cell)&31U)<<21);
      } else {
        word=gxTextBase[index+n];
        if(!word && !gxTextDirty[index+n])continue;
      }
      break;
    }
    return (n<<32)|word;
  }
  if(op==14) {
    if(d < -7 || d > 7 || e < -7 || e > 7)return 0;
    int x=col*8+d,y=row*8+e;
    if(x<0 || y<0 || x>width-8 || y>height-8)return 0;
    screenBackground((U32)c<<8,plane->body+y*stride+x,stride);
  } else if(op==15) {
    if(e < -23 || e > 22 || f < -23 || f > 22)return 0;
    int x=col*8+e,y=row*8+f;
    if(desktop)changedCell(index,cells[index],col*8+panTextX,row*8+panTextY);
    U32 ch=(c&255)|((d&255)<<8)|((c&GX_ATTRF_UNDERLINE)?UNDERLINE:0);
    if (x>=0 && y>=0 && x<=width-8 && y<=height-8 &&
        !(desktop && ddShift(cells[index]))) {
      screenForeground(ch,plane->body+y*stride+x,stride);
      return 0;
    }
    // Shifted cells can straddle a child boundary. Preserve the visible
    // rows without writing under another window or wrapping to the next
    // scanline. Apply the same GrSetUpTables masks as the fast path.
    U64 glyph=screenGlyph(ch&255);
    if(ch&UNDERLINE)glyph|=0xff00000000000000ULL;
    U64 color=screenColors[(ch>>8)&15];
    for(int r=0;r<8;++r,glyph>>=8) {
      int py=y+r;
      if((U32)py>=height)continue;
      if(desktop) {
        int line=py-panTextY;
        if((U32)line>=height || windowOwners[(line/8)*cols+col]!=windowOwners[index])
          continue;
      }
      U64 mask=screenBits[glyph&255];
      for(int k=0;k<8;++k,mask>>=8) {
        int px=x+k;
        if((U32)px>=width)continue;
        U8 *p=plane->body+py*stride+px;
        *p=(*p&~mask)|(mask&(color>>(8*k)));
      }
    }
  }
  return 0;
}

static void gxTextBlit(CDC *dc, U8 *base, int stride) {
  if (!J.drawOwner || !gxTextActive)
    return;
  int px=textPan(0),py=textPan(1),w=dc->width/8,h=dc->height/8;
  int clipX=px || world.graphics_coords[OFF_gr_hide_col];
  int clipY=py || world.graphics_coords[OFF_gr_hide_row];
  if (clipX || clipY) {
    int left = px < 0 ? px + 8 : px, top = py < 0 ? py + 8 : py;
    for (int row = 0; row < h * 8; row++) {
      U8 *dst = base + row * stride;
      if (row < top || row >= top + 8 * (h - clipY))
        memset(dst, 0, 8 * w);
      else if (clipX) {
        memset(dst, 0, left);
        memset(dst + left + 8 * (w - 1), 0, 8 - left);
      }
    }
  }
  paintTextPlanes(base,stride,w,h,0);
}
