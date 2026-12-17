#define DCF_TRANSFORMATION 256
#define DCF_SCRN_BITMAP 16384
#define DCF_SYMMETRY 512
#define DCF_JUST_MIRROR 1024
#define ROPF_DITHER 1073741824
#define ROPF_PROBABILITY_DITHER 2147483648
#define COLORROP_BITS 16
#define COLORROP_COLORS_MASK 16711935
#define ROPF_TWO_SIDED 8192
#define ROPF_HALF_RANGE_COLOR 4096
static U0 Mat4x4MulXYZ(I64 *r,I64 *_x,I64 *_y,I64 *_z)
{//Rotate 3D point using 4x4 matrix. Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
  I64 x1,y1,z1,xx=*_x,yy=*_y,zz=*_z;
  x1=(I64)((U64)r[0*4+0]*xx+(U64)r[0*4+1]*yy+(U64)r[0*4+2]*zz+r[0*4+3])>>32;
  y1=(I64)((U64)r[1*4+0]*xx+(U64)r[1*4+1]*yy+(U64)r[1*4+2]*zz+r[1*4+3])>>32;
  z1=(I64)((U64)r[2*4+0]*xx+(U64)r[2*4+1]*yy+(U64)r[2*4+2]*zz+r[2*4+3])>>32;
  *_x=x1;*_y=y1;*_z=z1;
}
static I64 *Mat4x4IdentEqu(I64 *r)
{//Set matrix to identity. Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
  if(!r)return NULL; MemSet(r,0,sizeof(I64)*16);
  r[0*4+0]=4294967296LL;
  r[1*4+1]=4294967296LL;
  r[2*4+2]=4294967296LL;
  r[3*4+3]=4294967296LL;
  return r;
}
static I64 *Mat4x4IdentNew(CTask *mem_task)
{//MAlloc an identity matrix. Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
  return Mat4x4IdentEqu((I64*)MAlloc(sizeof(I64)*16,mem_task));
}
static I64 Mat4x4NormSqr65536(I64 *r)
{//Norm Squared of r.
//(1.0/Sqrt(3))*65536=37837.22
  return SqrI64((I64)((U64)r[0*4+0]*37838+(U64)r[0*4+1]*37838+(U64)r[0*4+2]*37838)>>32)+
	SqrI64((I64)((U64)r[1*4+0]*37837+(U64)r[1*4+1]*37837+(U64)r[1*4+2]*37837)>>32)+
	SqrI64((I64)((U64)r[2*4+0]*37837+(U64)r[2*4+1]*37837+(U64)r[2*4+2]*37837)>>32);
}
static U0 DCMat4x4Set(CDC *dc,I64 *r)
{//Set device context's rot matrix. Will be $LK,"Free",A="MN:Free"$d() in $LK,"DCDel",A="MN:DCDel"$().Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
//The main purpose is to set matrix norm for thick scaling.
  //NULL as dc means gr.dc
  
  gxMeta(dc)->r=r;
  gxMeta(dc)->r_norm=Sqrt(Mat4x4NormSqr65536(r))*65536; //scaled 32 bits
}
static U0 DCTransform(CDC *dc,I64 *_x,I64 *_y,I64 *_z)
{//This is the dft dc->transform() callback.
//Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
  Mat4x4MulXYZ(gxMeta(dc)->r,_x,_y,_z);
  *_x+=gxMeta(dc)->x;
  *_y+=gxMeta(dc)->y;
  *_z+=gxMeta(dc)->z;
}
static Bool DCSymmetrySet(CDC *dc,I64 x1,I64 y1,I64 x2,I64 y2)
{//2D. Set device context's symmetry.
  F64 d;
  if (y1==y2 && x1==x2)
    return FALSE;
  gxMeta(dc)->sym.snx=y2-y1;
  gxMeta(dc)->sym.sny=x1-x2;
  gxMeta(dc)->sym.snz=0;
  if (d=Sqrt(SqrI64(gxMeta(dc)->sym.snx)+
	SqrI64(gxMeta(dc)->sym.sny)+
	SqrI64(gxMeta(dc)->sym.snz))) {
    d=GR_SCALE/d;
    gxMeta(dc)->sym.snx *= d;
    gxMeta(dc)->sym.sny *= d;
    gxMeta(dc)->sym.snz *= d;
  }
  gxMeta(dc)->sym.sx=x1;
  gxMeta(dc)->sym.sy=y1;
  gxMeta(dc)->sym.sz=0;
  return TRUE;
}
static U0 DCReflect(CDC *dc,I64 *_x,I64 *_y,I64 *_z)
{//Reflect 3D point about device context's symmetry. Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
  if(*_x < -65535 || *_x > 65535 || *_y < -65535 || *_y > 65535 || *_z < -2147483648LL || *_z > 2147483647)return;
  I64 x=(*_x*4294967296LL),y=(*_y*4294967296LL),z=(*_z*4294967296LL),
	xx=*_x-gxMeta(dc)->sym.sx,yy=*_y-gxMeta(dc)->sym.sy,zz=*_z-gxMeta(dc)->sym.sz,
	d=(xx*gxMeta(dc)->sym.snx+yy*gxMeta(dc)->sym.sny+zz*gxMeta(dc)->sym.snz)>>16,
	xn,yn,zn,xx2,yy2,zz2;
  xn=(I64)((U64)d*gxMeta(dc)->sym.snx)>>15;
  yn=(I64)((U64)d*gxMeta(dc)->sym.sny)>>15;
  zn=(I64)((U64)d*gxMeta(dc)->sym.snz)>>15;
  xx=x-xn;
  yy=y-yn;
  zz=z-zn;
  xx2=x+xn;
  yy2=y+yn;
  zz2=z+zn;
  if (gxDistanceSqr((xx>>16)-(gxMeta(dc)->sym.sx*65536))+
	gxDistanceSqr((yy>>16)-(gxMeta(dc)->sym.sy*65536))+
	gxDistanceSqr((zz>>16)-(gxMeta(dc)->sym.sz*65536))<
	gxDistanceSqr((xx2>>16)-(gxMeta(dc)->sym.sx*65536))+
	gxDistanceSqr((yy2>>16)-(gxMeta(dc)->sym.sy*65536))+
	gxDistanceSqr((zz2>>16)-(gxMeta(dc)->sym.sz*65536))) {
    *_x=(xx>>32); *_y=(yy>>32); *_z=(zz>>32);
  } else {
    *_x=(xx2>>32); *_y=(yy2>>32); *_z=(zz2>>32);
  }
}
static I32 *DCDepthBufRst(CDC *dc)
{//Reset device context depth buf to far away.
  if (dc->depth_buf)
    MemSetU32((U8*)dc->depth_buf,0x7fffffff,dc->width_internal*dc->height);
  return dc->depth_buf;
}
static I32 *DCDepthBufAlloc(CDC *dc)
{//Alloc a 32-bit depth buffer for device context.
  if(!gxMeta(dc)->sharedDepth)Free((U8*)dc->depth_buf); gxMeta(dc)->sharedDepth=0;
  dc->depth_buf=(I32*)MAlloc(dc->width_internal*dc->height*sizeof(I32),gxOwner(dc));
  return DCDepthBufRst(dc);
}
static I64 GrHLine(CDC *dc,I64 x1,I64 x2,I64 y,I64 z1,I64 z2)
{//3D. No transformation or thick.
//Returns cnt of pixs changed
  //Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
  I64 dist,dx,dz,z,res=0,i,j,d;
  I32 *db; Bool plot=TRUE; z=dz=0;
  if(dc->flags & DCF_RECORD_EXTENTS) {
    gxRecord(dc,x1,y,1,1);
    if(gxRecord(dc,x2,y,1,1))return 0;
  }
  if (!dc->depth_buf && !gxSpecialInk(gxMeta(dc)->ink)) {
    if (x2<x1) gxSwap(&x1,&x2);
    return GrRect(dc,x1,y,x2-x1+1,1);
  }

  if (y<0) goto gr_done;
  if (x2<x1) {
    gxSwap(&x1,&x2);
    gxSwap(&z1,&z2);
  }
  if (x2<0)
    goto gr_done;
  if (x1<0) {
    i=-x1;
    x1=0;
  } else
    i=0;
  j=0;
  if (x1>=dc->width || y>=dc->height)
    goto gr_done;
  dx=x2+j-(x1-i);
  d=dc->width_internal*y+x1;
  if (db=dc->depth_buf) {
    db+=d;
    if (dx)
      dz=(I64)((U64)(z2-z1)<<32)/dx;
    else
      dz=0;
    z=z1*4294967296LL;
  }
  if (i)
    z+=(U64)i*dz;
  if (x2>=dc->width)
    x2=dc->width-1;

  GXDevice *m=gxMeta(dc);
  if (dc->flags & DCF_LOCATE_NEAREST) {
    if (x1<=m->cur_x && m->cur_x<=x2)
      dist=0;
    else if (m->cur_x<x1)
      dist=gxSquare(x1-m->cur_x);
    else
      dist=gxSquare(m->cur_x-x2);
    dist+=gxSquare(y-m->cur_y);
    if (dist<=m->nearest_dist)
      m->nearest_dist=dist;
  }
  if(dc->flags & DCF_DONT_DRAW)goto gr_done;
  while (x1<=x2) {
    {
      if (db) {
	if (0<=(z>>32)&&(z>>32)<=*db) {
	  *db=(z>>32);
	  plot=TRUE;
	} else
	  plot=FALSE;
      }
      if(plot){ gxWritePixel(dc,dc->body+d,x1,y);res++; }
    }
    d++;
    x1++;
    if (db)
      db++;
    z+=(U64)dz;
  }
gr_done:
  return res;
}
static I64 GrVLine(CDC *dc,I64 x,I64 y1,I64 y2,I64 z1,I64 z2)
{//3D. No transformation or thick.
//Returns cnt of pixs changed
  //Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
  I64 dist,dy,dz,z,res=0,i,j,d;
  I32 *db; Bool plot=TRUE; z=dz=0;
  if(dc->flags & DCF_RECORD_EXTENTS) {
    gxRecord(dc,x,y1,1,1);
    if(gxRecord(dc,x,y2,1,1))return 0;
  }
  if (!dc->depth_buf && !gxSpecialInk(gxMeta(dc)->ink)) {
    if (y2<y1) gxSwap(&y1,&y2);
    return GrRect(dc,x,y1,1,y2-y1+1);
  }

  if (x<0) goto gr_done;
  if (y2<y1) {
    gxSwap(&y1,&y2);
    gxSwap(&z1,&z2);
  }
  if (y2<0)
    goto gr_done;
  if (y1<0) {
    i=-y1;
    y1=0;
  } else
    i=0;
  j=0;
  if (y1>=dc->height || x>=dc->width)
    goto gr_done;
  dy=y2+j-(y1-i);
  d=dc->width_internal*y1+x;
  if (db=dc->depth_buf) {
    db+=d;
    if (dy)
      dz=(I64)((U64)(z2-z1)<<32)/dy;
    else
      dz=0;
    z=z1*4294967296LL;
  }
  if (i)
    z+=(U64)i*dz;
  if (y2>=dc->height)
    y2=dc->height-1;

  GXDevice *m=gxMeta(dc);
  if (dc->flags & DCF_LOCATE_NEAREST) {
    if (y1<=m->cur_y && m->cur_y<=y2)
      dist=0;
    else if (m->cur_y<y1)
      dist=gxSquare(y1-m->cur_y);
    else
      dist=gxSquare(m->cur_y-y2);
    dist+=gxSquare(x-m->cur_x);
    if (dist<=m->nearest_dist)
      m->nearest_dist=dist;
  }
  if(dc->flags & DCF_DONT_DRAW)goto gr_done;
  while (y1<=y2) {
    {
      if (db) {
	if (0<=(z>>32)&&(z>>32)<=*db) {
	  *db=(z>>32);
	  plot=TRUE;
	} else
	  plot=FALSE;
      }
      if(plot){ gxWritePixel(dc,dc->body+d,y1,x);res++; }
    }
    d+=dc->width_internal;
    y1++;
    if (db)
      db+=dc->width_internal;
    z+=(U64)dz;
  }
gr_done:
  return res;
}
static I64 GrFillTri0(CDC *dc,GXPoint *p1,GXPoint *p2,GXPoint *p4)
{//3D. Returns cnt of pixs changed
  if(!gxTriValid(p1,p2,p4))return 0;
  I64 x1,x2,y1,y2,z1,z2,dx1,dy1,dz1,dx2,dy2,dz2,res=0,i,min,max;
  

  if (AbsI64(p1->y-p2->y)+AbsI64(p1->y-p4->y)<=
	AbsI64(p1->x-p2->x)+AbsI64(p1->x-p4->x)) {
//p1 is min x
    if (p4->x<p2->x)
      gxSwapPt(&p4,&p2);
    if (p2->x<p1->x)
      gxSwapPt(&p2,&p1);

      //p2y<=p4y
    if (p4->y<p2->y)
      gxSwapPt(&p4,&p2);

    min=0;
    max=dc->height;


    if ((dy2=p4->y-p1->y)<0) {
      dy1=p2->y-p1->y;
      dx1=((p1->x-p2->x)*4294967296LL)/dy1;
      dz1=((p1->z-p2->z)*4294967296LL)/dy1;

      dx2=((p1->x-p4->x)*4294967296LL)/dy2;
      dz2=((p1->z-p4->z)*4294967296LL)/dy2;
      x1=x2=(p1->x*4294967296LL); y1=p1->y; z1=z2=(p1->z*4294967296LL);
      if (y1+dy2<min) {
	i=min-(y1+dy2);
	if (i>-dy2) goto ft_done;
	dy2+=i;
      }
      if (y1>=max) {
	i=y1-max+1;
	if (i>-dy2)
	  i=-dy2;
	dy2+=i;
	y1-=i;
	x1+=dx1*i;
	x2+=dx2*i;
	z1+=dz1*i;
	z2+=dz2*i;
      }
      while (dy2++) {
	res+=GrHLine(dc,(x1>>32),(x2>>32),y1,(z1>>32),(z2>>32));
	y1--;
	x1+=dx1;
	x2+=dx2;
	z1+=(U64)dz1;
	z2+=(U64)dz2;
      }
      if (dy2=p2->y-p4->y) {
	dx2=((p4->x-p2->x)*4294967296LL)/dy2;
	dz2=((p4->z-p2->z)*4294967296LL)/dy2;
	if (y1+dy2<min) {
	  i=min-(y1+dy2);
	  if (i>-dy2) goto ft_done;
	  dy2+=i;
	}
	if (y1>=max) {
	  i=y1-max+1;
	  if (i>-dy2) goto ft_done;
	  dy2+=i;
	  y1-=i;
	  x1+=dx1*i;
	  x2+=dx2*i;
	  z1+=dz1*i;
	  z2+=dz2*i;
	}
      }
      while (dy2++<=0) {
	res+=GrHLine(dc,(x1>>32),(x2>>32),y1,(z1>>32),(z2>>32));
	y1--;
	x1+=dx1;
	x2+=dx2;
	z1+=(U64)dz1;
	z2+=(U64)dz2;
      }
    } else if ((dy2=p2->y-p1->y)>0) {
      dy1=p4->y-p1->y;
      dx1=((p4->x-p1->x)*4294967296LL)/dy1;
      dz1=((p4->z-p1->z)*4294967296LL)/dy1;

      dx2=((p2->x-p1->x)*4294967296LL)/dy2;
      dz2=((p2->z-p1->z)*4294967296LL)/dy2;
      x1=x2=(p1->x*4294967296LL); y1=p1->y; z1=z2=(p1->z*4294967296LL);
      if (y1+dy2>=max) {
	i=y1+dy2-max+1;
	if (i>dy2) goto ft_done;
	dy2-=i;
      }
      if (y1<min) {
	i=min-y1;
	if (i>dy2)
	  i=dy2;
	dy2-=i;
	y1+=i;
	x1+=dx1*i;
	x2+=dx2*i;
	z1+=dz1*i;
	z2+=dz2*i;
      }
      while (dy2--) {
	res+=GrHLine(dc,(x1>>32),(x2>>32),y1,(z1>>32),(z2>>32));
	y1++;
	x1+=dx1;
	x2+=dx2;
	z1+=(U64)dz1;
	z2+=(U64)dz2;
      }
      if (dy2=p4->y-p2->y) {
	dx2=((p4->x-p2->x)*4294967296LL)/dy2;
	dz2=((p4->z-p2->z)*4294967296LL)/dy2;
	if (y1+dy2>=max) {
	  i=y1+dy2-max+1;
	  if (i>dy2) goto ft_done;
	  dy2-=i;
	}
	if (y1<min) {
	  i=min-y1;
	  if (i>dy2) goto ft_done;
	  dy2-=i;
	  y1+=i;
	  x1+=dx1*i;
	  x2+=dx2*i;
	  z1+=dz1*i;
	  z2+=dz2*i;
	}
      }
      while (dy2-->=0) {
	res+=GrHLine(dc,(x1>>32),(x2>>32),y1,(z1>>32),(z2>>32));
	y1++;
	x1+=dx1;
	x2+=dx2;
	z1+=(U64)dz1;
	z2+=(U64)dz2;
      }
    } else {
      if (dy1=p2->y-p1->y) {
	dx1=((p2->x-p1->x)*4294967296LL)/dy1;
	dz1=((p2->z-p1->z)*4294967296LL)/dy1;
	if (dy2=p2->y-p4->y) {
	  dx2=((p2->x-p4->x)*4294967296LL)/dy2;
	  dz2=((p2->z-p4->z)*4294967296LL)/dy2;
	} else {
	  dx2=0;
	  dz2=0;
	}
	x1=x2=(p2->x*4294967296LL); y1=p2->y; z1=z2=(p2->z*4294967296LL);
	if (y1<min) {
	  i=min-y1;
	  if (i>-dy1)
	    i=-dy1;
	  dy1+=i;
	  y1+=i;
	  x1+=dx1*i;
	  x2+=dx2*i;
	  z1+=dz1*i;
	  z2+=dz2*i;
	}
	while (dy1++<=0) {
	  if (y1<max)
	    res+=GrHLine(dc,(x1>>32),(x2>>32),y1,(z1>>32),(z2>>32));
	  y1++;
	  x1+=dx1;
	  x2+=dx2;
	  z1+=(U64)dz1;
	  z2+=(U64)dz2;
	}
      }
      if (dy1=p4->y-p1->y) {
	dx1=((p1->x-p4->x)*4294967296LL)/dy1;
	dz1=((p1->z-p4->z)*4294967296LL)/dy1;
	if (dy2=p4->y-p2->y) {
	  dx2=((p2->x-p4->x)*4294967296LL)/dy2;
	  dz2=((p2->z-p4->z)*4294967296LL)/dy2;
	} else {
	  dx2=0;
	  dz2=0;
	}
	x1=x2=(p4->x*4294967296LL); y1=p4->y; z1=z2=(p4->z*4294967296LL);
	if (y1-dy1<min) {
	  i=min-(y1-dy1);
	  if (i>dy1) goto ft_done;
	  dy1-=i;
	}
	if (y1>=max) {
	  i=y1-max+1;
	  if (i>dy1) goto ft_done;
	  dy1-=i;
	  y1-=i;
	  x1+=dx1*i;
	  x2+=dx2*i;
	  z1+=dz1*i;
	  z2+=dz2*i;
	}
	while (dy1-->=0) {
	  res+=GrHLine(dc,(x1>>32),(x2>>32),y1,(z1>>32),(z2>>32));
	  y1--;
	  x1+=dx1;
	  x2+=dx2;
	  z1+=(U64)dz1;
	  z2+=(U64)dz2;
	}
      }
    }
  } else {
//p1 is min y
    if (p4->y<p2->y)
      gxSwapPt(&p4,&p2);
    if (p2->y<p1->y)
      gxSwapPt(&p2,&p1);

      //p2x<=p4x
    if (p4->x<p2->x)
      gxSwapPt(&p4,&p2);

    min=0;
    max=dc->width;


    if ((dx2=p4->x-p1->x)<0) {
      dx1=p2->x-p1->x;
      dy1=((p1->y-p2->y)*4294967296LL)/dx1;
      dz1=((p1->z-p2->z)*4294967296LL)/dx1;

      dy2=((p1->y-p4->y)*4294967296LL)/dx2;
      dz2=((p1->z-p4->z)*4294967296LL)/dx2;
      y1=y2=(p1->y*4294967296LL); x1=p1->x; z1=z2=(p1->z*4294967296LL);
      if (x1+dx2<min) {
	i=min-(x1+dx2);
	if (i>-dx2) goto ft_done;
	dx2+=i;
      }
      if (x1>=max) {
	i=x1-max+1;
	if (i>-dx2)
	  i=-dx2;
	dx2+=i;
	x1-=i;
	y1+=dy1*i;
	y2+=dy2*i;
	z1+=dz1*i;
	z2+=dz2*i;
      }
      while (dx2++) {
	res+=GrVLine(dc,x1,(y1>>32),(y2>>32),(z1>>32),(z2>>32));
	x1--;
	y1+=dy1;
	y2+=dy2;
	z1+=(U64)dz1;
	z2+=(U64)dz2;
      }
      if (dx2=p2->x-p4->x) {
	dy2=((p4->y-p2->y)*4294967296LL)/dx2;
	dz2=((p4->z-p2->z)*4294967296LL)/dx2;
	if (x1+dx2<min) {
	  i=min-(x1+dx2);
	  if (i>-dx2) goto ft_done;
	  dx2+=i;
	}
	if (x1>=max) {
	  i=x1-max+1;
	  if (i>-dx2) goto ft_done;
	  dx2+=i;
	  x1-=i;
	  y1+=dy1*i;
	  y2+=dy2*i;
	  z1+=dz1*i;
	  z2+=dz2*i;
	}
      }
      while (dx2++<=0) {
	res+=GrVLine(dc,x1,(y1>>32),(y2>>32),(z1>>32),(z2>>32));
	x1--;
	y1+=dy1;
	y2+=dy2;
	z1+=(U64)dz1;
	z2+=(U64)dz2;
      }
    } else if ((dx2=p2->x-p1->x)>0) {
      dx1=p4->x-p1->x;
      dy1=((p4->y-p1->y)*4294967296LL)/dx1;
      dz1=((p4->z-p1->z)*4294967296LL)/dx1;

      dy2=((p2->y-p1->y)*4294967296LL)/dx2;
      dz2=((p2->z-p1->z)*4294967296LL)/dx2;
      y1=y2=(p1->y*4294967296LL); x1=p1->x; z1=z2=(p1->z*4294967296LL);
      if (x1+dx2>=max) {
	i=x1+dx2-max+1;
	if (i>dx2) goto ft_done;
	dx2-=i;
      }
      if (x1<min) {
	i=min-x1;
	if (i>dx2)
	  i=dx2;
	dx2-=i;
	x1+=i;
	y1+=dy1*i;
	y2+=dy2*i;
	z1+=dz1*i;
	z2+=dz2*i;
      }
      while (dx2--) {
	res+=GrVLine(dc,x1,(y1>>32),(y2>>32),(z1>>32),(z2>>32));
	x1++;
	y1+=dy1;
	y2+=dy2;
	z1+=(U64)dz1;
	z2+=(U64)dz2;
      }
      if (dx2=p4->x-p2->x) {
	dy2=((p4->y-p2->y)*4294967296LL)/dx2;
	dz2=((p4->z-p2->z)*4294967296LL)/dx2;
	if (x1+dx2>=max) {
	  i=x1+dx2-max+1;
	  if (i>dx2) goto ft_done;
	  dx2-=i;
	}
	if (x1<min) {
	  i=min-x1;
	  if (i>dx2) goto ft_done;
	  dx2-=i;
	  x1+=i;
	  y1+=dy1*i;
	  y2+=dy2*i;
	  z1+=dz1*i;
	  z2+=dz2*i;
	}
      }
      while (dx2-->=0) {
	res+=GrVLine(dc,x1,(y1>>32),(y2>>32),(z1>>32),(z2>>32));
	x1++;
	y1+=dy1;
	y2+=dy2;
	z1+=(U64)dz1;
	z2+=(U64)dz2;
      }
    } else {
      if (dx1=p2->x-p1->x) {
	dy1=((p2->y-p1->y)*4294967296LL)/dx1;
	dz1=((p2->z-p1->z)*4294967296LL)/dx1;
	if (dx2=p2->x-p4->x) {
	  dy2=((p2->y-p4->y)*4294967296LL)/dx2;
	  dz2=((p2->z-p4->z)*4294967296LL)/dx2;
	} else {
	  dy2=0;
	  dz2=0;
	}
	y1=y2=(p2->y*4294967296LL); x1=p2->x; z1=z2=(p2->z*4294967296LL);
	if (x1<min) {
	  i=min-x1;
	  if (i>-dx1)
	    i=-dx1;
	  dx1+=i;
	  x1+=i;
	  y1+=dy1*i;
	  y2+=dy2*i;
	  z1+=dz1*i;
	  z2+=dz2*i;
	}
	while (dx1++<=0) {
	  if (x1<max)
	    res+=GrVLine(dc,x1,(y1>>32),(y2>>32),(z1>>32),(z2>>32));
	  x1++;
	  y1+=dy1;
	  y2+=dy2;
	  z1+=(U64)dz1;
	  z2+=(U64)dz2;
	}
      }
      if (dx1=p4->x-p1->x) {
	dy1=((p1->y-p4->y)*4294967296LL)/dx1;
	dz1=((p1->z-p4->z)*4294967296LL)/dx1;
	if (dx2=p4->x-p2->x) {
	  dy2=((p2->y-p4->y)*4294967296LL)/dx2;
	  dz2=((p2->z-p4->z)*4294967296LL)/dx2;
	} else {
	  dy2=0;
	  dz2=0;
	}
	y1=y2=(p4->y*4294967296LL); x1=p4->x; z1=z2=(p4->z*4294967296LL);
	if (x1-dx1<min) {
	  i=min-(x1-dx1);
	  if (i>dx1) goto ft_done;
	  dx1-=i;
	}
	if (x1>=max) {
	  i=x1-max+1;
	  if (i>dx1) goto ft_done;
	  dx1-=i;
	  x1-=i;
	  y1+=dy1*i;
	  y2+=dy2*i;
	  z1+=dz1*i;
	  z2+=dz2*i;
	}
	while (dx1-->=0) {
	  res+=GrVLine(dc,x1,(y1>>32),(y2>>32),(z1>>32),(z2>>32));
	  x1--;
	  y1+=dy1;
	  y2+=dy2;
	  z1+=(U64)dz1;
	  z2+=(U64)dz2;
	}
      }
    }
  }
ft_done:
  return res;
}
static I64 GrFillPoly3(CDC *dc,I64 n,GXPoint *poly)
{//3D. Must be convex.
//Returns cnt of pixs changed
  GXPoint tri[3];
  I64 i,j,x,y,z,res=0;
  if (n<3) return 0;
  if (dc->flags & DCF_SYMMETRY) {
    for (i=1;i<n-1;i++) {
      j=i-1;
      if (i==1) {
	x=poly[j].x; y=poly[j].y; z=poly[j].z;
	if (dc->flags&DCF_TRANSFORMATION)
	  gxTransform(dc,&x,&y,&z);
	DCReflect(dc,&x,&y,&z);
	tri[0].x=x; tri[0].y=y; tri[0].z=z;
      }

      j++;
      if (i==1) {
	x=poly[j].x; y=poly[j].y; z=poly[j].z;
	if (dc->flags&DCF_TRANSFORMATION)
	  gxTransform(dc,&x,&y,&z);
	DCReflect(dc,&x,&y,&z);
      }
      tri[1].x=x; tri[1].y=y; tri[1].z=z;

      j++;
      x=poly[j].x; y=poly[j].y; z=poly[j].z;
      if (dc->flags&DCF_TRANSFORMATION)
	gxTransform(dc,&x,&y,&z);
      DCReflect(dc,&x,&y,&z);
      tri[2].x=x; tri[2].y=y; tri[2].z=z;

      res+=gxMeshTriangle(dc,&tri[0],&tri[1],&tri[2]);
    }
  }
  if (dc->flags&DCF_JUST_MIRROR)
    return res;
  for (i=1;i<n-1;i++) {
    j=i-1;
    if (i==1) {
      x=poly[j].x; y=poly[j].y; z=poly[j].z;
      if (dc->flags&DCF_TRANSFORMATION)
	gxTransform(dc,&x,&y,&z);
      tri[0].x=x; tri[0].y=y; tri[0].z=z;
    }

    j++;
    if (i==1) {
      x=poly[j].x; y=poly[j].y; z=poly[j].z;
      if (dc->flags&DCF_TRANSFORMATION)
	gxTransform(dc,&x,&y,&z);
    }
    tri[1].x=x; tri[1].y=y; tri[1].z=z;

    j++;
    x=poly[j].x; y=poly[j].y; z=poly[j].z;
    if (dc->flags&DCF_TRANSFORMATION)
      gxTransform(dc,&x,&y,&z);
    tri[2].x=x; tri[2].y=y; tri[2].z=z;

    res+=gxMeshTriangle(dc,&tri[0],&tri[1],&tri[2]);
  }
  return res;
}
static I64 GrRect3(CDC *dc,I64 x,I64 y,I64 z,I64 w,I64 h)
{//3D. Width Height. Clipping and transformation.
  GXPoint poly[4];
  poly[0].x=x;
  poly[0].y=y;
  poly[0].z=z;
  poly[1].x=x+w;
  poly[1].y=y;
  poly[1].z=z;
  poly[2].x=x+w;
  poly[2].y=y+h;
  poly[2].z=z;
  poly[3].x=x;
  poly[3].y=y+h;
  poly[3].z=z;
  return GrFillPoly3(dc,4,poly);
}
static Bool GrPlot3B(CDC *dc,I64 x,I64 y,I64 z)
{//3D. Clipping and transformation but no thick.
  I64 _x,_y,_z;
  Bool was_transform=FALSE,was_symmetry=FALSE;
  if (dc->flags & DCF_TRANSFORMATION) {
    gxTransform(dc,&x,&y,&z);
    dc->flags&=~DCF_TRANSFORMATION;
    was_transform=TRUE;
  }
  if (dc->flags & DCF_SYMMETRY) {
    _x=x; _y=y; _z=z;
    DCReflect(dc,&_x,&_y,&_z);
    dc->flags&=~DCF_SYMMETRY;
    gxMeta(dc)->db_z=_z;
    gxPlotThin(dc,_x,_y);
    was_symmetry=TRUE;
    if (dc->flags&DCF_JUST_MIRROR)
      goto gr_done;
  }
  gxMeta(dc)->db_z=z;
  gxPlotThin(dc,x,y);
gr_done:
  if (was_transform)
    dc->flags|=DCF_TRANSFORMATION;
  if (was_symmetry)
    dc->flags|=DCF_SYMMETRY;
  return TRUE;
}
static Bool GrPlot3(CDC *dc,I64 x,I64 y,I64 z)
{//3D. Clipping and transformation and thick.
  I64 _x,_y,_z,w,dist;
  GXPen pen={.raw=gxMeta(dc)->ink}; pen.c0.color=dc->color;
  Bool record,was_transform=FALSE,was_symmetry=FALSE;
  CTask *win_task;
  if (dc->flags & DCF_TRANSFORMATION) {
    gxTransform(dc,&x,&y,&z);
    dc->flags&=~DCF_TRANSFORMATION;
    was_transform=TRUE;
  }
  if (dc->flags & DCF_SYMMETRY) {
    _x=x; _y=y; _z=z;
    DCReflect(dc,&_x,&_y,&_z);
    dc->flags&=~DCF_SYMMETRY;
    GrPlot3(dc,_x,_y,_z);
    was_symmetry=TRUE;
    if (dc->flags&DCF_JUST_MIRROR)
      goto gr_done;
  }
  w=gxThick>>1;
  gxMeta(dc)->db_z=z;
  if (gxMeta(dc)->brush || w<=0)
    gxPlotThin(dc,x,y);
  else if (gxThick<GR_PEN_BRUSHES_NUM) {
    if (pen.c0.rop!=ROPB_COLLISION)
      pen.c0.rop=ROPB_MONO;
    if (dc->depth_buf) {
      if (pen.c1.rop&ROPBF_DITHER) {
	pen.c1.rop=pen.c0.rop;
	if (((x-w)^(y-w))&1) {
	  record=gxPenBlot(dc,x-w,y-w,pen,1,NULL);
	  pen.c0=pen.c1;
	  record=gxPenBlot(dc,x-w,y-w,pen,0,NULL);
	} else {
	  record=gxPenBlot(dc,x-w,y-w,pen,0,NULL);
	  pen.c0=pen.c1;
	  record=gxPenBlot(dc,x-w,y-w,pen,1,NULL);
	}
      } else {
	if (pen.c0.rop==ROPB_COLLISION) {
	  if (pen.c0.color!=(U8)gxMeta(dc)->bkcolor &&
		pen.c0.color!=255)
	    record=gxPenBlot(dc,x-w,y-w,pen,-2,NULL);
	  else
	    record=FALSE;
	} else
	  record=gxPenBlot(dc,x-w,y-w,pen,-1,NULL);
      }
    } else {
      if (pen.c1.rop&ROPBF_DITHER) {
	pen.c1.rop=pen.c0.rop;
	if (((x-w)^(y-w))&1) {
	  record=gxPenBlot(dc,x-w,y-w,pen,1,NULL);
	  pen.c0=pen.c1;
	  record=gxPenBlot(dc,x-w,y-w,pen,0,NULL);
	} else {
	  record=gxPenBlot(dc,x-w,y-w,pen,0,NULL);
	  pen.c0=pen.c1;
	  record=gxPenBlot(dc,x-w,y-w,pen,1,NULL);
	}
      } else {
	if (pen.c0.rop==ROPB_COLLISION) {
	  if (pen.c0.color!=(U8)gxMeta(dc)->bkcolor &&
		pen.c0.color!=255)
	    record=gxPenBlot(dc,x-w,y-w,pen,-2,NULL);
	  else
	    record=FALSE;
	} else
	  record=gxPenBlot(dc,x-w,y-w,pen,-1,NULL);
      }
    }
    if (record) {
      gxWindowPan(dc,&x,&y);
      if (dc->flags & DCF_LOCATE_NEAREST) {
	dist=DistSqrI64(x,y,gxMeta(dc)->cur_x,gxMeta(dc)->cur_y);
	if (dist<=gxMeta(dc)->nearest_dist)
	  gxMeta(dc)->nearest_dist=dist;
      }
      if (dc->flags & DCF_RECORD_EXTENTS) {
	if (x-w<gxMeta(dc)->min_x) gxMeta(dc)->min_x=x-w;
	if (y-w<gxMeta(dc)->min_y) gxMeta(dc)->min_y=y-w;
	if (gxThick & 1) {
	  if (x+w>gxMeta(dc)->max_x) gxMeta(dc)->max_x=x+w;
	  if (y+w>gxMeta(dc)->max_y) gxMeta(dc)->max_y=y+w;
	} else {
	  if (x+w-1>gxMeta(dc)->max_x) gxMeta(dc)->max_x=x+w-1;
	  if (y+w-1>gxMeta(dc)->max_y) gxMeta(dc)->max_y=y+w-1;
	}
      }
    }
  } else
    GrFillCircle(dc,x,y,gxMeta(dc)->db_z,gxThick);
gr_done:
  
  if (was_transform)
    dc->flags|=DCF_TRANSFORMATION;
  if (was_symmetry)
    dc->flags|=DCF_SYMMETRY;
  return TRUE;
}
static Bool GrLine3(CDC *dc,I64 x1,I64 y1,I64 z1,I64 x2,I64 y2,I64 z2,
	I64 step,I64 start)
{//3D. Transformation with thick.
  I64 _x1,_y1,_z1,_x2,_y2,_z2;
  Bool res=FALSE,was_transform=FALSE,was_symmetry=FALSE;
  if (dc->flags & DCF_TRANSFORMATION) {
    gxTransform(dc,&x1,&y1,&z1);
    gxTransform(dc,&x2,&y2,&z2);
    dc->flags&=~DCF_TRANSFORMATION;
    was_transform=TRUE;
  }
  if (dc->flags & DCF_SYMMETRY) {
    _x1=x1; _y1=y1; _z1=z1;
    DCReflect(dc,&_x1,&_y1,&_z1);
    _x2=x2; _y2=y2; _z2=z2;
    DCReflect(dc,&_x2,&_y2,&_z2);
    dc->flags&=~DCF_SYMMETRY;
    res=gxEdge(dc,_x1,_y1,_z1,_x2,_y2,_z2,step,start);
    was_symmetry=TRUE;
    if (dc->flags&DCF_JUST_MIRROR)
      goto gr_done;
  }
  res|=gxEdge(dc,x1,y1,z1,x2,y2,z2,step,start);
gr_done:
  if (was_transform)
    dc->flags|=DCF_TRANSFORMATION;
  if (was_symmetry)
    dc->flags|=DCF_SYMMETRY;
  return res;
}
static GXPoint *gxLight(CDC *dc){GXDevice *m=gxMeta(dc);if(!m->lsReady){
  m->ls.x=37837; //1<<16/Sqrt(3)
  m->ls.y=37837;
  m->ls.z=37837;
 m->lsReady=1;} return &m->ls;}
