static I64 GrHLine(CDC *dc,I64 x1,I64 x2,I64 y,I64 z1,I64 z2);
static I64 GrVLine(CDC *dc,I64 x,I64 y1,I64 y2,I64 z1,I64 z2);
static I64 GrRectB(CDC *dc,I64 x1,I64 y1,I64 x2,I64 y2)
{//2D. Two point. Clipping but not transformation.
  if (x2<x1) gxSwap(&x1,&x2);
  if (y2<y1) gxSwap(&y1,&y2);
  return GrRect(dc,x1,y1,x2-x1+1,y2-y1+1);
}
static U0 GrBorder(CDC *dc,I64 x1,I64 y1,I64 x2,I64 y2,
	I64 step,I64 start)
{//2D. Transformation with thick.
//Can be used with ROPF_DITHER+WHITE<<16+BLACK for dotted rect.
  GrLine(dc,x1,y1,x2,y1,step,start);
  GrLine(dc,x2,y1,x2,y2,step,start);
  GrLine(dc,x2,y2,x1,y2,step,start);
  GrLine(dc,x1,y2,x1,y1,step,start);
}
#define GR_PEN_BRUSHES_NUM 64
static int circle_lo[64][64],circle_hi[64][64];
static void gxPens(void){static Bool ready;if(ready)return;ready=TRUE;I64 i,k,x,y,rr,slot; CDC *dc;
  for (i=0;i<GR_PEN_BRUSHES_NUM;i++) {
    k=i+1;

    rr=k*k;
    for (y=1;y<k;y++)
      for (x=1;x<k;x++)
	if (gxSquare(y*2-k)+gxSquare(x*2-k)<rr) {
	  if (x-1-(i>>1)<circle_lo[i][i-y])
	    circle_lo[i][i-y]=x-1-(i>>1);
	  if (x-1-(i>>1)>circle_hi[i][i-y])
	    circle_hi[i][i-y]=x-1-(i>>1);
	}

    slot=0*GX_PEN_COUNT+i;
    gxBrushes[slot].handle=GX_PEN_BASE+slot;
    dc=gxDCInit(&gxBrushes[slot].dc,i,i,adam_task);
    if(!dc){memoryFault=1;return;}
    putWorld(world.graphics_coords+OFF_gr_pen_brushes+8*i,gxHandle(dc),8);
    dc->color=255;
    rr=k*k;
    for (y=1;y<k;y++)
      for (x=1;x<k;x++)
	if (gxSquare(y*2-k)+gxSquare(x*2-k)<rr)
	  GrPlot0(dc,x-1,y-1);

    slot=1*GX_PEN_COUNT+i;
    gxBrushes[slot].handle=GX_PEN_BASE+slot;
    dc=gxDCInit(&gxBrushes[slot].dc,i,i,adam_task);
    if(!dc){memoryFault=1;return;}
    putWorld(world.graphics_coords+OFF_gr_collision_pen_brushes+8*i,gxHandle(dc),8);
    dc->color=16;//Want color that never occurs.
    rr=k*k;
    for (y=1;y<k;y++)
      for (x=1;x<k;x++)
	if (gxSquare(y*2-k)+gxSquare(x*2-k)<rr)
	  GrPlot0(dc,x-1,y-1);

    slot=2*GX_PEN_COUNT+i;
    gxBrushes[slot].handle=GX_PEN_BASE+slot;
    dc=gxDCInit(&gxBrushes[slot].dc,i,i,adam_task);
    if(!dc){memoryFault=1;return;}
    putWorld(world.graphics_coords+OFF_gr_even_pen_brushes+8*i,gxHandle(dc),8);
    dc->color=255;
    rr=k*k;
    for (y=1;y<k;y++)
      for (x=1;x<k;x++)
	if (!(((x-1)^(y-1))&1) && gxSquare(y*2-k)+gxSquare(x*2-k)<rr)
	  GrPlot0(dc,x-1,y-1);

    slot=3*GX_PEN_COUNT+i;
    gxBrushes[slot].handle=GX_PEN_BASE+slot;
    dc=gxDCInit(&gxBrushes[slot].dc,i,i,adam_task);
    if(!dc){memoryFault=1;return;}
    putWorld(world.graphics_coords+OFF_gr_odd_pen_brushes+8*i,gxHandle(dc),8);
    dc->color=255;
    rr=k*k;
    for (y=1;y<k;y++)
      for (x=1;x<k;x++)
	if (((x-1)^(y-1))&1 && gxSquare(y*2-k)+gxSquare(x*2-k)<rr)
	  GrPlot0(dc,x-1,y-1);
  }

    for(i=0;i<GX_PEN_COUNT;i++)
      for(k=0;k<GX_PEN_COUNT;k++) {
        world.graphics_coords[OFF_gr_circle_lo+i*GX_PEN_COUNT+k]=circle_lo[i][k];
        world.graphics_coords[OFF_gr_circle_hi+i*GX_PEN_COUNT+k]=circle_hi[i][k];
      }
    }

