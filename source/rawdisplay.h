// A full-page text surface shared by direct console writers. All decoding,
// tab stops and scrolling decisions come from Kernel/Display.HC in Wasm.
static U32 rawCells[ITEMS(cells)];
static int rawConsole(void) {
  U8 *task = guestTask();
  return task && getWorld(task + OFF_tasks_task_signature, 4) == GUEST_TASK_SIGNATURE &&
         !(task[OFF_tasks_display_flags] & 2);
}
static void rawOutput(int c) {
  int budget = fuel;
  if (budget <= 0)
    fuel = 10000;
  // The ISO dispatch table is immutable. Avoid a full symbol scan for
  // each character on every editor refresh.
  static int slot;
  if (!slot) {
    int id = findNative("RawPutChar");
    if (id >= 0)
      slot = NATIVE_ID + id;
  }
  if (slot)
    svc(slot, c, 0, 0, 0, 0, 0);
  if (budget <= 0)
    fuel = budget;
}
static void rawCell(I64 position, I64 ch) {
  int n = text.rows * text.cols;
  if (n <= 0 || n > ITEMS(rawCells))
    return;
  if (position == -1) {
    for (int i = 0; i < n - text.cols; i++)
      rawCells[i] = rawCells[i + text.cols];
    memset(rawCells + n - text.cols, 0, text.cols * sizeof(U32));
  } else if ((U64)position < n)
    rawCells[position] = 0xf00 | (ch & 255);
}
// The attached console uses the desktop grid. Explicit guest calls
// project the application's text layer onto its local gr.dc2 surface.
// PortScreen exposes cell values only, never the frame or cache pointer.
static int rawRefreshing;
static I64 rawRasterService(I64 op,I64 pos,I64 value) {
  int cols=rawRefreshing?text.cols:demo.width/FONT_WIDTH;
  int rows=rawRefreshing?text.rows:demo.height/FONT_HEIGHT;
  int pitch=rawRefreshing?cols:gxCols();
  if(cols<1 || rows<1 || pitch<cols || pitch>512 || rows>512 ||
     (!rawRefreshing && (rows>gxRows() || !demo.body)))return 0;
  int size=cols*rows;
  if(op==16) {
    switch(pos) {
    case 0:
      if(!rawRefreshing){
        graphicStart();
        refreshRasterTables();
      }
      return size;
    case 1:return !rawRefreshing || fullPaint;
    case 2:return ((U64)clockms()/200)&1;
    }
    return 0;
  }
  if((U64)pos>=size)return 0;
  int row=pos/cols,col=pos%cols;
  if(op==17) {
    if(!rawRefreshing)return gxTextBase[row*pitch+col];
    // A run of identical unstyled cells needs no attribute work. A cell
    // with a blink or another effect always returns to the ISO loop.
    I64 count=0;
    if(!fullPaint && (U64)value<=size-pos)
      while(count<value && rawCells[pos+count]==painted[pos+count])
        ++count;
    return (count<<32) | (pos+count<size?rawCells[pos+count]:0);
  }
  if(op==18)return rawRefreshing?painted[pos]:0;
  if(op==19) {
    CDC *target=rawRefreshing?&frame:&demo;
    int x=col*FONT_WIDTH,y=row*FONT_HEIGHT,stride=target->width_internal;
    screenCell(value&0xffff,target->body+y*stride+x,stride);
    if(rawRefreshing) {
      painted[pos]=value&0xffff;
      if(!fullPaint)includePixels(x,y,x+FONT_WIDTH,y+FONT_HEIGHT);
    }
  }
  return 0;
}
static int paintRawConsole(void) {
  static int wasRaw;
  int active = rawConsole() && !editing;
  if (active != wasRaw) {
    fullPaint = 1;
    wasRaw = active;
  }
  if (!active)
    return 0;
  int size = text.cols * text.rows;
  if (size <= 0 || size > ITEMS(rawCells))
    return 0;
  beginFrame();
  panTextX = panTextY = hideTextRow = hideTextCol = 0;
  if (fullPaint)
    memset(frame.body, 0, frame.height * frame.width_internal);
  // A prompt's uncommitted edit line belongs to the focused terminal.
  // Leave the underlying raw output intact while it is being edited.
  int start = getWorld(world.text[0] + OFF_text_raw_col, 8) % size;
  int length = question || anim ? 0 : Fs->used + 1;
  U32 saved[sizeof(Fs->line) + 1];
  if (length > ITEMS(saved))
    length = 0;
  for (int i = 0; i < length; i++) {
    U32 *cell = rawCells + (start + i) % size;
    saved[i] = *cell;
    *cell = (i == Fs->caret ? (0xe000 | GX_ATTRF_BLINK) : 0xf00) | (i < Fs->used ? (U8)Fs->line[i] : 32);
  }
  int savedFuel=fuel;
  fuel=2000000;
  rawRefreshing=1;
  isoRoutine("GrUpdateTextModeText",0,0,0,0,0,0);
  rawRefreshing=0;
  fuel=savedFuel;
  for (int i = 0; i < length; i++)
    rawCells[(start + i) % size] = saved[i];
  fullPaint = 0;
  return 1;
}
