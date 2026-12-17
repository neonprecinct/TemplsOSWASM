static U0 DCFill(CDC *dc,I64 val)
{//Fill entire device context with color.
  if (!dc) dc=&demo;
  MemSet(dc->body,val,dc->width_internal*dc->height);
}
static U0 DCClear(CDC *dc)
{//Set entire device context image body to 0 (BLACK).
  if (!dc) dc=&demo;
  DCFill(dc,0);
}
static U0 DCRst(CDC *dc)
{//Reset $LK,"CDC",A="MN:CDC"$ structure members but not image body, itself.
  dc->color=0;
  dc->color2=0;
 memcpy(gxMeta(dc)->palette,gr_palette_std,sizeof gr_palette_std);
 gxMeta(dc)->bkcolor=0;gxMeta(dc)->collision_cnt=0;
 gxMeta(dc)->thick=1; gxMeta(dc)->lighting=0; gxMeta(dc)->transform=0; gxMeta(dc)->lsReady=0;
 gxMeta(dc)->ink=0; gxMeta(dc)->r_norm=GR_SCALE;
 dc->flags=0;gxMeta(dc)->x=gxMeta(dc)->y=gxMeta(dc)->z=0;
 if(gxMeta(dc)->r)Mat4x4IdentEqu((I64*)checked((U32)gxMeta(dc)->r,128,1));
}
static U0 DCExtentsInit(GXDevice *dc)
{//Init markers for extent of next newly drawn graphics.
//NULL means gr.dc
  //See $LK,"::/Demo/Graphics/Extents.HC"$
  //You should clear the record flag yourself
  
  dc->dc.flags|=DCF_RECORD_EXTENTS;
  dc->min_x=__INT64_MAX__;
  dc->max_x=(-__INT64_MAX__-1);
  dc->min_y=__INT64_MAX__;
  dc->max_y=(-__INT64_MAX__-1);
}
static CDC *gxDCInit(CDC *res,I64 width,I64 height,CTask *task){
  res->width=width;
  res->width_internal=(width+7)&~7;
  res->height=height;
    res->body=CAlloc(res->width_internal*res->height,task);

 if(!res->body){gxMeta(res)->handle=0;return NULL;}
 gxMeta(res)->owner=task; DCRst(res);return res;}
static CDC *gxDCNewFor(I64 width,I64 height,CTask *task){
 if(width<1||height<1||width>4096||height>4096)return NULL;
 CDC *res=gxReserve();if(!res)return NULL;
 if(!task)task=Fs==&program?sys_focus_task:Fs;
 return gxDCInit(res,width,height,task);}
static CDC *DCNew(I64 w,I64 h){return gxDCNewFor(w,h,NULL);}
static CDC *DCExt(CDC *dc,I64 x1,I64 y1,I64 x2,I64 y2,
	CTask *task)
{//Extract new device context rect from device context.
  CDC *res;
  
  if (x1>x2) gxSwap(&x1,&x2);
  if (y1>y2) gxSwap(&y1,&y2);
  res=gxDCNewFor(x2-x1+1,y2-y1+1,task);
  if(!res)return NULL; DCFill(res,255);
  GrBlot(res,-x1,-y1,dc);
  return res;
}
static Bool gxRowsEqual(CDC *a,CDC *b,I64 y) {
  for(I64 i=0;i<a->width;i++)
    if(GrPeek0(a,i,y)!=GrPeek0(b,i,y))return FALSE;
  return TRUE;
}
static CDC *DCDiff(CDC *base,CDC *update)
{//Trim to win of what has chged.
  I64 i,x1=0,y1=0,x2=update->width-1,y2=update->height-1; //inclusive
  CDC *res;
  while(y1<=y2 && gxRowsEqual(base,update,y1))y1++;
  if(y1>y2)return NULL;
  while(y2>y1 && gxRowsEqual(base,update,y2))y2--;
df_x1:
  while (x1<x2) {
    for (i=y1;i<=y2;i++)
      if (GrPeek0(base,x1,i)!=GrPeek0(update,x1,i))
	 goto df_x2;
    x1++;
  }
df_x2:
  while (x1<x2) {
    for (i=y1;i<=y2;i++)
      if (GrPeek0(base,x2,i)!=GrPeek0(update,x2,i))
	 goto df_done;
    x2--;
  }
df_done:
  res=DCExt(update,x1,y1,x2,y2,NULL);if(!res)return NULL;
  gxMeta(res)->x0=x1;
  gxMeta(res)->y0=y1;
  return res;
}
static Bool gxLinePlot(U8 *raw,I64 x,I64 y,I64 z)
{//This is a callback.
  CDC *dc=(CDC*)raw;gxMeta(dc)->db_z=z;
  gxPlotThin(dc,x,y);
  return TRUE;
}
static CDC *DCAlias(CDC*dc){
  CDC*res=gxReserve();if(!res)return NULL;
  memcpy(res,dc,sizeof(CDC));

  res->depth_buf=NULL;DCRst(res);gxMeta(res)->alias=1;return res;}
