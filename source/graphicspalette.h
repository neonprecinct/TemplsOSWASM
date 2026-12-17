typedef union {
  U64 v;
  struct {
    U16 b, g, r, pad;
  };
} gxBGR;
static gxBGR gxColors[16];
static U32 gxRGBA[16];
static int gxWaitPC, gxResumeWait, gxWaiting, gxKeyActive;
static void gxPaletteIndex(I64 i) {
  if ((U64)i >= ITEMS(gxRGBA)) return;
  gxBGR c = gxColors[i];
  gxRGBA[i] = 0xff000000U | ((c.b*255/63)<<16) | ((c.g*255/63)<<8) | (c.r*255/63);
  invalidate();
}
#include "graphicspalette.inc"
API U32 *canvasPalette(void) {
  static int ready;
  if (!ready) {
    ready = 1;
    PaletteSetStd();
  }
  return gxRGBA;
}
static CTask *gxTaskByPtr(I64 id) {
  if (!id)
    return Fs;
  for (int i = 0; i < TASK_SLOTS; i++)
    if (id == taskPtr(tasks + i))
      return tasks + i;
  return NULL;
}
static I64 gxPaletteService(I64 id, I64 a, I64 b, I64 c) {
  U64 data[16];
  U8 *buf;
  canvasPalette();
  switch (id) {
  case 641:
    if (c) {
      if (!(buf = checked(b, 8, 0)))
        return 0;
      memcpy(&b, buf, 8);
    }
    GrPaletteColorSet(a, b);
    break;
  case 642:
    return GrPaletteColorGet(a);
  case 643:
    if ((buf = checked(a, 128, 1))) {
      GrPaletteGet(data);
      memcpy(buf, data, 128);
    }
    break;
  case 644:
    if ((buf = checked(a, 128, 0))) {
      memcpy(data, buf, 128);
      GrPaletteSet(data);
    }
    break;
  case 645:
    PaletteSetStd();
    break;
  case 646:
    return commandWindow(id,b,a);
  case 647:
    return (U32)gxSettingsPush(gxTaskByPtr(a), b);
  case 648:
    gxSettingsPop(gxTaskByPtr(a), b);
    break;
  case 649: {
    static U8 *std[2];
    a = !!a;
    if (!std[a] || MSize(std[a]) != 128)
      std[a] = MAlloc(128, adam_task);
    if (std[a])
      memcpy(std[a], a ? gr_palette_gray : gr_palette_std, 128);
    return (U32)std[a];
  }
  }
  return 0;
}
