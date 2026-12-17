// Perspective path for the verified V5.03 EDTransform. The generic
// transform callback contract is per-vertex and cannot express clipping
// a polygon. Keep the source matrix and projection on either side of the
// clip and use the same GrFillTri0 scan converter and depth surface.
#include "terrainprojection.inc"

static int gxPerspective(CDC *dc) {
  if (!J.terrainTables || !(dc->flags & DCF_TRANSFORMATION) ||
      dc->flags & (DCF_SYMMETRY | DCF_JUST_MIRROR | DCF_RECORD_EXTENTS) ||
      gxProjecting || memoryFault)
    return 0;
  GXDevice *m = gxMeta(dc);
  U32 fp = m->transform;
  return m->r && !m->lighting && fp && fp <= J.nfunc &&
         gxValidCallback(fp, m->transformHeap, 4) && equal(runtimeName(fp), "EDTransform");
}

static GXPoint gxCameraPoint(CDC *dc,GXPoint p) {
  I64 x=p.x,y=p.y,z=p.z;
  terrainCamera(dc,&x,&y,&z);
  return (GXPoint){x,y,z};
}
typedef struct { F64 x,y,z; } GXClipPoint;

// Clip against the eye plane before dividing. Clip the four sides in
// homogeneous coordinates too. At z=1 even ordinary world distances can
// otherwise exceed the scan converter's signed coordinate range.
static F64 gxPlane(CDC *dc,GXClipPoint v,int i) {
  GXDevice *m=gxMeta(dc);
  switch(i) {
  case 0: return v.z-1;
  case 1: return m->x*v.z+DISPLAY_SCALE*v.x;
  case 2: return (dc->width-m->x)*v.z-DISPLAY_SCALE*v.x;
  case 3: return m->y*v.z-DISPLAY_SCALE*v.y;
  default:return (dc->height-m->y)*v.z+DISPLAY_SCALE*v.y;
  }
}

static I64 gxProjectedTriangle(CDC *dc,GXPoint a,GXPoint b,GXPoint c,GXFace *face) {
  if (a.z<1 && b.z<1 && c.z<1) return 0;
  // Clipping a convex triangle adds at most one point per plane.
  GXClipPoint buffers[2][8]={{{a.x,a.y,a.z},{b.x,b.y,b.z},{c.x,c.y,c.z}}};
  GXClipPoint *in=buffers[0],*out=buffers[1];
  int n=3;
  for(int i=0;i<5;i++) {
    int count=0;
    GXClipPoint u=in[n-1];
    F64 du=gxPlane(dc,u,i);
    for(int j=0;j<n;j++) {
      GXClipPoint v=in[j];
      F64 dv=gxPlane(dc,v,i);
      if ((du<0 && dv>0) || (du>0 && dv<0)) {
        if(count>=8) return 0;
        F64 t=du/(du-dv);
        out[count++]=(GXClipPoint){u.x+(v.x-u.x)*t,u.y+(v.y-u.y)*t,u.z+(v.z-u.z)*t};
      }
      if(dv>=0) {
        if(count>=8) return 0;
        out[count++]=v;
      }
      u=v; du=dv;
    }
    if(count<3) return 0;
    n=count;
    GXClipPoint *tmp=in;in=out;out=tmp;
  }
  GXPoint p[8];
  for(int i=0;i<n;i++) {
    F64 x=in[i].x,y=in[i].y,z=in[i].z;
    terrainScreen(dc,&x,&y,z);
    // HolyC integer division truncates before adding the screen origin.
    GXDevice *m=gxMeta(dc);
    p[i]=(GXPoint){m->x+(I64)(x-m->x),m->y+(I64)(y-m->y),(I64)(z+0.5)};
  }
  I64 count=0;
  for(int i=2;i<n;i++) {
    if(face && !gxLighting(dc,p,p+i-1,p+i,face->color)) break;
    count+=gxMeshTriangle(dc,p,p+i-1,p+i);
  }
  return count;
}

static I64 gxProjectedPoly(CDC *dc,I64 n,GXPoint *poly) {
  GXPoint first=gxCameraPoint(dc,poly[0]),last=gxCameraPoint(dc,poly[1]);
  I64 count=0;
  for(int i=2;i<n;i++) {
    GXPoint p=gxCameraPoint(dc,poly[i]);
    count+=gxProjectedTriangle(dc,first,last,p,NULL);
    last=p;
  }
  return count;
}

static I64 gxDrawFaces(CDC *dc,I64 n,GXPoint *vertices,I64 nf,GXFace *faces) {
  if(!gxPerspective(dc)) return Gr3Mesh(dc,n,vertices,nf,faces);
  U32 color=dc->color,ink=gxMeta(dc)->ink;
  GXPoint *p=gxMeshTransformed;
  I64 count=0;
  for(int i=0;i<n;i++) p[i]=gxCameraPoint(dc,vertices[i]);
  for(int i=0;i<nf;i++) {
    GXFace *f=faces+i;
    count+=gxProjectedTriangle(dc,p[f->nums[0]],p[f->nums[1]],p[f->nums[2]],f);
  }
  dc->color=color;gxMeta(dc)->ink=ink;
  return count;
}
#undef DISPLAY_SCALE