static U0 DCLighting(CDC *dc,
	GXPoint *p1,GXPoint *p2,GXPoint *p3,U32 color)
{//This is the dft dc->lighting() callback.
  if(!gxTriValid(p1,p2,p3))return;
  struct {I64 x,y,z;} v1,v2;
  I64 i,vn_x,vn_y,vn_z;
  F64 d;

  v1.x=(I64)p1->x-p2->x;
  v1.y=(I64)p1->y-p2->y;
  v1.z=(I64)p1->z-p2->z;

  v2.x=(I64)p3->x-p2->x;
  v2.y=(I64)p3->y-p2->y;
  v2.z=(I64)p3->z-p2->z;

  //V1 and V2 are vects along two sides
  //of the tri joined at p2.

  vn_x=v1.y*v2.z-v1.z*v2.y;
  vn_y=v1.z*v2.x-v1.x*v2.z;
  vn_z=v1.x*v2.y-v1.y*v2.x;
  if (d=Sqrt(gxNormalSquare(vn_x)+gxNormalSquare(vn_y)+gxNormalSquare(vn_z)))
    d=65536.0/d;
  vn_x*=d;
  vn_y*=d;
  vn_z*=d;
//Vn is the cross product of V1 and V3
  //which means it is perpendicular.It
  //is the normal vect to the surface.
  //It has been scaled to length 65536.

  //Light source has been scaled to length 65536.
  i=(vn_x*gxLight(dc)->x+vn_y*gxLight(dc)->y+vn_z*gxLight(dc)->z)>>16;
//The dot product of the light source
  //vect and the surface normal
  //gives an illumination number.
  //65536*65536>>16=65536

  //TempleOS will generate a random U16
  //and compare to dither_probability_u16 and
  //will pick from two colors.
  //Probability dithering does not work with thick>1 at this time.
  if (color&ROPF_TWO_SIDED) {
    color&=~ROPF_TWO_SIDED;
    i=AbsI64(i)<<1;
  } else
    i+=65536;
  if (color&ROPF_HALF_RANGE_COLOR) {
    color&=~ROPF_HALF_RANGE_COLOR;
    i>>=1;
    if (color>=8) {
      color-=8;
      i+=65536;
    }
  }
  if (i<65536) {
    gxMeta(dc)->ink=ROPF_PROBABILITY_DITHER+(color<<16);
    gxMeta(dc)->probability=i;
  } else {
    gxMeta(dc)->ink=ROPF_PROBABILITY_DITHER+((color^8)<<16)+color;
    gxMeta(dc)->probability=i-65536;
  }
  dc->color=gxMeta(dc)->ink&15;
}
static I64 Gr3Mesh(CDC *dc,I64 vertex_cnt,GXPoint *p,
	I64 tri_cnt,GXFace *tri)
{//Returns cnt of pixs changed.
  U32 old_color=dc->color,old_ink=gxMeta(dc)->ink;
  I64 i,x,y,z,res=0;
  GXPoint *pt,*pt_sym,*p_sym,*dst;
  GXFace *tri_sym=tri;
  if (dc->flags&DCF_TRANSFORMATION) {
    dst=pt=gxMeshTransformed;
    for (i=0;i<vertex_cnt;i++,p++,dst++) {
      x=p->x; y=p->y; z=p->z;
      gxTransform(dc,&x,&y,&z);
      dst->x=x; dst->y=y; dst->z=z;
    }
    p=pt;
  } else
    pt=NULL;

  if (dc->flags & DCF_SYMMETRY) {
    dst=pt_sym=gxMeshMirrored;
    p_sym=p;
    for (i=0;i<vertex_cnt;i++,p_sym++,dst++) {
      x=p_sym->x; y=p_sym->y; z=p_sym->z;
      DCReflect(dc,&x,&y,&z);
      dst->x=x; dst->y=y; dst->z=z;
    }
    p_sym=pt_sym;
    for (i=0;i<tri_cnt;i++,tri_sym++) {
      if(!gxLighting(dc,&p_sym[tri_sym->nums[0]],&p_sym[tri_sym->nums[2]],
	    &p_sym[tri_sym->nums[1]],tri_sym->color))return res;
      res+=gxMeshTriangle(dc,&p_sym[tri_sym->nums[0]],&p_sym[tri_sym->nums[2]],
	    &p_sym[tri_sym->nums[1]]);
    }
    
    if (dc->flags&DCF_JUST_MIRROR)
      goto mesh_done;
  }
  for (i=0;i<tri_cnt;i++,tri++) {
    if(!gxLighting(dc,&p[tri->nums[0]],&p[tri->nums[1]],
	  &p[tri->nums[2]],tri->color))return res;
    res+=gxMeshTriangle(dc,&p[tri->nums[0]],&p[tri->nums[1]],&p[tri->nums[2]]);
  }
mesh_done:
  dc->color=old_color; gxMeta(dc)->ink=old_ink;
  
  return res;
}
static Bool GrEllipse3(CDC *dc,
		I64 cx,I64 cy,I64 cz,
		I64 x_radius,I64 y_radius,
		F64 rot_angle,
		I64 step,
		F64 start_radians,
		F64 len_radians)
{//3D. Transformation with thick.
  Bool res;
  I64 x,y,z,xx,yy,zz;
  F64 m1,arg1,m2,arg2,s,c;
  if (dc->flags & DCF_TRANSFORMATION) {
    dc->flags&=~DCF_TRANSFORMATION;
    gxTransform(dc,&cx,&cy,&cz);

    c=Cos(rot_angle);
    s=Sin(rot_angle);

    x_radius<<=16;
    y_radius<<=16;

    xx=0;
    yy=0;
    zz=0;
    gxTransform(dc,&xx,&yy,&zz);

    x=x_radius*c;
    y=x_radius*s;
    z=0;
    gxTransform(dc,&x,&y,&z);
    x-=xx;
    y-=yy;
    z-=zz;
    R2P(&m1,&arg1,x,y);

    x=-y_radius*s;
    y=y_radius*c;
    z=0;
    gxTransform(dc,&x,&y,&z);
    x-=xx;
    y-=yy;
    z-=zz;
    R2P(&m2,&arg2,x,y);
    m2*=__builtin_fabs(Sin(arg2-arg1));

    res=Ellipse((U8*)dc,cx,cy,cz,
	  gxRad(m1/0x10000),gxRad(m2/0x10000),&gxArcPlot,-arg1,step,start_radians,len_radians);
    dc->flags|=DCF_TRANSFORMATION;
  } else
    res=Ellipse((U8*)dc,cx,cy,cz,x_radius,y_radius,&gxArcPlot,
	  rot_angle,step,start_radians,len_radians);
  return res;
}
static Bool GrCircle3(CDC *dc,I64 cx,I64 cy,I64 cz,I64 radius,
  I64 step,F64 start_radians,F64 len_radians)
{//3D. Transformation with thick.
  if (dc->flags & DCF_TRANSFORMATION)
    return GrEllipse3(dc,cx,cy,cz,radius,radius,0,step,
	  start_radians,len_radians);
  else
    return Circle((U8*)dc,cx,cy,cz,radius,&gxArcPlot,step,
	  start_radians,len_radians);
}
static Bool GrRegPoly3(CDC *dc,
		I64 cx,I64 cy,I64 cz,
		I64 x_radius,I64 y_radius,I64 sides,
		F64 rot_angle,
		I64 step,
		F64 start_radians,
		F64 len_radians)
{//3D. Clipping and transform and thick.
  Bool res;
  I64 x,y,z,xx,yy,zz;
  F64 m1,arg1,m2,arg2,s,c;
  if (dc->flags & DCF_TRANSFORMATION) {
    dc->flags&=~DCF_TRANSFORMATION;
    gxTransform(dc,&cx,&cy,&cz);

    c=Cos(rot_angle);
    s=Sin(rot_angle);

    x_radius<<=16;
    y_radius<<=16;

    xx=0;
    yy=0;
    zz=0;
    gxTransform(dc,&xx,&yy,&zz);

    x=x_radius*c;
    y=x_radius*s;
    z=0;
    gxTransform(dc,&x,&y,&z);
    x-=xx;
    y-=yy;
    z-=zz;
    R2P(&m1,&arg1,x,y);

    x=-y_radius*s;
    y=y_radius*c;
    z=0;
    gxTransform(dc,&x,&y,&z);
    x-=xx;
    y-=yy;
    z-=zz;
    R2P(&m2,&arg2,x,y);
    m2*=__builtin_fabs(Sin(arg2-arg1));

    res=RegPoly((U8*)dc,cx,cy,cz,
	  gxRad(m1/0x10000),gxRad(m2/0x10000),sides,&gxArcPlot,-arg1,
	  step,start_radians,len_radians);
    dc->flags|=DCF_TRANSFORMATION;
  } else
    res=RegPoly((U8*)dc,cx,cy,cz,x_radius,y_radius,sides,&gxArcPlot,
	  rot_angle,step,start_radians,len_radians);
  return res;
}
static Bool GrPutChar3(CDC *dc,I64 x,I64 y,I64 z,U8 ch)
{//3D. Transformation. DCF_SYMMETRY is silly.
  if (dc->flags & DCF_TRANSFORMATION)
    gxTransform(dc,&x,&y,&z);
  gxWindowPan(dc,&x,&y);return GrPutChar(dc,x,y,ch);
}
static I64 GrFloodFill3(CDC *dc,I64 x1,I64 y1,I64 z1,Bool not_color)
{//3D. Transformation.
//not_color=TRUE means fill up to everything which is not the current color.
  //not_color means fill all parts equ to the color under the point.
  //Returns cnt of pixs changed
  I64 res,old_flags=dc->flags,
	_x,_y,_z;
  if (dc->flags & DCF_TRANSFORMATION) {
    gxTransform(dc,&x1,&y1,&z1);
    dc->flags&=~DCF_TRANSFORMATION;
  }
  if (dc->flags & DCF_SYMMETRY) {
    _x=x1; _y=y1; _z=z1;
    DCReflect(dc,&_x,&_y,&_z);
    dc->flags&=~DCF_SYMMETRY;
    res=GrFloodFill(dc,_x,_y,not_color,_z,dc->depth_buf);
    if (dc->flags&DCF_JUST_MIRROR)
      goto gr_done;
  }
  res=GrFloodFill(dc,x1,y1,not_color,z1,dc->depth_buf);
gr_done:
  dc->flags=old_flags;
  return res;
}
static Bool GrArrow3(CDC *dc,I64 x1,I64 y1,I64 z1,
	I64 x2,I64 y2,I64 z2,F64 w,I64 step,I64 start)
{//3D. Transformation with thick.
  I64 _x1,_y1,_z1,_x2,_y2,_z2,dx,dy;
  F64 d;
  Bool res=FALSE,was_transform=FALSE,was_symmetry=FALSE;
  if (dc->flags & DCF_TRANSFORMATION) {
    gxTransform(dc,&x1,&y1,&z1);
    gxTransform(dc,&x2,&y2,&z2);
    dc->flags&=~DCF_TRANSFORMATION;
    was_transform=TRUE;
  }
  if (dc->flags & DCF_SYMMETRY) {
    _x1=x1; _y1=y1; _z1=z1;
    DCReflect(dc,&_x1,&_y1,&_z1);
    _x2=x2; _y2=y2; _z2=z2;
    DCReflect(dc,&_x2,&_y2,&_z2);
    dc->flags&=~DCF_SYMMETRY;
    res=gxEdge(dc,_x1,_y1,_z1,_x2,_y2,_z2,step,start);
    dx=_x2-_x1; dy=_y2-_y1;
    if (d=Sqrt((F64)dx*dx+(F64)dy*dy)) {
      d=w*gxThick/d;
      res|=gxEdge(dc,_x2-dx*d+dy*d+0.5,_y2-dy*d-dx*d+0.5,_z2,
	    _x2,_y2,_z2,step,0);
      res|=gxEdge(dc,_x2-dx*d-dy*d+0.5,_y2-dy*d+dx*d+0.5,_z2,
	    _x2,_y2,_z2,step,0);
    }
    was_symmetry=TRUE;
    if (dc->flags&DCF_JUST_MIRROR)
      goto gr_done;
  }
  res|=gxEdge(dc,x1,y1,z1,x2,y2,z2,step,start);
  dx=x2-x1; dy=y2-y1;
  if (d=Sqrt((F64)dx*dx+(F64)dy*dy)) {
    d=w*gxThick/d;
    res|=gxEdge(dc,x2-dx*d+dy*d+0.5,y2-dy*d-dx*d+0.5,z2,
	  x2,y2,z2,step,0);
    res|=gxEdge(dc,x2-dx*d-dy*d+0.5,y2-dy*d+dx*d+0.5,z2,
	  x2,y2,z2,step,0);
  }
gr_done:
  if (was_transform)
    dc->flags|=DCF_TRANSFORMATION;
  if (was_symmetry)
    dc->flags|=DCF_SYMMETRY;
  return res;
}
static Bool DCSymmetry3Set(CDC *dc,I64 x1,I64 y1,I64 z1,
	I64 x2,I64 y2,I64 z2,I64 x3,I64 y3,I64 z3)
{//3D. Set device context's symmetry.
  F64 d,x,y,z,xx,yy,zz;
  I64 xx1,yy1,zz1,xx2,yy2,zz2,*r;
  xx1=x1-x2; yy1=y1-y2; zz1=z1-z2;
  xx2=x3-x2; yy2=y3-y2; zz2=z3-z2;
  if (!xx1 && !yy1 && !zz1 ||
	!xx2 && !yy2 && !zz2 ||
	xx1==xx2 && yy1==yy2 && zz1==zz2)
    return FALSE;

  x=yy1*zz2-zz1*yy2;
  y=-xx1*zz2+zz1*xx2;
  z=xx1*yy2-yy1*xx2;
  if (dc->flags & DCF_TRANSFORMATION) {
    r=gxMeta(dc)->r;
    xx=x*r[0]+y*r[1]+z*r[2];
    yy=x*r[4]+y*r[5]+z*r[6];
    zz=x*r[8]+y*r[9]+z*r[10];
    x=xx; y=yy; z=zz;
  }
  if (d=Sqrt(gxNormalSquare(x)+gxNormalSquare(y)+gxNormalSquare(z))) {
    d=GR_SCALE/d;
    gxMeta(dc)->sym.snx = d*x;
    gxMeta(dc)->sym.sny = d*y;
    gxMeta(dc)->sym.snz = d*z;
  }
  if (dc->flags & DCF_TRANSFORMATION)
    gxTransform(dc,&x1,&y1,&z1);
  gxMeta(dc)->sym.sx=x1;
  gxMeta(dc)->sym.sy=y1;
  gxMeta(dc)->sym.sz=z1;
  return TRUE;
}
static U0 DCThickScale(CDC *dc)
{//Scale device context's thick by norm of transformation.
  I64 d;
  if (dc->flags&DCF_TRANSFORMATION) {
    if (gxThick) {
      d=(U64)gxThick*gxMeta(dc)->r_norm+0x80000000; //Round
      gxThick=ClampI64(d>>32,1,63);
      if (gxThick<1)
	gxThick=1;
    }
  }
}
static Bool Gr2Bezier3(CDC *dc,GXPoint *ctrl)
{//2nd order. Clipping and transform and thick.
  Bool res=FALSE;
  I64 i,x,y,z,
	old_flags=dc->flags;
  GXPoint *ctrl2=NULL,*ctrl3=NULL;
  if (dc->flags & DCF_TRANSFORMATION) {
    ctrl2=gxControl2;
    for (i=0;i<3;i++) {
      x=ctrl[i].x;
      y=ctrl[i].y;
      z=ctrl[i].z;
      gxTransform(dc,&x,&y,&z);
      ctrl2[i].x=x;
      ctrl2[i].y=y;
      ctrl2[i].z=z;
    }
    dc->flags&=~DCF_TRANSFORMATION;
    ctrl=ctrl2;
  }
  if (dc->flags & DCF_SYMMETRY) {
    ctrl3=gxControl3;
    for (i=0;i<3;i++) {
      x=ctrl[i].x;
      y=ctrl[i].y;
      z=ctrl[i].z;
      DCReflect(dc,&x,&y,&z);
      ctrl3[i].x=x;
      ctrl3[i].y=y;
      ctrl3[i].z=z;
    }
    dc->flags&=~DCF_SYMMETRY;
    if(!gxCurveValid(ctrl3,3))goto gr_done;
    res=Bezier2((U8*)dc,ctrl3,&gxStrokeZ,TRUE);
    if (dc->flags & DCF_JUST_MIRROR)
      goto gr_done;
  }

  if(!gxCurveValid(ctrl,3))goto gr_done;
  res|=Bezier2((U8*)dc,ctrl,&gxStrokeZ,TRUE);
gr_done:
  
  
  dc->flags=old_flags;
  return res;
}
static Bool Gr3Bezier3(CDC *dc,GXPoint *ctrl)
{//3rd order. Clipping and transform and thick.
  Bool res=FALSE;
  I64 i,x,y,z,
	old_flags=dc->flags;
  GXPoint *ctrl2=NULL,*ctrl3=NULL;
  if (dc->flags & DCF_TRANSFORMATION) {
    ctrl2=gxControl2;
    for (i=0;i<4;i++) {
      x=ctrl[i].x;
      y=ctrl[i].y;
      z=ctrl[i].z;
      gxTransform(dc,&x,&y,&z);
      ctrl2[i].x=x;
      ctrl2[i].y=y;
      ctrl2[i].z=z;
    }
    dc->flags&=~DCF_TRANSFORMATION;
    ctrl=ctrl2;
  }
  if (dc->flags & DCF_SYMMETRY) {
    ctrl3=gxControl3;
    for (i=0;i<4;i++) {
      x=ctrl[i].x;
      y=ctrl[i].y;
      z=ctrl[i].z;
      DCReflect(dc,&x,&y,&z);
      ctrl3[i].x=x;
      ctrl3[i].y=y;
      ctrl3[i].z=z;
    }
    dc->flags&=~DCF_SYMMETRY;
    if(!gxCurveValid(ctrl3,4))goto gr_done;
    res=Bezier3((U8*)dc,ctrl3,&gxStrokeZ,TRUE);
    if (dc->flags & DCF_JUST_MIRROR)
      goto gr_done;
  }

  if(!gxCurveValid(ctrl,4))goto gr_done;
  res|=Bezier3((U8*)dc,ctrl,&gxStrokeZ,TRUE);
gr_done:
  
  
  dc->flags=old_flags;
  return res;
}
static I64 Gr2BSpline3(CDC *dc,GXPoint *ctrl,I64 cnt,Bool closed)
{//2nd order. Clipping and transform and thick.
  Bool res=FALSE;
  I64 i,x,y,z,
	old_flags=dc->flags;
  GXPoint *ctrl2=NULL,*ctrl3=NULL;
  if (dc->flags & DCF_TRANSFORMATION) {
    ctrl2=gxControl2;
    for (i=0;i<cnt;i++) {
      x=ctrl[i].x;
      y=ctrl[i].y;
      z=ctrl[i].z;
      gxTransform(dc,&x,&y,&z);
      ctrl2[i].x=x;
      ctrl2[i].y=y;
      ctrl2[i].z=z;
    }
    dc->flags&=~DCF_TRANSFORMATION;
    ctrl=ctrl2;
  }
  if (dc->flags & DCF_SYMMETRY) {
    ctrl3=gxControl3;
    for (i=0;i<cnt;i++) {
      x=ctrl[i].x;
      y=ctrl[i].y;
      z=ctrl[i].z;
      DCReflect(dc,&x,&y,&z);
      ctrl3[i].x=x;
      ctrl3[i].y=y;
      ctrl3[i].z=z;
    }
    dc->flags&=~DCF_SYMMETRY;
    if(!gxCurveValid(ctrl3,cnt))goto gr_done;
    res=BSpline2((U8*)dc,ctrl3,cnt,&gxStrokeZ,closed);
    if (dc->flags & DCF_JUST_MIRROR)
      goto gr_done;
  }

  if(!gxCurveValid(ctrl,cnt))goto gr_done;
  res|=BSpline2((U8*)dc,ctrl,cnt,&gxStrokeZ,closed);
gr_done:
  
  
  dc->flags=old_flags;
  return res;
}
static Bool Gr3BSpline3(CDC *dc,GXPoint *ctrl,I64 cnt,Bool closed)
{//3rd order. Clipping and transform and thick.
  Bool res=FALSE;
  I64 i,x,y,z,
	old_flags=dc->flags;
  GXPoint *ctrl2=NULL,*ctrl3=NULL;
  if (dc->flags & DCF_TRANSFORMATION) {
    ctrl2=gxControl2;
    for (i=0;i<cnt;i++) {
      x=ctrl[i].x;
      y=ctrl[i].y;
      z=ctrl[i].z;
      gxTransform(dc,&x,&y,&z);
      ctrl2[i].x=x;
      ctrl2[i].y=y;
      ctrl2[i].z=z;
    }
    dc->flags&=~DCF_TRANSFORMATION;
    ctrl=ctrl2;
  }
  if (dc->flags & DCF_SYMMETRY) {
    ctrl3=gxControl3;
    for (i=0;i<cnt;i++) {
      x=ctrl[i].x;
      y=ctrl[i].y;
      z=ctrl[i].z;
      DCReflect(dc,&x,&y,&z);
      ctrl3[i].x=x;
      ctrl3[i].y=y;
      ctrl3[i].z=z;
    }
    dc->flags&=~DCF_SYMMETRY;
    if(!gxCurveValid(ctrl3,cnt))goto gr_done;
    res=BSpline3((U8*)dc,ctrl3,cnt,&gxStrokeZ,closed);
    if (dc->flags & DCF_JUST_MIRROR)
      goto gr_done;
  }

  if(!gxCurveValid(ctrl,cnt))goto gr_done;
  res|=BSpline3((U8*)dc,ctrl,cnt,&gxStrokeZ,closed);
gr_done:
  
  
  dc->flags=old_flags;
  return res;
}
static U0 Sprite3B(CDC *dc,I64 x,I64 y,I64 z,I64 elems)
{//Plot a sprite into a CDC, post transform xyz translation.
  I64 old_x=gxMeta(dc)->x,old_y=gxMeta(dc)->y,old_z=gxMeta(dc)->z,
	old_flags=dc->flags&DCF_TRANSFORMATION;
  gxMeta(dc)->x=x; gxMeta(dc)->y=y; gxMeta(dc)->z=z;
  dc->flags|=DCF_TRANSFORMATION;
  gxSpriteValidated(dc,0,0,0,elems,0);
  gxMeta(dc)->x=old_x; gxMeta(dc)->y=old_y; gxMeta(dc)->z=old_z;
  dc->flags=dc->flags&~DCF_TRANSFORMATION|old_flags;
}
static U0 Sprite3Mat4x4B(CDC *dc,I64 x,I64 y,I64 z,I64 elems,I64 *m)
{//Plot rotated by matrix.
  I64 local_r[16];
  I64 *r=gxMeta(dc)->transform?(I64*)MAlloc(128,gxOwner(dc)):local_r;
  if(!r){memoryFault=1;return;}
  I64 *old_r=gxMeta(dc)->r,new_m[16],
	old_flags=dc->flags&DCF_TRANSFORMATION;
  memcpy(new_m,m,16*sizeof(I64));
  dc->flags|=DCF_TRANSFORMATION;
  Mat4x4TranslationAdd(new_m,x,y,z);
  gxMeta(dc)->r=Mat4x4MulMat4x4Equ(r,old_r,new_m);
  gxSpriteValidated(dc,0,0,0,elems,0);
  gxMeta(dc)->r=old_r;
  if(r!=local_r)Free((U8*)r);
  dc->flags=dc->flags&~DCF_TRANSFORMATION|old_flags;
}
static U0 Sprite3XB(CDC *dc,I64 x,I64 y,I64 z,I64 elems,F64 theta)
{//Plot rotated around X axis.
  I64 r[16];
  Mat4x4IdentEqu(r);
  Mat4x4RotX(r,theta);
  Sprite3Mat4x4B(dc,x,y,z,elems,r);
}
static U0 Sprite3YB(CDC *dc,I64 x,I64 y,I64 z,I64 elems,F64 theta)
{//Plot rotated around Y axis.
  I64 r[16];
  Mat4x4IdentEqu(r);
  Mat4x4RotY(r,theta);
  Sprite3Mat4x4B(dc,x,y,z,elems,r);
}
static U0 Sprite3ZB(CDC *dc,I64 x,I64 y,I64 z,I64 elems,F64 theta)
{//Plot rotated around Z axis.
  I64 r[16];
  Mat4x4IdentEqu(r);
  Mat4x4RotZ(r,theta);
  Sprite3Mat4x4B(dc,x,y,z,elems,r);
}
#define GX_ATTRF_SEL 1073741824U
#define GX_ATTRF_INVERT 536870912U
#define GX_ATTRF_BLINK 268435456U
#define GX_ATTRF_UNDERLINE 2147483648U
static U8 gxTextAttr(U32 cur_ch,Bool blink_flag) { U8 attr=cur_ch>>8;
      if (cur_ch & (GX_ATTRF_UNDERLINE|GX_ATTRF_SEL|GX_ATTRF_INVERT|GX_ATTRF_BLINK)) {
	if (cur_ch & GX_ATTRF_SEL)
	  attr=attr^0xFF;
	if (cur_ch & GX_ATTRF_INVERT)
	  attr=(attr<<4)|(attr>>4);
	if (cur_ch & GX_ATTRF_BLINK && blink_flag)
	  attr=(attr<<4)|(attr>>4);
      }
  return attr;
}
static Bool gxBlotOutside(CDC *dc,I64 x,I64 y,I64 dx,I64 dy,I64 ex,I64 ey) {
      if ((I32)x!=x || (I32)y!=y)return FALSE;
      I64 l=x+(dx<0?dx:0)+(ex<0?ex:0), r=x+(dx>0?dx:0)+(ex>0?ex:0);
      I64 t=y+(dy<0?dy:0)+(ey<0?ey:0), b=y+(dy>0?dy:0)+(ey>0?ey:0);
      if ((I32)l!=l || (I32)r!=r || (I32)t!=t || (I32)b!=b)return FALSE;
      gxWindowPan(dc,&l,&t);
      gxWindowPan(dc,&r,&b);
      return r<0 || b<0 || l>=dc->width || t>=dc->height;
    }
