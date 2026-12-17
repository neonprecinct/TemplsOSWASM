static I64 GrPeek0(CDC *dc,I64 x,I64 y)
{//2D. No clipping or transformation.
  return dc->body[dc->width_internal*y+x];
}
static Bool GrPlot0(CDC *dc,I64 x,I64 y)
{//2D. No clipping or transformation or thick.
  I32 *db;
  I64 d,dist;


  if (dc->flags & DCF_LOCATE_NEAREST) {
    dist=DistSqrI64(x,y,gxMeta(dc)->cur_x,gxMeta(dc)->cur_y);
    if (dist<=gxMeta(dc)->nearest_dist)
      gxMeta(dc)->nearest_dist=dist;
  }
  if (dc->flags & DCF_RECORD_EXTENTS) {
    if (x<gxMeta(dc)->min_x) gxMeta(dc)->min_x=x;
    if (x>gxMeta(dc)->max_x) gxMeta(dc)->max_x=x;
    if (y<gxMeta(dc)->min_y) gxMeta(dc)->min_y=y;
    if (y>gxMeta(dc)->max_y) gxMeta(dc)->max_y=y;
  }
  if (dc->flags & DCF_DONT_DRAW)
    return TRUE;
  d=dc->width_internal*y+x;
  if (db=dc->depth_buf) {
    db+=d;
    if (0<=gxMeta(dc)->db_z && gxMeta(dc)->db_z<=*db)
      *db=gxMeta(dc)->db_z;
    else
      return TRUE;
  }
  gxWritePixel(dc,dc->body+d,x,y);
  return TRUE;
}
static Bool GrLinePlot0(U8 *data,I64 x,I64 y,I64 z)
{//This is a callback.
  CDC *dc=(CDC*)data;
  if((U64)x<dc->width && (U64)y<dc->height){
    gxMeta(dc)->db_z=z;
    GrPlot0(dc,x,y);
  }
  return TRUE;
}
static I64 GrRayLenMinus(CDC *dc,I64 x,I64 y)
{
//Returns cnt of pixs changed
  I64 res=0,c,x3,y3,d;
  U8 *dst,*dst2;
  Bool not_color=!!(dc->flags&DCF_FILL_NOT_COLOR);
  x3=x;
  y3=y;
  if (x3<0 || y3<0)
    goto gr_done;
  if (x3>=dc->width || y3>=dc->height)
    goto gr_done;

  d=y3*dc->width_internal;
  dst2=dc->body+d;
  while (TRUE) {
    x3=x;
    if ((U64)x3>=dc->width) break;
    dst=dst2+x3;
    if (gxWasFilled(dst-dc->body)) break;
    c=*dst;
    if (not_color) {
      if (c!=dc->color2) {
	res++;
	x--;
      } else
	break;
    } else {
      if (c==dc->color2) {
	res++;
	x--;
      } else
	break;
    }
  }
  return res;
gr_done:
  return 0;
}
static I64 GrRayLen(CDC *dc,I64 *x1,I64 y,I64 z,I32 *db)
{
//Returns cnt of pixs changed
  I64 res=0,d,x=*x1,x2,x3,y3,dist;
  Bool plot,
	not_color=!!(dc->flags&DCF_FILL_NOT_COLOR);
  U8 *dst,*dst2;
  U8 c;
  I32 *db2;
  x2=x;
  x3=x;
  y3=y;
  if (x3<0 || y3<0)
    goto gr_done;
  if (x3>=dc->width || y3>=dc->height)
    goto gr_done;

  d=dc->width_internal*y3;
  if (db) db+=d;

  dst2=dc->body+d;
  while (TRUE) {
    x3=x;
    if ((U64)x3>=dc->width) break;
    dst=dst2+x3;
    if (gxWasFilled(dst-dc->body)) break;

    c=*dst;
    if (db) {
      db2=db+x3;
      if (0<=z && z<=*db2) {
	*db2=z;
	plot=TRUE;
      } else
	plot=FALSE;
    } else
      plot=TRUE;

    if ((not_color && c!=dc->color2 ||
	  !not_color && c==dc->color2) && plot) {
      if (dc->flags & DCF_LOCATE_NEAREST) {
	dist=DistSqrI64(x3,y3,gxMeta(dc)->cur_x,gxMeta(dc)->cur_y);
	if (dist<=gxMeta(dc)->nearest_dist)
	  gxMeta(dc)->nearest_dist=dist;
      }
      if (dc->flags & DCF_RECORD_EXTENTS) {
	if (x3<gxMeta(dc)->min_x) gxMeta(dc)->min_x=x3;
	if (x3>gxMeta(dc)->max_x) gxMeta(dc)->max_x=x3;
	if (y3<gxMeta(dc)->min_y) gxMeta(dc)->min_y=y3;
	if (y3>gxMeta(dc)->max_y) gxMeta(dc)->max_y=y3;
      }
      dst=dst2+x3;

      gxMarkFilled(dst-dc->body);
      gxWritePixel(dc,dst,x3,y3);
      res++;
      x++;
    } else
      break;
  }
  *x1=x-1;
  x=x2-1;
  while (TRUE) {
    x3=x;
    if ((U64)x3>=dc->width) break;
    dst=dst2+x3;
    if (gxWasFilled(dst-dc->body)) break;
    c=*dst;
    if (db) {
      db2=db+x3;
      if (0<=z && z<=*db2) {
	*db2=z;
	plot=TRUE;
      } else
	plot=FALSE;
    } else
      plot=TRUE;

    if ((not_color && c!=dc->color2 ||
	  !not_color && c==dc->color2) && plot) {
      if (dc->flags & DCF_LOCATE_NEAREST) {
	dist=DistSqrI64(x3,y3,gxMeta(dc)->cur_x,gxMeta(dc)->cur_y);
	if (dist<=gxMeta(dc)->nearest_dist)
	  gxMeta(dc)->nearest_dist=dist;
      }
      if (dc->flags & DCF_RECORD_EXTENTS) {
	if (x3<gxMeta(dc)->min_x) gxMeta(dc)->min_x=x3;
	if (x3>gxMeta(dc)->max_x) gxMeta(dc)->max_x=x3;
	if (y3<gxMeta(dc)->min_y) gxMeta(dc)->min_y=y3;
	if (y3>gxMeta(dc)->max_y) gxMeta(dc)->max_y=y3;
      }
      dst=dst2+x3;

      gxMarkFilled(dst-dc->body);
      gxWritePixel(dc,dst,x3,y3);
      res++;
      x--;
    } else
      break;
  }
  return res;
gr_done:
  return 0;
}
