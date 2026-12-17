I64 GrRect(CDC*dc,I64 x,I64 y,I64 w,I64 h){
  I64 w1,h1,w2,h2;
  if(dc->flags & DCF_LOCATE_NEAREST)gxLocateRect(dc,x,y,w,h);
  if(dc->flags & DCF_DONT_DRAW)return 0;
  if (x<0)
    w1=-x;
  else
    w1=0;
  if (y<0)
    h1=-y;
  else
    h1=0;
  w2=w;
  h2=h;

  if (x+w2>dc->width)
    w2=dc->width-x;
  if (y+h2>dc->height)
    h2=dc->height-y;
  if(w1>=w2||h1>=h2)return 0;
  for(I64 j=h1;j<h2;j++)memset(dc->body+(j+y)*dc->width_internal+x+w1,dc->color,w2-w1);
  return (w2-w1)*(h2-h1);
}
static int Sprite3(CDC*dc,I64 x,I64 y,I64 z,U8*elems,U8*end){
 CSprite*tmpg=(CSprite*)elems;
 I64 old_color=dc->color,i;
 while((U8*)tmpg<end && (tmpg->type&SPG_TYPE_MASK)){
  if(tmpg->type>=SPT_TYPES_NUM||tmpg->type==SPT_POLYPT)return 0;
  int bytes=SpriteElemSize(tmpg);
  if(!bytes||bytes>end-(U8*)tmpg)return 0;
  switch(tmpg->type&SPG_TYPE_MASK){
      case SPT_COLOR:
	dc->color=((U8*)tmpg)[1]&15;
	break;
      case SPT_PT:
	GrPlot(dc,tmpg->x1+x,tmpg->y1+y);
	break;
      case SPT_FLOOD_FILL:
	GrFloodFill(dc,tmpg->x1+x,tmpg->y1+y,FALSE,0,NULL);
	break;
      case SPT_FLOOD_FILL_NOT:
	i=dc->color;
	
	GrFloodFill(dc,tmpg->x1+x,tmpg->y1+y,TRUE,0,NULL);
	dc->color=i;
	break;
      case SPT_SHIFT:
	x+=tmpg->x1;
	y+=tmpg->y1;
	break;
      case SPT_LINE:
	GrLine(dc,tmpg->x1+x,tmpg->y1+y,
	      tmpg->x2+x,tmpg->y2+y,1,0);
	break;
      case SPT_CIRCLE:
	GrCircle(dc,tmpg->x1+x,tmpg->y1+y,limited(tmpg->x2),1,0,6.28318530718);
	break;
      case SPT_RECT:
	GrRect(dc,tmpg->x1+x,tmpg->y1+y,
	      tmpg->x2-tmpg->x1,tmpg->y2-tmpg->y1);
	break;
  default:return 0;
  }
  tmpg=(CSprite*)((U8*)tmpg+bytes);
 }
 dc->color=old_color;
 return (U8*)tmpg<end;
}