static const U8 gxSizes[SPT_TYPES_NUM]={1,2,3,5,17,1,1,9,9,13,17,5,17,25,13,25,29,5,5,5,5,9,9,17,9,21,17,9,9,9};
static I64 gxElemSize(CSprite*tmpg,U8*end) {
 U8*p=(U8*)tmpg;
 if(p>=end)return 0;
 int type=tmpg->type&SPG_TYPE_MASK;
 if(type>=SPT_TYPES_NUM||!gxSizes[type]||end-p<gxSizes[type])return 0;
 I64 i=gxSizes[type];
 if(type==SPT_MESH||type==SPT_SHIFTABLE_MESH){
   int off=type==SPT_MESH?1:13;
   if((U32)gxRead32(p+off)>GX_VERTICES||(U32)gxRead32(p+off+4)>GX_FACES)return 0;
 }
 if(type==SPT_BITMAP && ((U32)tmpg->x2>4096 || (U32)tmpg->y2>4096))return 0;
 if((type==SPT_POLYLINE || type==SPT_POLYPT) && (U32)tmpg->x1>100000)return 0;
 if(type>=SPT_BSPLINE2&&type<=SPT_BSPLINE3_CLOSED&&(U32)tmpg->x1>GX_POINTS)return 0;
  switch (tmpg->type&SPG_TYPE_MASK) {
    case SPT_POLYLINE:
      i+=((I64)tmpg->x1)*8;
      break;
    case SPT_TEXT:
    case SPT_TEXT_BOX:
    case SPT_TEXT_DIAMOND:
      while(i<end-p && p[i])i++; i++;
      break;
    case SPT_BITMAP:
      i+=((((I64)tmpg->x2)+7)&~7)*((I64)tmpg->y2);
      break;
    case SPT_POLYPT:
      i+=(((I64)tmpg->x1)*3+7)>>3;
      break;
    case SPT_BSPLINE2:
    case SPT_BSPLINE3:
    case SPT_BSPLINE2_CLOSED:
    case SPT_BSPLINE3_CLOSED:
      i+=((I64)tmpg->x1)*12;
      break;
    case SPT_MESH:
      i+=((I64)gxRead32(p+1))*12+
	    ((I64)gxRead32(p+5))*16;
      break;
    case SPT_SHIFTABLE_MESH:
      i+=((I64)gxRead32(p+13))*12+
	    ((I64)gxRead32(p+17))*16;
      break;
  }
 return i>0 && i<=end-p ? i:0;
}
static I64 SpriteSize(U8 *elems,U8 *end)
{//Walk sprite elements and return size of sprite as binary data.
  CSprite *tmpg=(CSprite*)elems,*tmpg1=tmpg;
  while ((U8*)tmpg<end && (tmpg->type&SPG_TYPE_MASK)){ if(!gxElemSize(tmpg,end))return 0;
    tmpg=(CSprite*)((U8*)tmpg+gxElemSize(tmpg,end));
  }if((U8*)tmpg>=end)return 0;
  return (U8*)tmpg-(U8*)tmpg1+sprite_elem_base_sizes[SPT_END];
}
static I64 SpriteTypeMask(U8 *elems,U8 *end)
{
  I64 res=0;
  CSprite *tmpg=(CSprite*)elems;
  while (tmpg->type&SPG_TYPE_MASK) {
    if ((tmpg->type&SPG_TYPE_MASK)>=SPT_TYPES_NUM)
      return 1<<SPT_TYPES_NUM;
    res|=1LL<<(tmpg->type&SPG_TYPE_MASK);
    tmpg=(CSprite*)((U8*)tmpg+gxElemSize(tmpg,end));
  }
  return res;
}
static U0 SpriteSelAll(U8 *elems,U8 *end,Bool val)
{
  CSprite *tmpg=(CSprite*)elems;
  while (tmpg->type&SPG_TYPE_MASK) {
    tmpg->type=(tmpg->type&SPG_TYPE_MASK)|(val?128:0);
    tmpg=(CSprite*)((U8*)tmpg+gxElemSize(tmpg,end));
  }
}