static void gxBlotPixel(CDC *dc,I64 x,I64 y,I64 z,I64 color,U32 pen) {
      gxWindowPan(dc,&x,&y);
      if((U64)x>=dc->width || (U64)y>=dc->height)return;
      if(((pen>>8)&255)==3) {
        if(!color)return;
        color=pen&255;
      } else if(color==255)return;
      if(dc->flags&DCF_LOCATE_NEAREST)gxLocate(dc,x,y);
      if(gxRecord(dc,x,y,1,1)||(dc->flags&DCF_DONT_DRAW))return;
      int k=y*dc->width_internal+x;
      if(dc->depth_buf) {
        if(z<0 || z>dc->depth_buf[k])return;
        dc->depth_buf[k]=z;
      }
      if(((pen>>8)&255)==ROPB_XOR)color^=dc->body[k];
      dc->body[k]=color;
    }
static I64 GrBlot3(CDC *dc,I64 x1,I64 y1,I64 z1,CDC *img)
{//3D. Clipping and transformation.
  U32 old_color=gxMeta(dc)->ink;
  I64  color,i,j,w=img->width,h=img->height,
	d1,dx1,dy1,dz1,
	d2,dx2,dy2,dz2,
	adx1,ady1,adz1,
	adx2,ady2,adz2,
	x2,y2,z2,x3,y3,z3,
	dw,dh,x,y,_x1,_y1,_z1,_x2,_y2,_z2,_x3,_y3,_z3,
	last_x=0,last_y=0,res=0;
  Bool first;
  CDC *old_brush=dc->brush;

  if (dc->depth_buf || dc->flags & (DCF_TRANSFORMATION | DCF_SYMMETRY)) {
    x2=x1+w; y2=y1; z2=z1;
    x3=x1; y3=y1+h; z3=z1;
    if (dc->flags & DCF_TRANSFORMATION) {
      gxTransform(dc,&x1,&y1,&z1);
      gxTransform(dc,&x2,&y2,&z2);
      gxTransform(dc,&x3,&y3,&z3);
    }
    if (dc->flags & DCF_SYMMETRY) {
      _x1=x1; _y1=y1; _z1=z1;
      DCReflect(dc,&_x1,&_y1,&_z1);
      _x2=x2; _y2=y2; _z2=z2;
      DCReflect(dc,&_x2,&_y2,&_z2);
      _x3=x3; _y3=y3; _z3=z3;
      DCReflect(dc,&_x3,&_y3,&_z3);
      dx1=_x2-_x1; dy1=_y2-_y1; dz1=_z2-_z1;
      dx2=_x3-_x1; dy2=_y3-_y1; dz2=_z3-_z1;
      adx1=AbsI64(dx1); ady1=AbsI64(dy1); adz1=AbsI64(dz1);
      adx2=AbsI64(dx2); ady2=AbsI64(dy2); adz2=AbsI64(dz2);

      if (adx1>=ady1) {
	if (adx1>=adz1)
	  d1=adx1;
	else
	  d1=adz1;
      } else {
	if (ady1>=adz1)
	  d1=ady1;
	else
	  d1=adz1;
      }
      if (adx2>=ady2) {
	if (adx2>=adz2)
	  d2=adx2;
	else
	  d2=adz2;
      } else {
	if (ady2>=adz2)
	  d2=ady2;
	else
	  d2=adz2;
      }

      if (AbsI64(d1)!=w ||AbsI64(d2)!=h) {
	d1<<=1;
	d2<<=1;
      }
      if(d1>65536 || d2>65536 || d1*d2>67108864)goto gr_done;
      if (d1 && d2 && gxBlotOutside(dc,_x1,_y1,dx1,dy1,dx2,dy2)) {
        res=1;
        goto normal_image;
      }
      if (d1) {
	dx1=((I64)((U64)dx1<<32))/d1;
	dy1=((I64)((U64)dy1<<32))/d1;
	dz1=((I64)((U64)dz1<<32))/d1;
      } else
	goto normal_image;
      if (d2) {
	dx2=((I64)((U64)dx2<<32))/d2;
	dy2=((I64)((U64)dy2<<32))/d2;
	dz2=((I64)((U64)dz2<<32))/d2;
      } else
	goto normal_image;
      dc->brush=NULL;
      x=0;y=0;
      dw=((I64)((U64)w<<32))/d1;
      dh=((I64)((U64)h<<32))/d2;

      first=TRUE;
      _x1=(U64)_x1<<32; _y1=(U64)_y1<<32; _z1=(U64)_z1<<32;
      for (j=0;j<=d1;j++) {
	_x2=_x1; _y2=_y1; _z2=_z1;
	y=0;
	for (i=0;i<=d2;i++) {
	  if ((_x2>>32)!=last_x || (_y2>>32)!=last_y ||first) {
	    color=GrPeek(img,(x>>32),(y>>32));
            if(color>=0) gxBlotPixel(dc,(_x2>>32),(_y2>>32),(_z2>>32),color,old_color);
          }
          first=FALSE;
	  last_x=(_x2>>32); last_y=(_y2>>32);
	  _x2+=(U64)dx2; _y2+=(U64)dy2; _z2+=(U64)dz2;
	  y+=(U64)dh;
	}
	_x1+=(U64)dx1; _y1+=(U64)dy1; _z1+=(U64)dz1;
	x+=(U64)dw;
      }
      res=1;
normal_image:
      if (dc->flags&DCF_JUST_MIRROR)
	goto gr_done;
    }
    dx1=x2-x1; dy1=y2-y1; dz1=z2-z1;
    dx2=x3-x1; dy2=y3-y1; dz2=z3-z1;
    adx1=AbsI64(dx1); ady1=AbsI64(dy1); adz1=AbsI64(dz1);
    adx2=AbsI64(dx2); ady2=AbsI64(dy2); adz2=AbsI64(dz2);

    if (adx1>=ady1) {
      if (adx1>=adz1)
	d1=adx1;
      else
	d1=adz1;
    } else {
      if (ady1>=adz1)
	d1=ady1;
      else
	d1=adz1;
    }
    if (adx2>=ady2) {
      if (adx2>=adz2)
	d2=adx2;
      else
	d2=adz2;
    } else {
      if (ady2>=adz2)
	d2=ady2;
      else
	d2=adz2;
    }
    if (AbsI64(d1)!=w ||AbsI64(d2)!=h) {
      d1<<=1;
      d2<<=1;
    }
    if(d1>65536 || d2>65536 || d1*d2>67108864)goto gr_done;
      if (d1 && d2 && gxBlotOutside(dc,x1,y1,dx1,dy1,dx2,dy2)) {
        res=1;
        goto gr_done;
      }
      if (d1) {
      dx1=((I64)((U64)dx1<<32))/d1;
      dy1=((I64)((U64)dy1<<32))/d1;
      dz1=((I64)((U64)dz1<<32))/d1;
    } else
      goto gr_done;
    if (d2) {
      dx2=((I64)((U64)dx2<<32))/d2;
      dy2=((I64)((U64)dy2<<32))/d2;
      dz2=((I64)((U64)dz2<<32))/d2;
    } else
      goto gr_done;
    dc->brush=NULL;
    x=0;y=0;
    dw=((I64)((U64)w<<32))/d1;
    dh=((I64)((U64)h<<32))/d2;

    first=TRUE;
    x1=(U64)x1<<32; y1=(U64)y1<<32; z1=(U64)z1<<32;
    for (j=0;j<=d1;j++) {
      x2=x1; y2=y1; z2=z1;
      y=0;
      for (i=0;i<=d2;i++) {
	if ((x2>>32)!=last_x || (y2>>32)!=last_y || first) {
	  color=GrPeek(img,(x>>32),(y>>32));
            if(color>=0) gxBlotPixel(dc,(x2>>32),(y2>>32),(z2>>32),color,old_color);
          }
          first=FALSE;
	last_x=(x2>>32); last_y=(y2>>32);
	x2+=(U64)dx2; y2+=(U64)dy2; z2+=(U64)dz2;
	y+=(U64)dh;
      }
      x1+=(U64)dx1; y1+=(U64)dy1; z1+=(U64)dz1;
      x+=(U64)dw;
    }
    res=1;  //TODO: check off scrn
  } else
    res=GrBlot(dc,x1,y1,img);
gr_done:

  dc->brush=old_brush;
  return res;
}
