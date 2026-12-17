Bool Line(U8 *aux_data,I64 x1,I64 y1,I64 z1,I64 x2,I64 y2,I64 z2,
	Bool (*fp_plot)(U8 *aux,I64 x,I64 y,I64 z),I64 step,I64 start)
{//Step through line segment calling callback.
//Uses $LK,"fixed-point",A="FI:::/Demo/Lectures/FixedPoint.HC"$.
  I64 i,j,d,dx=x2-x1,dy=y2-y1,dz=z2-z1,_x=0,_y=0,_z=0,
	adx=AbsI64(dx),ady=AbsI64(dy),adz=AbsI64(dz);
  Bool first=TRUE;
  if (adx>=ady) {
    if (adx>=adz) {
      if (d=adx) {
	if (dx>=0)
	  dx=0x100000000;
	else
	  dx=-0x100000000;
	dy=(dy*4294967296LL)/d;
	dz=(dz*4294967296LL)/d;
      }
    } else {
      if (d=adz) {
	dx=(dx*4294967296LL)/d;
	dy=(dy*4294967296LL)/d;
	if (dz>=0)
	  dz=0x100000000;
	else
	  dz=-0x100000000;
      }
    }
  } else {
    if (ady>=adz) {
      if (d=ady) {
	dx=(dx*4294967296LL)/d;
	if (dy>=0)
	  dy=0x100000000;
	else
	  dy=-0x100000000;
	dz=(dz*4294967296LL)/d;
      }
    } else {
      if (d=adz) {
	dx=(dx*4294967296LL)/d;
	dy=(dy*4294967296LL)/d;
	if (dz>=0)
	  dz=0x100000000;
	else
	  dz=-0x100000000;
      }
    }
  }
  x1<<=32; y1<<=32; z1<<=32;
  for (j=0;j<start;j++) {
    x1+=dx; y1+=dy; z1+=dz;
  }
  if (step!=1 && step!=0) {
    dx*=step;
    dy*=step;
    dz*=step;
    d/=step;
  }
  for (i=start;i<=d;i++) {
    if ((_x!=(x1>>32) || _y!=(y1>>32) || _z!=(z1>>32) || first) &&
	  !(*fp_plot)(aux_data,(x1>>32),(y1>>32),(z1>>32)))
      return FALSE;
    first=FALSE;
    _x=(x1>>32); _y=(y1>>32); _z=(z1>>32);
    x1+=dx; y1+=dy; z1+=dz;
  }
  if (step==1 && (_x!=x2||_y!=y2||_z!=z2) && !(*fp_plot)(aux_data,x2,y2,z2))
    return FALSE;
  return TRUE;
}Bool GrLine(CDC *dc,I64 x1,I64 y1,I64 x2,I64 y2,
	I64 step,I64 start)
{//2D. Clipping but not transformation.
  Bool res=FALSE;
  I32 *db=dc->depth_buf;
  dc->depth_buf=NULL;
  if (step==1 && !start && !dc->brush && !dc->depth_buf) {
    if (DCClipLine(dc,&x1,&y1,&x2,&y2,0,0))
      res=Line((U8*)dc,x1,y1,0,x2,y2,0,&GrLinePlot0,step,start);
  } else
    res=Line((U8*)dc,x1,y1,0,x2,y2,0,&GrLinePlot,step,start);
  dc->depth_buf=db;
  return res;
}