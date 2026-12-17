#define DISPLAY_SCALE 100
static U0 terrainCamera(CDC *dc,I64 *x,I64 *y,I64 *z)
{
  I64 zz;
  Mat4x4MulXYZ(gxMeta(dc)->r,x,y,z);
  *z=zz=-*z;
  }
static void terrainScreen(CDC *dc,F64 *x,F64 *y,F64 zz) {
    *x = gxMeta(dc)->x + *x * DISPLAY_SCALE/zz; //Foreshortening
    *y = gxMeta(dc)->y - *y * DISPLAY_SCALE/zz;
  }
