// The indexed pixel buffer is retained between canvas uploads. Skip glyphs
// that are already in place and give the browser a half-open damage rectangle.
// Raster overlays invalidate the cells they cover, including partial cells.
static U32 painted[sizeof cells / sizeof *cells];
static int fullPaint = 1, flushCanvas = 1, damage[4];
API int *changedBounds(void) { return damage; }
API void invalidate(void) { fullPaint = 1; }
static int panTextX, panTextY, hideTextCol, hideTextRow;
static U64 screenBits[256], screenColors[256];
static int desktopTextHide(int axis);
static void refreshRasterTables(void);
static int desktopTextPan(int axis);
static void beginFrame(void) {
  // GrUpdateTextFG skips a clipped row/column on the panned axes.
  // Repaint over black while shifted and restore the full grid on reset.
  int x = desktopTextPan(0), y = desktopTextPan(1);
  refreshRasterTables();
  int col = desktopTextHide(0), row = desktopTextHide(1);
  if (x || y || panTextX || panTextY || col || row || hideTextCol || hideTextRow) {
    hideTextCol = col;
    hideTextRow = row;
    fullPaint = 1;
    panTextX = x;
    panTextY = y;
    if (x || y || col || row)
      memset(frame.body, 0, frame.width_internal * frame.height);
  }
  flushCanvas = fullPaint;
  damage[0] = fullPaint ? 0 : frame.width_internal;
  damage[1] = fullPaint ? 0 : frame.height;
  damage[2] = fullPaint ? frame.width_internal : 0;
  damage[3] = fullPaint ? frame.height : 0;
}
static void includePixels(int l, int t, int r, int b) {
  if (l < damage[0])
    damage[0] = l;
  if (t < damage[1])
    damage[1] = t;
  if (r > damage[2])
    damage[2] = r;
  if (b > damage[3])
    damage[3] = b;
}
static int changedCell(int i, U32 ch, int x, int y) {
  if (!fullPaint && painted[i] == ch)
    return 0;
  painted[i] = ch;
  includePixels(x, y, x + 8, y + 8);
  return 1;
}
static void overlay(int x, int y, int w, int h) {
  int r = x + w, b = y + h;
  if (x < 0)
    x = 0;
  if (y < 0)
    y = 0;
  if (r > frame.width_internal)
    r = frame.width_internal;
  if (b > frame.height)
    b = frame.height;
  if (x >= r || y >= b)
    return;
  includePixels(x, y, r, b);
  int endCol = (r + 7) / 8, endRow = (b + 7) / 8;
  if (endCol > text.cols)
    endCol = text.cols;
  if (endRow > text.rows)
    endRow = text.rows;
  for (int j = y / 8; j < endRow; j++)
    for (int i = x / 8; i < endCol; i++)
      painted[j * text.cols + i] = 0xffffffff;
}
