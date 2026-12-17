// GrAsm.HC GrUpdateLine64 writes a 64-bit word only on a mismatch.
// Keep the little-endian compare, omitting conversion for the PC display.
// The desktop can start at any x coordinate and end on a partial word.
static void GrUpdateLine64(U8 *src,U8 *dst,int width,int l,int r,int y) {
  U8 *in=src+y*width, *out=dst+y*width;
  int left=r,right=l,x=l;
  for (; x+8<=r; x+=8) {
    U64 old,fresh;
    __builtin_memcpy(&old,out+x,8);
    __builtin_memcpy(&fresh,in+x,8);
    if(old!=fresh) {
      __builtin_memcpy(out+x,&fresh,8);
      if(x<left)left=x;
      right=x+8;
    }
  }
  for (; x<r; ++x) {
    if(out[x]!=in[x]) {
      out[x]=in[x];
      if(x<left)left=x;
      right=x+1;
    }
  }
  if(left<right)includePixels(left,y,right,y+1);
}
static void GrUpdateLine64FlushCache(U8 *src,U8 *dst,int width,int row) {
  __builtin_memcpy(dst+row*width,src+row*width,width);
}