static I64 GrFillCircle(CDC *dc,I64 cx,I64 cy,I64 z,I64 diameter)
{//2D. Clipping but not transformation.
  I64 res=0,i,k,r=diameter>>1,rr;
  gxPens(); if (diameter>=1) {
    if (diameter<GR_PEN_BRUSHES_NUM)
      for (i=0;i<diameter;i++)
	res+=GrHLine(dc,circle_lo[diameter][i]+cx,
	      circle_hi[diameter][i]+cx,cy+i-r,z,z);
    else {
      k=diameter+1;
      rr=gxSquare((k+1)>>1);
      for (i=0;i<=r;i++)
	res+=GrHLine(dc,-__builtin_sqrt(rr-gxSquare(r-i))+cx,
	      __builtin_sqrt(rr-gxSquare(r-i))+cx,cy+i-r,z,z);
      for (;i<k;i++)
	res+=GrHLine(dc,-__builtin_sqrt(rr-gxSquare(i-r))+cx,
	      __builtin_sqrt(rr-gxSquare(i-r))+cx,cy+i-r,z,z);
    }
  }
  return res;
}
static I64 GrFillSemiCircle(CDC *dc,I64 cx,I64 cy,I64 z,I64 diameter,I64 n)
{//2D. Clipping but not transformation.
  I64 res=0,i,k,r=diameter>>1,rr;
  gxPens(); if (diameter>=1)
    switch (n) {
      case 0:
	if (diameter<GR_PEN_BRUSHES_NUM)
	  for (i=0;i<r;i++)
	    res+=GrHLine(dc,circle_lo[diameter][i]+cx,
		  circle_hi[diameter][i]+cx,cy+i-r,z,z);
	else {
	  k=diameter+1;
	  rr=gxSquare((k+1)>>1);
	  for (i=0;i<r;i++)
	    res+=GrHLine(dc,-__builtin_sqrt(rr-gxSquare(r-i))+cx,
		  __builtin_sqrt(rr-gxSquare(r-i))+cx,cy+i-r,z,z);
	}
	break;
      case 1:
	if (diameter<GR_PEN_BRUSHES_NUM)
	  for (i=r+1;i<diameter;i++)
	    res+=GrHLine(dc,circle_lo[diameter][i]+cx,
		  circle_hi[diameter][i]+cx,cy+i-r,z,z);
	else {
	  k=diameter+1;
	  rr=gxSquare((k+1)>>1);
	  for (i=r+1;i<k;i++)
	    res+=GrHLine(dc,-__builtin_sqrt(rr-gxSquare(i-r))+cx,
		  __builtin_sqrt(rr-gxSquare(i-r))+cx,cy+i-r,z,z);
	}
	break;
      case 2:
	if (diameter<GR_PEN_BRUSHES_NUM)
	  for (i=0;i<r;i++)
	    res+=GrVLine(dc,cx+i-r,circle_lo[diameter][i]+cy,
		  circle_hi[diameter][i]+cy,z,z);
	else {
	  k=diameter+1;
	  rr=gxSquare((k+1)>>1);
	  for (i=0;i<r;i++)
	    res+=GrVLine(dc,cx+i-r,-__builtin_sqrt(rr-gxSquare(r-i))+cy,
		  __builtin_sqrt(rr-gxSquare(r-i))+cy,z,z);
	}
	break;
      case 3:
	if (diameter<GR_PEN_BRUSHES_NUM)
	  for (i=r+1;i<diameter;i++)
	    res+=GrVLine(dc,cx+i-r,circle_lo[diameter][i]+cy,
		  circle_hi[diameter][i]+cy,z,z);
	else {
	  k=diameter+1;
	  rr=gxSquare((k+1)>>1);
	  for (i=r+1;i<k;i++)
	    res+=GrVLine(dc,cx+i-r,-__builtin_sqrt(rr-gxSquare(i-r))+cy,
		  __builtin_sqrt(rr-gxSquare(i-r))+cy,z,z);
	}
	break;
      case 4:
	if (diameter<GR_PEN_BRUSHES_NUM)
	  for (i=0;i<r;i++)
	    res+=GrHLine(dc,circle_lo[diameter][i]+cx,
		  circle_hi[diameter][i]+cx,cy+i-r,z,z);
	else {
	  k=diameter+1;
	  rr=gxSquare((k+1)>>1);
	  for (i=0;i<r;i++)
	    res+=GrHLine(dc,-__builtin_sqrt(rr-gxSquare(r-i))+cx,
		  __builtin_sqrt(rr-gxSquare(r-i))+cx,cy+i-r,z,z);
	}
	break;
      case 5:
	if (diameter<GR_PEN_BRUSHES_NUM)
	  for (i=r+1;i<diameter;i++)
	    res+=GrHLine(dc,circle_lo[diameter][i]+cx,
		  circle_hi[diameter][i]+cx,cy+i-r,z,z);
	else {
	  k=diameter+1;
	  rr=gxSquare((k+1)>>1);
	  for (i=r+1;i<k;i++)
	    res+=GrHLine(dc,-__builtin_sqrt(rr-gxSquare(i-r))+cx,
		  __builtin_sqrt(rr-gxSquare(i-r))+cx,cy+i-r,z,z);
	}
	break;
      case 6:
	if (diameter<GR_PEN_BRUSHES_NUM)
	  for (i=0;i<r;i++)
	    res+=GrVLine(dc,cx+i-r,circle_lo[diameter][i]+cy,
		  circle_hi[diameter][i]+cy,z,z);
	else {
	  k=diameter+1;
	  rr=gxSquare((k+1)>>1);
	  for (i=0;i<r;i++)
	    res+=GrVLine(dc,cx+i-r,-__builtin_sqrt(rr-gxSquare(r-i))+cy,
		  __builtin_sqrt(rr-gxSquare(r-i))+cy,z,z);
	}
	break;
      case 7:
	if (diameter<GR_PEN_BRUSHES_NUM)
	  for (i=r+1;i<diameter;i++)
	    res+=GrVLine(dc,cx+i-r,circle_lo[diameter][i]+cy,
		  circle_hi[diameter][i]+cy,z,z);
	else {
	  k=diameter+1;
	  rr=gxSquare((k+1)>>1);
	  for (i=r+1;i<k;i++)
	    res+=GrVLine(dc,cx+i-r,-__builtin_sqrt(rr-gxSquare(i-r))+cy,
		  __builtin_sqrt(rr-gxSquare(i-r))+cy,z,z);
	}
	break;
    }
  return res;
}
static Bool Ellipse(U8 *aux_data,I64 cx,I64 cy,I64 cz,
	I64 x_radius,I64 y_radius,Bool (*fp_plot)(U8 *aux,I64 x,I64 y,I64 z),
	F64 rot_angle,I64 step,F64 start_radians,F64 len_radians)
{//Step through ellipse arc calling callback.
  I64 i,j,len,
	x,y,_x=0,_y=0,x1,y1,x2,y2, s1,s2,c, s12,s22,c2;
  F64 t;
  Bool first=TRUE;
  if (x_radius<=0 || y_radius<=0 || !step)
    return TRUE;
  if (x_radius>=y_radius) {
    t=1.0/x_radius;
    len=Ceil(len_radians*x_radius);
  } else {
    t=1.0/y_radius;
    len=Ceil(len_radians*y_radius);
  }

  c=(1<<GR_SCALE1_BITS)*Cos(t);
  if (step<0) {
    step=-step;
    s2=(1<<GR_SCALE1_BITS)*Sin(t);
    s1=-s2;
  } else {
    s1=(1<<GR_SCALE1_BITS)*Sin(t);
    s2=-s1;
  }

  c2=(1<<GR_SCALE1_BITS)*Cos(rot_angle);
  s12=(1<<GR_SCALE1_BITS)*Sin(rot_angle);
  s22=-s12;

  if (start_radians) {
    x=x_radius*Cos(start_radians);
    y=-x_radius*Sin(start_radians);
  } else {
    x=x_radius;
    y=0;
  }
  x*=(1<<GR_SCALE2_BITS);
  y*=(1<<GR_SCALE2_BITS);
  x2=x;
  y2=y;

  y1=y2*y_radius/x_radius;
  x=(c2*x2+s12*y1)>>GR_SCALE1_BITS;
  y=(s22*x2+c2*y1)>>GR_SCALE1_BITS;

  for (i=0;i<=len;i+=step) {
    if ((x>>GR_SCALE2_BITS!=_x || y>>GR_SCALE2_BITS!=_y || first) &&
	  !(*fp_plot)(aux_data,cx+(x>>GR_SCALE2_BITS),cy+(y>>GR_SCALE2_BITS),cz))
      return FALSE;

    _x=x>>GR_SCALE2_BITS; _y=y>>GR_SCALE2_BITS; first=FALSE;
    for (j=0;j<step;j++) {
      x1=(c*x2+s1*y2)>>GR_SCALE1_BITS;
      y1=(s2*x2+c*y2)>>GR_SCALE1_BITS;
      x2=x1;
      y2=y1;
      y1=y1*y_radius/x_radius;
      x=(c2*x1+s12*y1)>>GR_SCALE1_BITS;
      y=(s22*x1+c2*y1)>>GR_SCALE1_BITS;
    }
  }
  return TRUE;
}
static Bool GrEllipse(CDC *dc,
		I64 cx,I64 cy,
		I64 x_radius,I64 y_radius,
		F64 rot_angle,I64 step,F64 start_radians,F64 len_radians)
{//2D. Clipping but not transformation.
  Bool res;
  I32 *db=dc->depth_buf;
  dc->depth_buf=NULL;
  res=Ellipse((U8*)dc,cx,cy,0,x_radius,y_radius,&GrLinePlot,
	rot_angle,step,start_radians,len_radians);
  dc->depth_buf=db;
  return res;
}
static Bool RegPoly(U8 *aux_data,I64 cx,I64 cy,I64 cz,
	I64 x_radius,I64 y_radius,I64 sides,
	Bool (*fp_plot)(U8 *aux,I64 x,I64 y,I64 z),
	F64 rot_angle,I64 step,F64 start_radians,F64 len_radians)
{//Step through regular polygon calling callback.
  I64 i,n,x,y,x1,y1,x2,y2,
	xx1,yy1,xx2,yy2,
	s1,s2,c, s12,s22,c2;
  F64 angle_step;

  if (sides<=0 || x_radius<=0 || y_radius<=0)
    return TRUE;

  angle_step=2*3.141592653589793/sides;
  n=len_radians*sides/(2*3.141592653589793);

  s1=(1<<GR_SCALE1_BITS)*Sin(angle_step);
  s2=-s1;
  c=(1<<GR_SCALE1_BITS)*Cos(angle_step);

  s12=(1<<GR_SCALE1_BITS)*Sin(rot_angle);
  s22=-s12;
  c2=(1<<GR_SCALE1_BITS)*Cos(rot_angle);

  if (start_radians) {
    x=x_radius*Cos(start_radians);
    y=-x_radius*Sin(start_radians);
  } else {
    x=x_radius;
    y=0;
  }
  x*=(1<<GR_SCALE2_BITS);
  y*=(1<<GR_SCALE2_BITS);
  x2=x;
  y2=y;

  y1=y2*y_radius/x_radius;
  x=(c2*x2+s12*y1)>>GR_SCALE1_BITS;
  y=(s22*x2+c2*y1)>>GR_SCALE1_BITS;

  xx1=cx+(x>>GR_SCALE2_BITS);
  yy1=cy+(y>>GR_SCALE2_BITS);
  for (i=0;i<n;i++) {
    x1=(c*x2+s1*y2)>>GR_SCALE1_BITS;
    y1=(s2*x2+c*y2)>>GR_SCALE1_BITS;
    x2=x1;
    y2=y1;
    y1=y1*y_radius/x_radius;
    x=(c2*x1+s12*y1)>>GR_SCALE1_BITS;
    y=(s22*x1+c2*y1)>>GR_SCALE1_BITS;
    xx2=cx+(x>>GR_SCALE2_BITS);
    yy2=cy+(y>>GR_SCALE2_BITS);
    if (!Line(aux_data,xx1,yy1,cz,xx2,yy2,cz,fp_plot,step,0))
      return FALSE;
    xx1=xx2; yy1=yy2;
  }
  return TRUE;
}
static Bool GrRegPoly(CDC *dc,
		I64 cx,I64 cy,
		I64 x_radius,I64 y_radius,I64 sides,
		F64 rot_angle,I64 step,F64 start_radians,F64 len_radians)
{//2D. Clipping but no transform or thick.
  Bool res;
  I32 *db=dc->depth_buf;
  dc->depth_buf=NULL;
  res=RegPoly((U8*)dc,cx,cy,0,x_radius,y_radius,sides,
	&GrLinePlot,rot_angle,step,start_radians,len_radians);
  dc->depth_buf=db;
  return res;
}
static F64 gxD3I32Dist(GXPoint *p1,GXPoint *p2)
{//Distance
  return __builtin_sqrt(gxSquare(p1->x-p2->x)+gxSquare(p1->y-p2->y)+gxSquare(p1->z-p2->z));
}
static Bool Bezier2(U8 *aux_data,GXPoint *ctrl,
	Bool (*fp_plot)(U8 *aux,I64 x,I64 y,I64 z),Bool first)
{//Go in 2nd order bezier calling callback.
  I64 x,y,z,xx,yy,zz,dx,dy,dz,d_max;
  F64 x0=ctrl[0].x,y0=ctrl[0].y,z0=ctrl[0].z,
	x1=ctrl[1].x-x0,y1=ctrl[1].y-y0,z1=ctrl[1].z-z0,
	x2=ctrl[2].x-x0,y2=ctrl[2].y-y0,z2=ctrl[2].z-z0,
	t,d=gxD3I32Dist(&ctrl[0],&ctrl[1])+
	gxD3I32Dist(&ctrl[1],&ctrl[2])+
	gxD3I32Dist(&ctrl[2],&ctrl[0]),
	s=0.5/d,t1,t2;
  xx=x0; yy=y0; zz=z0;
  if (first && !(*fp_plot)(aux_data,xx,yy,zz))
    return FALSE;
  for (t=0.0;t<=1.0;t+=s) {
    t1=t*(1.0-t);
    t2=t*t;
    x=x0+x1*t1+x2*t2;
    y=y0+y1*t1+y2*t2;
    z=z0+z1*t1+z2*t2;
    dx=AbsI64(x-xx);
    dy=AbsI64(y-yy);
    dz=AbsI64(z-zz);
    if (dx>dy)
      d_max=dx;
    else
      d_max=dy;
    if (dz>d_max)
      d_max=dz;
    if (!d_max)
      s*=1.1;
    else {
      s*=0.9;
      if (!(*fp_plot)(aux_data,x,y,z))
	return FALSE;
      xx=x;yy=y;zz=z;
    }
  }
  x=ctrl[2].x; y=ctrl[2].y; z=ctrl[2].z;
  if ((xx!=x || yy!=y || zz!=z) &&
	!(*fp_plot)(aux_data,x,y,z))
    return FALSE;
  return TRUE;
}
static Bool Bezier3(U8 *aux_data,GXPoint *ctrl,
	Bool (*fp_plot)(U8 *aux,I64 x,I64 y,I64 z),Bool first)
{//Go in 3rd order bezier calling callback.
  I64 x,y,z,xx,yy,zz,dx,dy,dz,d_max;
  F64 x0=ctrl[0].x,y0=ctrl[0].y,z0=ctrl[0].z,
	x1=ctrl[1].x-x0,y1=ctrl[1].y-y0,z1=ctrl[1].z-z0,
	x2=ctrl[2].x-x0,y2=ctrl[2].y-y0,z2=ctrl[2].z-z0,
	x3=ctrl[3].x-x0,y3=ctrl[3].y-y0,z3=ctrl[3].z-z0,
	t,d=gxD3I32Dist(&ctrl[0],&ctrl[1])+
	gxD3I32Dist(&ctrl[1],&ctrl[2])+
	gxD3I32Dist(&ctrl[2],&ctrl[3])+
	gxD3I32Dist(&ctrl[3],&ctrl[0]),
	s=0.5/d,nt,t1,t2,t3;
  xx=x0; yy=y0; zz=z0;
  if (first && !(*fp_plot)(aux_data,xx,yy,zz))
    return FALSE;
  for (t=0.0;t<=1.0;t+=s) {
    nt=1.0-t;
    t1=t*nt*nt;
    t2=t*t*nt;
    t3=t*t*t;
    x=x0+x1*t1+x2*t2+x3*t3;
    y=y0+y1*t1+y2*t2+y3*t3;
    z=z0+z1*t1+z2*t2+z3*t3;
    dx=AbsI64(x-xx);
    dy=AbsI64(y-yy);
    dz=AbsI64(z-zz);
    if (dx>dy)
      d_max=dx;
    else
      d_max=dy;
    if (dz>d_max)
      d_max=dz;
    if (!d_max)
      s*=1.1;
    else {
      s*=0.9;
      if (!(*fp_plot)(aux_data,x,y,z))
	return FALSE;
      xx=x;yy=y;zz=z;
    }
  }
  x=ctrl[3].x; y=ctrl[3].y; z=ctrl[3].z;
  if ((xx!=x || yy!=y || zz!=z) &&
	!(*fp_plot)(aux_data,x,y,z))
    return FALSE;
  return TRUE;
}
static Bool BSpline2(U8 *aux_data,GXPoint *ctrl,I64 cnt,
	Bool (*fp_plot)(U8 *aux,I64 x,I64 y,I64 z),Bool closed)
{//Go in 2nd order spline calling callback.
  I64 i,j;
  GXPoint *c;
  Bool first;
  if (cnt<3) return FALSE;
  first=TRUE;
  if (closed) {
    cnt++;
    c=curveWork;
    j=1;
    for (i=0;i<cnt-2;i++) {
      c[j].x=((I64)ctrl[i].x+ctrl[i+1].x)/2.0;
      c[j].y=((I64)ctrl[i].y+ctrl[i+1].y)/2.0;
      c[j].z=((I64)ctrl[i].z+ctrl[i+1].z)/2.0;
      j+=2;
    }
    c[j].x=((I64)ctrl[0].x+ctrl[cnt-2].x)/2.0;
    c[j].y=((I64)ctrl[0].y+ctrl[cnt-2].y)/2.0;
    c[j].z=((I64)ctrl[0].z+ctrl[cnt-2].z)/2.0;

    c[0].x=((I64)c[1].x+c[j].x)/2.0;
    c[0].y=((I64)c[1].y+c[j].y)/2.0;
    c[0].z=((I64)c[1].z+c[j].z)/2.0;
    j=2;
    for (i=0;i<cnt-2;i++) {
      c[j].x=((I64)c[j-1].x+c[j+1].x)/2.0;
      c[j].y=((I64)c[j-1].y+c[j+1].y)/2.0;
      c[j].z=((I64)c[j-1].z+c[j+1].z)/2.0;
      j+=2;
    }
    c[j].x=c[0].x;
    c[j].y=c[0].y;
    c[j].z=c[0].z;
  } else {
    c=curveWork;
    c[0].x=ctrl[0].x;
    c[0].y=ctrl[0].y;
    c[0].z=ctrl[0].z;
    c[cnt*2-2].x=ctrl[cnt-1].x;
    c[cnt*2-2].y=ctrl[cnt-1].y;
    c[cnt*2-2].z=ctrl[cnt-1].z;
    j=1;
    for (i=0;i<cnt-1;i++) {
      c[j].x=((I64)ctrl[i].x+ctrl[i+1].x)/2.0;
      c[j].y=((I64)ctrl[i].y+ctrl[i+1].y)/2.0;
      c[j].z=((I64)ctrl[i].z+ctrl[i+1].z)/2.0;
      j+=2;
    }
    j=2;
    for (i=0;i<cnt-2;i++) {
      c[j].x=((I64)c[j-1].x+c[j+1].x)/2.0;
      c[j].y=((I64)c[j-1].y+c[j+1].y)/2.0;
      c[j].z=((I64)c[j-1].z+c[j+1].z)/2.0;
      j+=2;
    }
  }
  for (i=0;i<cnt*2-2;i+=2) {
    if (!Bezier2(aux_data,&c[i],fp_plot,first))
      return FALSE;
    first=FALSE;
  }
  
  return TRUE;
}
static Bool BSpline3(U8 *aux_data,GXPoint *ctrl,I64 cnt,
	Bool (*fp_plot)(U8 *aux,I64 x,I64 y,I64 z),Bool closed)
{//Go in 3rd order spline calling callback.
  I64 i,j;
  F64 x,y,z;
  GXPoint *c;
  Bool first;
  if (cnt<3) return FALSE;
  first=TRUE;
  if (closed) {
    cnt++;
    c=curveWork;
    j=1;
    for (i=0;i<cnt-2;i++) {
      x=ctrl[i].x;
      y=ctrl[i].y;
      z=ctrl[i].z;
      c[j].x=(ctrl[i+1].x-x)/3.0+x;
      c[j].y=(ctrl[i+1].y-y)/3.0+y;
      c[j].z=(ctrl[i+1].z-z)/3.0+z;
      j++;
      c[j].x=2.0*(ctrl[i+1].x-x)/3.0+x;
      c[j].y=2.0*(ctrl[i+1].y-y)/3.0+y;
      c[j].z=2.0*(ctrl[i+1].z-z)/3.0+z;
      j+=2;
    }
    x=ctrl[cnt-2].x;
    y=ctrl[cnt-2].y;
    z=ctrl[cnt-2].z;
    c[j].x=(ctrl[0].x-x)/3.0+x;
    c[j].y=(ctrl[0].y-y)/3.0+y;
    c[j].z=(ctrl[0].z-z)/3.0+z;
    j++;
    c[j].x=2.0*(ctrl[0].x-x)/3.0+x;
    c[j].y=2.0*(ctrl[0].y-y)/3.0+y;
    c[j].z=2.0*(ctrl[0].z-z)/3.0+z;

    c[0].x=((I64)c[1].x+c[j].x)/2.0;
    c[0].y=((I64)c[1].y+c[j].y)/2.0;
    c[0].z=((I64)c[1].z+c[j].z)/2.0;

    j=3;
    for (i=0;i<cnt-2;i++) {
      c[j].x=((I64)c[j-1].x+c[j+1].x)/2.0;
      c[j].y=((I64)c[j-1].y+c[j+1].y)/2.0;
      c[j].z=((I64)c[j-1].z+c[j+1].z)/2.0;
      j+=3;
    }
    c[j].x=c[0].x;
    c[j].y=c[0].y;
    c[j].z=c[0].z;
  } else {
    c=curveWork;
    c[0].x=ctrl[0].x;
    c[0].y=ctrl[0].y;
    c[0].z=ctrl[0].z;
    c[cnt*3-3].x=ctrl[cnt-1].x;
    c[cnt*3-3].y=ctrl[cnt-1].y;
    c[cnt*3-3].z=ctrl[cnt-1].z;
    j=1;
    for (i=0;i<cnt-1;i++) {
      x=ctrl[i].x;
      y=ctrl[i].y;
      z=ctrl[i].z;
      c[j].x=(ctrl[i+1].x-x)/3.0+x;
      c[j].y=(ctrl[i+1].y-y)/3.0+y;
      c[j].z=(ctrl[i+1].z-z)/3.0+z;
      j++;
      c[j].x=2.0*(ctrl[i+1].x-x)/3.0+x;
      c[j].y=2.0*(ctrl[i+1].y-y)/3.0+y;
      c[j].z=2.0*(ctrl[i+1].z-z)/3.0+z;
      j+=2;
    }
    j=3;
    for (i=0;i<cnt-2;i++) {
      c[j].x=((I64)c[j-1].x+c[j+1].x)/2.0;
      c[j].y=((I64)c[j-1].y+c[j+1].y)/2.0;
      c[j].z=((I64)c[j-1].z+c[j+1].z)/2.0;
      j+=3;
    }
  }
  for (i=0;i<cnt*3-3;i+=3) {
    if (!Bezier3(aux_data,&c[i],fp_plot,first))
      return FALSE;
    first=FALSE;
  }
  
  return TRUE;
}
static Bool Gr2Bezier(CDC *dc,GXPoint *ctrl)
{//2nd order. Clipping but no transform or thick.
  return Bezier2((U8*)dc,ctrl,&gxLinePlot,TRUE);
}
static Bool Gr3Bezier(CDC *dc,GXPoint *ctrl)
{//3rd order. Clipping but no transform or thick.
  return Bezier3((U8*)dc,ctrl,&gxLinePlot,TRUE);
}
static Bool Gr2BSpline(CDC *dc,GXPoint *ctrl,I64 cnt,Bool closed)
{//2nd order. Clipping but no transform or thick.
  return BSpline2((U8*)dc,ctrl,cnt,&gxLinePlot,closed);
}
static Bool Gr3BSpline(CDC *dc,GXPoint *ctrl,I64 cnt,Bool closed)
{//3rd order. Clipping but no transform or thick.
  return BSpline3((U8*)dc,ctrl,cnt,&gxLinePlot,closed);
}
static I64 GrBlot(CDC *dc,I64 x,I64 y,CDC *img)
{I64 i,j,k,w1,h1,w2,h2;
  gxWindowPan(dc,&x,&y);
  if(dc==&gxMeasure.dc && gxRecord(dc,x,y,img->width,img->height))return 1;
  if (x<0)
    w1=-x;
  else
    w1=0;
  if (y<0)
    h1=-y;
  else
    h1=0;
  w2=img->width;
  h2=img->height;
  if(dc->flags & DCF_LOCATE_NEAREST)gxLocate(dc,x+(w2>>1),y+(h2>>1));
  if (x+w2>dc->width)
    w2=dc->width-x;
  if (y+h2>dc->height)
    h2=dc->height-y;
  if(w1>=w2 || h1>=h2)return 0;
  gxRecord(dc,x+w1,y+h1,w2-w1,h2-h1);
  if(dc->flags & DCF_DONT_DRAW)return 1;
  if(((gxMeta(dc)->ink>>8)&255)==ROPB_COLLISION){I64 k1,color,c;
	color =(U8)gxMeta(dc)->bkcolor;
	k=h1*img->width_internal;
	k1=(h1+y)*dc->width_internal+x;
	for (j=h2-h1;j;j--) {
	  for (i=w1;i<w2;i++) {
	    c=dc->body[k1+i];
	    if (c!=255&&c!=color&&img->body[k+i]!=255)
	      gxMeta(dc)->collision_cnt++;
	  }
	  k+=img->width_internal;
	  k1+=dc->width_internal;
	}
	return 1;
}

  GXDevice *m=gxMeta(dc);
  U32 ink=m->ink;
  U8 op=ink>>8;
  int old_color=dc->color,c;
  if(img->flags & GX_DCF_NO_TRANSPARENTS) {
    for (j=h1;j<h2;j++) {
      U8 *src=img->body+j*img->width_internal;
      U8 *dst=dc->body+(y+j)*dc->width_internal+x+w1;
      for (i=w1;i<w2;i++,dst++) {
        U8 value=src[i];
        if(op==ROPB_MONO)value&=(U8)ink;
        if(op==ROPB_XOR)value^=*dst;
        *dst=value;
      }
    }
    return 1;
  }
  I32 *db=dc->depth_buf;
  dc->depth_buf=NULL;
  m->ink &= ~GX_ROPF_DITHER;
  k=h1*img->width_internal;
  if (op==ROPB_MONO) {
    for (j=h1;j<h2;j++) {
	      for (i=w1;i<w2;i++)
		if (img->body[k+i])
		  GrPlot0(dc,x+i,y+j);
	      k+=img->width_internal;
	    }
  } else {
    for (j=h1;j<h2;j++) {
	      for (i=w1;i<w2;i++) {
		c=img->body[k+i];
		if (c!=0xff) {
		  dc->color=c;
		  GrPlot0(dc,x+i,y+j);
		}
	      }
	      k+=img->width_internal;
	    }  }
  m->ink=ink;dc->depth_buf=db;dc->color=old_color;
 return 1;}
