#define CC_LEFT 1
#define CC_RIGHT 2
#define CC_TOP 4
#define CC_BOTTOM 8
#define DCF_FILL_NOT_COLOR 0x8000
#define DCF_DONT_DRAW 0x1000
#define DCF_LOCATE_NEAREST 0x800
#define GR_SCALE1_BITS 24
#define GR_SCALE2_BITS 8
#define Ceil __builtin_ceil
typedef double F64;
HOST("cos") F64 Cos(F64);
HOST("sin") F64 Sin(F64);
static void gxLocate(CDC *dc, I64 x, I64 y);
static void gxLocateRect(CDC *dc, I64 x, I64 y, I64 w, I64 h);
static Bool GrPlot0(CDC *, I64, I64);
static I64 GrPeek0(CDC *, I64, I64);
static Bool GrLinePlot0(U8 *, I64, I64, I64);
static I64 GrRayLen(CDC *, I64 *, I64, I64, I32 *);
static I64 GrRayLenMinus(CDC *, I64, I64);
static int gxFillSolid(CDC *dc);
// Collision and XOR need not change the source color. Dither and a
// partially occluding depth buffer can leave islands unchanged as well.
// Bound revisits only during a flood, never when calling a ray directly.
static U8 fillSeen[4096 * 4096 / 8];
static int gxFilling;
static int gxWasFilled(U32 pixel) {
  return gxFilling && (fillSeen[pixel >> 3] & (1U << (pixel & 7)));
}
static void gxMarkFilled(U32 pixel) {
  if (gxFilling) fillSeen[pixel >> 3] |= 1U << (pixel & 7);
}
#include "prim.inc"
