static U8 *AMAlloc(I64 size)
{//Alloc memory in Adam's heap.
  return MAlloc(size,adam_task);
}
static U8 *CAlloc(I64 size,CTask *mem_task)
{//Accepts a $LK,"CTask",A="MN:CTask"$ or $LK,"CHeapCtrl",A="MN:CHeapCtrl"$.NULL allocs off current task's heap.
  U8 *res=MAlloc(size,mem_task);
    if(!res)return NULL;
  MemSet(res,0,size);
  return res;
}
static U8 *ACAlloc(I64 size)
{//Alloc and set to zero memory in Adam's heap.
  return CAlloc(size,adam_task);
}
static U8 *MAllocIdent(U8 *src,CTask *mem_task)
{//Accepts a $LK,"CTask",A="MN:CTask"$ or $LK,"CHeapCtrl",A="MN:CHeapCtrl"$.NULL allocs off current task's heap.
  U8 *res;
  I64 size;
  if (!heapBase(src)) return NULL;
  size=MSize(src);
  res=MAlloc(size,mem_task);
    if(!res)return NULL;
  memcpy(res,src,size);
  return res;
}
static U8 *AMAllocIdent(U8 *src)
{//Alloc in Adam's heap, ident copy of heap node.
  return MAllocIdent(src,adam_task);
}
static U8 *MAllocAligned(I64 size,I64 alignment,
	CTask *mem_task,I64 misalignment)
{//Only powers of two alignment. This is awful.
  if(size<0 || size>(I64)sizeof region.arena || alignment<1 ||
      alignment>(I64)sizeof region.arena || (alignment & (alignment-1)) ||
      misalignment<0 || misalignment>(I64)sizeof region.arena)return NULL;
  I64 mask=alignment-1;
  U8 *ptr=MAlloc(size+mask+sizeof(I64)+misalignment,mem_task);
  if(!ptr)return NULL;
  U8 *res=(U8*)(U32)((((U64)(U32)ptr+sizeof(I64)+mask)&~mask)+misalignment);
  heapAlign(ptr,res,size);
  return res;
}
static U8 *CAllocAligned(I64 size,I64 alignment,
	CTask *mem_task,I64 misalignment)
{//Only powers of two alignment. This is awful.
  if(size<0 || size>(I64)sizeof region.arena || alignment<1 ||
      alignment>(I64)sizeof region.arena || (alignment & (alignment-1)) ||
      misalignment<0 || misalignment>(I64)sizeof region.arena)return NULL;
  I64 mask=alignment-1;
  U8 *ptr=MAlloc(size+mask+sizeof(I64)+misalignment,mem_task);
  if(!ptr)return NULL;
  U8 *res=(U8*)(U32)((((U64)(U32)ptr+sizeof(I64)+mask)&~mask)+misalignment);
  heapAlign(ptr,res,size);
  MemSet(res,0,size);
  return res;
}
static U8 *StrNew(U8 *buf,CTask *mem_task)
{//Accepts a $LK,"CTask",A="MN:CTask"$ or $LK,"CHeapCtrl",A="MN:CHeapCtrl"$.NULL allocs off current task's heap.
  U8 *res;
  I64 size;
  if (buf) {
    size=heapStringSize(buf);
    if(size<1)return NULL;
    res=MAlloc(size,mem_task);
    if(!res)return NULL;
    memcpy(res,buf,size);
  } else {
    res=MAlloc(1,mem_task);
    if(!res)return NULL;
    *res=0;
  }
  return res;
}
static U8 *AStrNew(U8 *buf)
{//Alloc copy of string in Adam's heap.
  return StrNew(buf,adam_task);
}