static I64 GrPutChar(CDC *dc,I64 x,I64 y,U8 ch)
{I64 i,j,k,w1,h1,w2,h2;
  if(dc==&gxMeasure.dc && gxRecord(dc,x,y,FONT_WIDTH,FONT_HEIGHT))return 1;
  if (x<0)
    w1=-x;
  else
    w1=0;
  if (y<0)
    h1=-y;
  else
    h1=0;
  w2=FONT_WIDTH;
  h2=FONT_HEIGHT;

  if(dc->flags & DCF_LOCATE_NEAREST)gxLocate(dc,x+(w2>>1),y+(h2>>1));
  if (x+w2>dc->width)
    w2=dc->width-x;
  if (y+h2>dc->height)
    h2=dc->height-y;
  if(w1>=w2 || h1>=h2)return 0;
  gxRecord(dc,x+w1,y+h1,w2-w1,h2-h1);
  if(dc->flags & DCF_DONT_DRAW)return 1;
  U64 glyph=screenGlyph(ch);
  U8 op=gxMeta(dc)->ink>>8;
  for(j=h1;j<h2;j++)for(i=w1;i<w2;i++)if((glyph>>(j*8+i))&1){
    U8 *dst=dc->body+(y+j)*dc->width_internal+x+i;
    if(op==ROPB_COLLISION)gxWritePixel(dc,dst,x+i,y+j);
    else if(op==ROPB_XOR){
      if((U8)gxMeta(dc)->ink)*dst^=255;
    }else *dst=dc->color;
  }
 return 1;}
