static int sprite_elem_base_sizes[SPT_TYPES_NUM]={1,2,3,5,17,1,1,9,9,13,17,0,17,0,13,0,0,0,0,0,0,9,9,0,0,0,17,0,0,0};
I64 SpriteElemSize(CSprite *tmpg)
{
  if(tmpg->type>=SPT_TYPES_NUM)return 0; I64 i=sprite_elem_base_sizes[tmpg->type&SPG_TYPE_MASK];
  switch (tmpg->type&SPG_TYPE_MASK) {
    case SPT_POLYPT:
      i+=(tmpg->x1*3+7)>>3;
      break;
  }
  return i;
}