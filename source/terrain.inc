#define MAP_WIDTH		1024
#define MAP_HEIGHT		1024
#define MAP_SCALE		150
#define WATER_ELEVATION		15

typedef struct __attribute__((packed)) { double x,y,z; } TerrainVector;
typedef struct __attribute__((packed)) { I16 v; } TerrainHeight;
typedef TerrainHeight Elevations[MAP_HEIGHT][MAP_WIDTH];
typedef TerrainVector Normals[MAP_HEIGHT][MAP_WIDTH];
static double terrainDot(const TerrainVector *v) {
  return v->x*v->x+v->y*v->y+v->z*v->z;
}
static void terrainUnit(TerrainVector *v) {
  double n=__builtin_sqrt(terrainDot(v));
  if (n) { v->x/=n;v->y/=n;v->z/=n; }
}
static TerrainVector *terrainSub(TerrainVector *out,const TerrainVector *a,const TerrainVector *b) {
  *out=(TerrainVector){a->x-b->x,a->y-b->y,a->z-b->z};
  return out;
}

static U0 terrainElevate(I16 (*elevations)[MAP_WIDTH])
{
  I64 i,j,l,x,y,xx,yy,x1,y1,x2,y2;
  MemSet(elevations,0,sizeof(Elevations));
  for (i=0;i<MAP_WIDTH*MAP_HEIGHT/128;i++) {
    x=RandU32()%MAP_WIDTH;
    y=RandU32()%MAP_HEIGHT;
    j=1<<(RandU32()%6);
    l=0;
    while (j--) {
      if (!l && RandU16()<65535/4)
	l=RandU16()%(j+1);
      if (l) {
	x1=ClampI64(x-j,0,MAP_WIDTH-1);
	x2=ClampI64(x+j,0,MAP_WIDTH-1);
	y1=ClampI64(y-j,0,MAP_HEIGHT-1);
	y2=ClampI64(y+j,0,MAP_HEIGHT-1);
	for (yy=y1;yy<y2;yy++)
	  for (xx=x1;xx<x2;xx++)
	    elevations[yy][xx]+=MAP_SCALE/2;
	l--;
      }
    }
  }

  for (j=0;j<MAP_HEIGHT;j++)
    for (i=0;i<MAP_WIDTH;i++)
      if (elevations[j][i]<WATER_ELEVATION*MAP_SCALE)
	elevations[j][i]=WATER_ELEVATION*MAP_SCALE;
}
static U0 terrainNormals(TerrainVector (*normals)[MAP_WIDTH], const I16 (*elevations)[MAP_WIDTH])
{/*Find the normal vect with a curl.

i,j and k are the axis unit vectors,
not to be confused with my local index variables.

i  j  k
0  1  dz2
1  0  dz1

Normal:  dz1*i + dz2*j - k
*/
  I64 i,j;
  for (j=0;j<MAP_HEIGHT-1;j++) {
    for (i=0;i<MAP_WIDTH-1;i++) {
      normals[j][i].x=elevations[j][i+1]-elevations[j][i];
      normals[j][i].y=elevations[j+1][i]-elevations[j][i];
      normals[j][i].z=-1;
      terrainUnit(&normals[j][i]);
    }
    MemSet(&normals[j][i],0,sizeof(TerrainVector));
  }
  for (i=0;i<MAP_WIDTH-1;i++)
    MemSet(&normals[j][i],0,sizeof(TerrainVector));
}
static Bool terrainSlope(TerrainVector (*normals)[MAP_WIDTH], I64 x,I64 y,I64 w,I64 h)
{
  TerrainVector p,*s;
  I64 k1,k2;
  if (!(0<=x && x+w<MAP_WIDTH && 0<=y && y+h<MAP_HEIGHT))
    return FALSE;
  s=&normals[y][x];
  for (k2=0;k2<h;k2++)
    for (k1=0;k1<w;k1++)
      if (terrainDot(terrainSub(&p,&normals[y+k2][x+k1],s))>.10)
	return FALSE;
  return TRUE;
}

// Original half-step grid scan, MPDrawIt in Demo/Games/Talons.HC.
// 8-byte Panel* cells and the U16 update at Panel+24 are the V5.03
// packed layouts. No pointer or cached grid survives the call.
static U64 getWorld(U8 *,int);
static void putWorld(U8 *,U64,int);
static I64 terrainStrip(I64 grid,U64 x1h,U64 y1h,U64 xh,U64 yh,I64 row) {
  U8 *base=checked(grid,MAP_WIDTH*MAP_HEIGHT*8,0);
  U8 *q=checked(row,1026*8,1);
  if (!base || !q) return -1;
  U64 height=getWorld(q,8),update=getWorld(q+8,8);
  if (height>1024 || update>65535) { memoryFault=1; return -1; }
  I64 count=-1;
  for (int j=0;j<height;j++,x1h+=xh,y1h+=yh) {
    U64 x1=x1h>>8,y1=y1h>>8;
    if (x1>=MAP_WIDTH || y1>=MAP_HEIGHT) {
      if (count>=0) break;
      continue;
    }
    if (count<0) count=0;
    I64 p=getWorld(base+(y1*MAP_WIDTH+x1)*8,8);
    if (!p) continue;
    U8 *panel=checked(p,48,1);
    if (!panel) return -1;
    if (getWorld(panel+24,2)==update) continue;
    putWorld(panel+24,update,2);
    putWorld(q+(2+count++)*8,p,8);
  }
  return count;
}

static I64 terrainService(I64 id,I64 a,I64 b,I64 c,I64 d,I64 e) {
  if (id==PORT_ELEVATE) {
    U8 *z=checked(a,sizeof(Elevations),1);
    if (z && !(a&1)) terrainElevate((I16 (*)[MAP_WIDTH])z);
    else memoryFault=1;
    return 0;
  }
  if (id==PORT_SLOPE) {
    // Empty rectangles preserve the V5.03 vacuous comparison. Reject
    // overflowing coordinates before any pointer arithmetic in C.
    if ((U64)b>=MAP_WIDTH || (U64)c>=MAP_HEIGHT || d<0 || e<0 ||
        d>=MAP_WIDTH-b || e>=MAP_HEIGHT-c) return 0;
    U8 *n=checked(a,sizeof(Normals),0);
    return n && terrainSlope((TerrainVector (*)[MAP_WIDTH])n,b,c,d,e);
  }
  U8 *n=checked(a,sizeof(Normals),1),*z=checked(b,sizeof(Elevations),0);
  if (!n || !z || (b&1) || (a<b+sizeof(Elevations) && b<a+sizeof(Normals))) {
    memoryFault=1;
    return 0;
  }
  terrainNormals((TerrainVector (*)[MAP_WIDTH])n,(const I16 (*)[MAP_WIDTH])z);
  return 0;
}

#undef MAP_WIDTH
#undef MAP_HEIGHT
#undef MAP_SCALE
#undef WATER_ELEVATION