static U0 DCDel(CDC *dc)
{//Free dc, image body, rot mat and depth buf.
  if (!dc) return;
  GXDevice*m=gxMeta(dc); if(!m->handle||gxPenHandle(m->handle))return;
  if(!m->alias)
    Free(dc->body);

  if(!m->sharedDepth)Free((U8*)dc->depth_buf);
  Free((U8*)m->ownR);
  memset(m,0,sizeof *m);
}
static U8 screenImage[4096*4096];
static U8 *gxCopyBody(CDC *src,CDC *dst,CTask *task) {
  if(src->body!=frame.body&&src->body!=screenImage&&src->body!=demo.body&&src->body!=gxOverlay)
    return MAllocIdent(src->body,task);
  dst->width_internal=(src->width+7)&~7;
  U8 *p=CAlloc(dst->width_internal*dst->height,task);
  if(p)for(I64 y=0;y<dst->height;y++)
    memcpy(p+y*dst->width_internal,src->body+y*src->width_internal,src->width);
  return p;
}
static CDC *DCCopy(CDC *dc,CTask *task)
{//Alloc copy of dc, including image body, rot mat and depth buf.
  CDC *res;
  if (!dc) return NULL;

  if(!task)task=Fs==&program?sys_focus_task:Fs;
  if(!gxReady(dc)||!(res=gxReserve()))return NULL;
  GXDevice *m=gxMeta(res),*src=gxMeta(dc);
  U32 handle=m->handle;
  *m=*src;
  m->handle=handle;m->alias=m->primary=m->sharedDepth=0;m->owner=task;m->ownR=m->r=NULL;
  *res=*dc;res->body=NULL;res->depth_buf=NULL;
  if(dc==&demo)memcpy(m->palette,gr_palette_std,sizeof gr_palette_std);
  if(src->r){
    m->ownR=(I64*)MAlloc(128,task);
    if(!m->ownR){DCDel(res);return NULL;}
    memcpy(m->ownR,src->r,128);
    DCMat4x4Set(res,m->ownR);
  }
  res->body=gxCopyBody(dc,res,task);
  res->depth_buf=(I32*)MAllocIdent((U8*)dc->depth_buf,task);
  if(!res->body||(dc->depth_buf&&!res->depth_buf)){
    DCDel(res);return NULL;
  }
  return res;
}
static I64 DCSize(CDC *dc)
{//Mem size of header, image body and depth buffer.
  if (dc)
    return sizeof(GXDevice)+MSize2(dc->body)+MSize2((U8*)dc->depth_buf);
  else
    return 0;
}
static U8 *DC2Sprite(CDC *tmpb)
{//Convert device context to sprite.
  CSprite *tmpg;
  tmpg=(CSprite*)CAlloc(gxSizes[SPT_BITMAP]+
	tmpb->width_internal*tmpb->height+
	gxSizes[SPT_END],NULL);if(!tmpg)return NULL;
  tmpg->type=SPT_BITMAP;
  tmpg->x2=tmpb->width;
  tmpg->y2=tmpb->height;
  tmpg->x1=0;
  tmpg->y1=0;
  memcpy((U8*)tmpg+17,tmpb->body,tmpb->width_internal*tmpb->height);
  return (U8*)tmpg;
}
static Bool SpriteExtents(I64 id,I64*min_x,I64*max_x,I64*min_y,I64*max_y){
 GXDevice*dc=&gxMeasure;
 DCExtentsInit(dc);
 if(!gxSprite(&dc->dc,0,0,0,id,0))return FALSE;
  if (min_x) *min_x=dc->min_x;
  if (max_x) *max_x=dc->max_x;
  if (min_y) *min_y=dc->min_y;
  if (max_y) *max_y=dc->max_y;

 return dc->min_x<=dc->max_x && dc->min_y<=dc->max_y;}
static CDC *Sprite2DC(I64 elems)
{//Convert sprite to device context.
  CDC *res;
  I64 min_x,max_x,min_y,max_y;
  if(!SpriteExtents(elems,&min_x,&max_x,&min_y,&max_y))return NULL;
  res=DCNew(max_x-min_x+1,max_y-min_y+1);
  if(!res)return NULL;gxSprite(res,-min_x,-min_y,0,elems,0);
  return res;
}
static U0 DCMono(CDC *dc,
  I64 quest,I64 true_color,I64 false_color)
{//Set entire device context to one of two colors.
  I64 i;
  U8 *dst;
  dst=dc->body;
  i=dc->width_internal*dc->height;
  while (i--)
    if (*dst==quest)
      *dst++=true_color;
    else
      *dst++=false_color;
}
static I64 DCColorChg(CDC *dc,I64 src_color,I64 dst_color)
{//Find and replace src color with dst in device context.
  I64 i,res=0;
  U8 *dst;
  dst=dc->body;
  i=dc->width_internal*dc->height;
  while (i--)
    if (*dst==src_color) {
      *dst++=dst_color;
      res++;
    } else
      dst++;
  return res;
}
static U0 gxDoodleSmooth(CDC *target,CDC *dc,I64 num){
  I64 i,x,y,x1,y1,c,histogram[16],best,best_cnt,c_old=target->color;
  for (y=0;y<target->height;y++)
    for (x=0;x<target->width;x++) {
      memset(histogram,0,sizeof(histogram));
      for (y1=y-num;y1<=y+num;y1++)
	for (x1=x-num;x1<=x+num;x1++) {
	  c=GrPeek(dc,x1,y1);
	  if ((U64)c<=15)
	    histogram[c]++;
	}
      best=0;
      best_cnt=-1;
      for (i=0;i<16;i++)
	if (histogram[i]>best_cnt) {
	  best=i;
	  best_cnt=histogram[i];
	}
      target->color=best;
      GrPlot(target,x,y);
    }
  target->color=c_old;
}

