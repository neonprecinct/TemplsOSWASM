// A single unselected mesh goes through the same V5.03 vertex operations
// without first copying an element to a queue and then back. Multiple
// elements, selection bits and all other types take the normal source path.
#include "meshloops.inc"
static int oneMesh(I64 address, U8 **src, int *n, int *faces) {
  I64 len=available(address,0);
  if (len<10) return 0;
  U8 *p=(U8 *)(U32)address;
  if (*p!=SPT_MESH) return 0;
  int count=gxRead32(p+1), tris=gxRead32(p+5);
  if (count<1 || count>GX_VERTICES || tris<1 || tris>GX_FACES) return 0;
  int size=10+count*12+tris*16;
  if (len<size || p[size-1]) return 0;
  *src=p;
  *n=count;
  *faces=tris;
  return size;
}
static int tryMeshLoop(int id,I64 a,I64 b,I64 c,I64 *out) {
  U8 *p0,*p1=NULL;
  int count,faces,n2,f2;
  int blend=id==ID_SPRITE_BLEND;
  int size=oneMesh(blend?b:a,&p0,&count,&faces);
  if (!size) return 0;
  double t=0;
  I64 matrix[16];
  if (blend) {
    t=realValue(a);
    if (!(t>=0 && t<=1) || oneMesh(c,&p1,&n2,&f2)!=size ||
        count!=n2 || faces!=f2) return 0;
  } else {
    if (available(b,0)<(I64)sizeof matrix) return 0;
    memcpy(matrix,(U8 *)(U32)b,sizeof matrix);
  }
  U8 *dst=MAlloc(size,NULL);
  if (!dst) { memoryFault=1;*out=0;return 1; }
  memcpy(dst,blend && t>=0.5 ? p1 : p0,size);
  if(blend) blendMesh((GXPoint *)(dst+9),(GXPoint *)(p0+9),(GXPoint *)(p1+9),count,t);
  else {
    // SpriteTransform calls SpriteQueSelAll before rotating. The packed
    // result retains SPF_SEL from Gr.HH, including when the input was clear.
    dst[0]|=128;
    rotateMesh((GXPoint *)(dst+9),matrix,count);
  }
  *out=(U32)dst;
  return 1;
}
