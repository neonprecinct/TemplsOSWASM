// The foreground surface has its own window geometry. Guest drawing stays in
// the surface's local 640 x 480 coordinate system. The enclosing desktop may
// have a partial cell at either edge. Keep exact centering until the first drag.
static struct {
  CTask child;
  int x, y, framed, moved, held, grabX, grabY;
} drawingWin;
// A border spans one 8px cell beyond the 640x480 application. The guest
// control code renders here temporarily, with 255 for untouched pixels.
enum { GX_FRAME_W = 656, GX_FRAME_H = 496 };
static U8 gxBorderPixels[GX_FRAME_W * GX_FRAME_H];
static int gxBorderVisible;
static void gxClearBorder(void) {
  // Only the four outer strips are composited. The center is always
  // painted by the unexpanded application bitmap.
  memset(gxBorderPixels, 255, 8 * GX_FRAME_W);
  memset(gxBorderPixels + (GX_FRAME_H - 8) * GX_FRAME_W, 255, 8 * GX_FRAME_W);
  for (int j = 8; j < GX_FRAME_H-8; j++) {
    U8 *row = gxBorderPixels + j*GX_FRAME_W;
    memset(row, 255, 8);
    memset(row + GX_FRAME_W-8, 255, 8);
  }
}
static void gxPresentBorder(void) {
  int x = drawingWin.x - 8, y = drawingWin.y - 8;
  if (x < 0 || y < 0 || x + GX_FRAME_W > frame.width_internal || y + GX_FRAME_H > frame.height)
    return;
  for (int j = 0; j < GX_FRAME_H; j++) {
    U8 *row = frame.body + (y+j) * frame.width_internal + x;
    U8 *src = gxBorderPixels + j * GX_FRAME_W;
    for (int i = 0; i < GX_FRAME_W; i++) {
      if (i == 8 && j >= 8 && j < GX_FRAME_H-8) i = GX_FRAME_W-8;
      if (src[i] < 16) row[i] = src[i];
    }
  }
}
static int isDrawingChild(CTask *t) { return t == &drawingWin.child; }
static void positionDrawing(int x, int y, int moved) {
  int w = frame.width_internal, h = frame.height;
  int framed = w >= 656 && h >= 496;
  CTask *t = &drawingWin.child;
  drawingWin.framed = framed;
  if (!framed || !moved) {
    x = (w - 640) / 2;
    y = (h - 480) / 2;
    moved = 0;
  }
  if (framed) {
    x = ClampI64(x, 8, w - 648);
    y = ClampI64(y, h >= 504 ? 16 : 8, h - 488);
  }
  // Reuse the manager's title-bar gesture. Preserve the pixel remainder
  // removed by its conversion from the mouse position to a text column.
  WinDragStep(t, 0, x / 8, y / 8 - 1, 0, 0);
  drawingWin.x = t->pix_left + (x & 7);
  drawingWin.y = t->pix_top + (y & 7);
  drawingWin.moved = moved;
}
static void newDrawingWindow(const char *title) {
  CTask *t = &drawingWin.child;
  // A modal child is not inserted into the list of tileable terminals.
  t->next_task = t->last_task = t;
  t->win_left = t->win_top = 0;
  t->win_right = 79;
  t->win_bottom = 59;
  t->border_attr = 0x90;
  WinDerivedValsUpdate(t);
  StrCpy(t->task_title, *title ? title : "Graphics");
  drawingWin.held = 0;
  gxBorderVisible = 0;
  positionDrawing(0, 0, 0);
}
static void drawingGlyph(int x, int y, U32 value) {
  int w = frame.width_internal;
  int left = drawingWin.x + x * FONT_WIDTH, top = drawingWin.y + y * FONT_HEIGHT;
  if (left >= 0 && top >= 0 && left + FONT_WIDTH <= w && top + FONT_HEIGHT <= frame.height)
    screenCell(value, frame.body + top * w + left, w);
}
static void drawingText(int x, int y, int attr, const char *s) {
  while (*s)
    drawingGlyph(x++, y, (attr << 8) | (U8)*s++);
}
static void gxTextBlit(CDC *dc,U8 *base,int stride);
static void gxPresentModal(void);
static U0 DCBlotColor8(CDC *,CDC *);
static void presentDrawing(U8 background) {
  int x = drawingWin.x, y = drawingWin.y, w = frame.width_internal;
  CTask *t = &drawingWin.child;
  if (drawingWin.framed) {
    overlay(x - 8, y - 8, 656, 496);
    TextBorder(t, 0, t->win_width - 1, 0, t->win_height - 1, t->border_attr, TRUE);
    int title = (t->win_width - StrLen(t->task_title)) / 2;
    drawingText(title, -1, t->border_attr, t->task_title);
    drawingText(t->win_width - 3, -1, t->border_attr, anim == 2 ? "[>]" : "[X]");
    if (gxBorderVisible) gxPresentBorder();
  } else
    overlay(x, y, 640, 480);
  // A guest can put full bytes in a CDC. Pass only the 16 display
  // indices to the page. GrScrn.HC keeps the window background where
  // the source is TRANSPARENT. Ordinary rows can be copied in bulk.
  for (int row = 0; row < 480; row++) {
    U8 *src = demo.body + row * 640, *dst = frame.body + (y + row) * w + x;
    U64 bits = 0, common = ~0ULL;
    for (int col = 0; col < 640; col += 8) {
      U64 word;
      __builtin_memcpy(&word, src + col, 8);
      bits |= word;
      common &= word;
    }
    if (!(bits & 0xf0f0f0f0f0f0f0f0ULL))
      memcpy(dst, src, 640);
    else if (common == ~0ULL)
      memset(dst, background, 640);
    else {
      CDC source = {.body=src,.width_internal=640,.height=1};
      CDC target = {.body=dst};
      memset(dst, background, 640);
      DCBlotColor8(&target,&source);
    }
  }
  gxTextBlit(&demo,frame.body+y*w+x,w);
  if (anim == 2)
    drawingText(34, 57, 0xf4, "PRESS A KEY");
  gxPresentModal();
}