static I64 GrPutS(CDC *dc,I64 x,I64 y,U8 *_s)
{//Use $LK,"GrPrint",A="MN:GrPrint"$()
  I64 x0,sx=0,sy=0,res;
  if (!_s) return 0;
  x0=x;
  res=0;
  while (*_s) {
    if (*_s=='\n') {
      x=x0;
      y+=FONT_HEIGHT;
      _s++;
    } else if (*_s=='\t') {
      x=x0+CeilU64(x-x0+FONT_WIDTH,8*FONT_WIDTH);
      _s++;
    } else if (gxShift(_s,'Y')) {
      if (_s[4]=='-') {
	_s++;
	sy='0'-_s[4];
      } else
	sy=_s[4]-'0';
      _s+=6;
    } else if (gxShift(_s,'X')) {
      if (_s[4]=='-') {
	_s++;
	sx='0'-_s[4];
      } else
	sx=_s[4]-'0';
      _s+=6;
    } else {
      res+=GrPutChar(dc,x+sx,y+sy,*_s);
      x+=FONT_WIDTH;
      _s++;
    }
  }
  return res;
}
static I64 GrVPutS(CDC *dc,I64 x,I64 y,U8 *_s)
{//Vertical Text.  Use $LK,"GrVPrint",A="MN:GrVPrint"$()
  I64 y0,sx=0,sy=0,res;
  U8 buf[2];
  if (!_s) return 0;
  y0=y;
  res=0;
  buf[1]=0;
  while (*_s) {
    if (*_s=='\n') {
      y=y0;
      x+=FONT_WIDTH;
      _s++;
    } else if (*_s=='\t') {
      y=y0+CeilU64(y-y0+FONT_HEIGHT,8*FONT_HEIGHT);
      _s++;
    } else if (gxShift(_s,'Y')) {
      if (_s[4]=='-') {
	_s++;
	sx='0'-_s[4];
      } else
	sx=_s[4]-'0';
      _s+=6;
    } else if (gxShift(_s,'X')) {
      if (_s[4]=='-') {
	_s++;
	sy='0'-_s[4];
      } else
	sy=_s[4]-'0';
      _s+=6;
    } else {
      *buf=*_s++;
      res+=GrPutS(dc,x,y,buf);
      y+=FONT_HEIGHT;
    }
  }
  return res;
}
static Bool GrPlot1(CDC *dc,I64 x,I64 y)
{//Clipping but No transformation or thick, called with db_z set
    if (0<=x&&x<dc->width && 0<=y&&y<dc->height)
      GrPlot0(dc,x,y);
  return TRUE;
}
static Bool GrTextBox3(CDC *dc,I64 x1,I64 y1,I64 z1,U8 *s,I64 border)
{//3D. Transformation. DCF_SYMMETRY is silly.
  U8 *ptr;
  I64 ch,res,w,w_max,h;
  if (!s) return FALSE;
  ptr=s;
  w=0;	w_max=0; h=FONT_HEIGHT;

  if (!gxTextAnchor(dc,&x1,&y1,&z1))return FALSE;
  while (ch=*ptr++) {
    if (ch=='\t')
      w=CeilU64(w+FONT_WIDTH,FONT_WIDTH*8);
    else if (ch=='\n') {
      if (w>w_max) w_max=w;
      w=0;
      h+=FONT_HEIGHT;
    } else
      w+=FONT_WIDTH;
  }
  if (w>w_max) w_max=w;
  res=GrPutS(dc,x1,y1,s);
  res|=GrLine(dc,x1-border	   ,y1-border  ,x1+w_max+border,y1-border,1,0);
  res|=GrLine(dc,x1-border	   ,y1+h+border,x1+w_max+border,y1+h+border,1,0);
  res|=GrLine(dc,x1-border	   ,y1-border  ,x1-border,y1+h+border,1,0);
  res|=GrLine(dc,x1+w_max+border,y1-border  ,x1+w_max+border,y1+h+border,1,0);
  return !!(res);
}
static Bool GrTextDiamond3(CDC *dc,
	I64 x1,I64 y1,I64 z1,U8 *_s,I64 border)
{//3D. Transformation. DCF_SYMMETRY is silly.
  Bool first=TRUE;
  U8 ch,*ptr,*ptr_end,*st,*s;
  I64 res=0,y,dx,dy,dx_old,dy_old,w,h=FONT_HEIGHT;
  F64 m;
  if (!_s) return FALSE;
  if (!gxTextAnchor(dc,&x1,&y1,&z1))return FALSE;

  ptr=s=StrNew(_s,NULL);if(!s)return FALSE;
  while (ch=*ptr) {
    if (ch=='\r'||ch=='\t')
      *ptr=32;
    if (ch=='\n') {
      *ptr=0;
      h+=FONT_HEIGHT;
    }
    ptr++;
  }
  ptr_end=ptr+1;

  y=y1-(h>>1);
  dx=FONT_WIDTH +border;      //Minimum
  dy=FONT_HEIGHT+border+(h>>1); //Minimum
  ptr=s;
  while (ptr!=ptr_end) {
    st=ptr;
    while (*ptr++);
    gxTrim(st);

    w=(StrLen(st)*FONT_WIDTH)>>1;
    if (first) {
      res|=GrPutS(dc,x1-w,y,st);
      first=FALSE;
    } else
      res|=GrPutS(dc,x1-w,y,st);
    if (w) {
      w+=border;
      do {
	dx_old=dx; dy_old=dy;
	m=ToF64(dx)/dy;
	if (m<1/2.75) {
	  dy=gxMax(dy,Ceil(2.75*dx));
	  m=1/2.75;
	} else if (m>2.75) {
	  dy=gxMax(dy,Ceil(dx/2.75));
	  m=2.75;
	}
	dx=gxMax(dx,w+Ceil(m*AbsI64(y-y1)));
	dx=gxMax(dx,w+Ceil(m*AbsI64(y+FONT_HEIGHT-y1)));
      } while (dx!=dx_old || dy!=dy_old);
    }
    y+=FONT_HEIGHT;
  }
  Free(s);

  res|=GrLine(dc,x1,y1-dy,x1+dx,y1,1,0);
  res|=GrLine(dc,x1+dx,y1,x1,y1+dy,1,0);
  res|=GrLine(dc,x1,y1+dy,x1-dx,y1,1,0);
  res|=GrLine(dc,x1-dx,y1,x1,y1-dy,1,0);
  return !!(res);
}
static I64 gr_x_offsets[8]={-1, 0, 1,-1,1,-1,0,1},
	   gr_y_offsets[8]={-1,-1,-1, 0,0, 1,1,1};
static U0 DCBlotColor8(CDC *dc,CDC *img)
{
  U8  *src=img->body,*b0=dc->body;
  I64 j,k,d0=img->width_internal*img->height;
  for (k=0;k<d0;k++) {
    j=*src++;
    if (j!=255)
      *b0++=j&15;
    else
      b0++;
  }
}
