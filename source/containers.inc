static U0 LinkedLstDel(GLink *_lst)
{//Free entire linked-list.
  GLink *tmpl;
  while (_lst) {
    tmpl=(GLink*)(U32)_lst->next;
    Free((U8*)_lst);
    _lst=tmpl;
  }
}
static U8 *LinkedLstCopy(GLink *_lst,CTask *mem_task)
{//MAlloc ident copy of entire linked-list.
  GLink res={0},*tmpl=&res;
  while (_lst) {
    tmpl->next=(U32)MAllocIdent((U8*)_lst,mem_task);
    if(!tmpl->next){LinkedLstDel((GLink*)(U32)res.next);return NULL;}
    tmpl=(GLink*)(U32)tmpl->next;
    tmpl->next=0;
    _lst=(GLink*)(U32)_lst->next;
  }
  return (U8*)(U32)res.next;
}
static I64 LinkedLstCnt(GLink *_lst)
{//Count of nodes in linked-list.
  I64 res=0;
  while (_lst) {
    res++;
    _lst=(GLink*)(U32)_lst->next;
  }
  return res;
}
static I64 LinkedLstSize(GLink *_lst)
{//Mem size of all nodes in linked-list.
  I64 res=0;
  while (_lst) {
    res+=MSize2((U8*)_lst);
    _lst=(GLink*)(U32)_lst->next;
  }
  return res;
}
static U0 QueDel(GQueue *head,Bool querem)
{//Free entries in queue, not head.
  GQueue *tmpq=(GQueue*)(U32)head->next,*tmpq1;
  while (tmpq!=head) {
    tmpq1=(GQueue*)(U32)tmpq->next;
    if (querem)
      queueRem(tmpq);
    Free((U8*)tmpq);
    tmpq=tmpq1;
  }
}
static GQueue *QueCopy(GQueue *head,CTask *mem_task)
{//MAlloc ident copy of entire queue and head.
  GQueue *res=(GQueue*)MAllocIdent((U8*)head,mem_task),*tmpq=(GQueue*)(U32)head->next,*tmpq1;
  if(!res)return NULL;
  queueInit(res);
  while (tmpq!=head) {
    tmpq1=(GQueue*)MAllocIdent((U8*)tmpq,mem_task);
    if(!tmpq1){QueDel(res,FALSE);Free((U8*)res);return NULL;}
    queueIns(tmpq1,(GQueue*)(U32)res->last);
    tmpq=(GQueue*)(U32)tmpq->next;
  }
  return res;
}
static I64 QueCnt(GQueue *head)
{//Count of nodes in queue, not head.
  GQueue *tmpq=(GQueue*)(U32)head->next;
  I64 res=0;
  while (tmpq!=head) {
    res++;
    tmpq=(GQueue*)(U32)tmpq->next;
  }
  return res;
}
static I64 QueSize(GQueue *head)
{//Mem size of all nodes in queue, not head.
  GQueue *tmpq=(GQueue*)(U32)head->next;
  I64 res=0;
  while (tmpq!=head) {
    res+=MSize2((U8*)tmpq);
    tmpq=(GQueue*)(U32)tmpq->next;
  }
  return res;
}
static GVector *QueVectU8New(I64 min_idx)
{//Create new queue vecter.
  GVector *res=(GVector*)MAlloc(sizeof(GVector),NULL);
  if(!res)return NULL;
  queueInit(res);
  res->total_cnt=res->node_cnt=0;
  res->min_idx=min_idx;
  return res;
}
static U0 QueVectU8Put(GVector *v,I64 idx,U8 ch)
{//Put U8 at idx i.
  GVector *tmpv;
  idx=(U64)idx-(U64)v->min_idx;
  if (idx<0 || (U64)idx>=sizeof region.arena) return;
  if (idx<v->total_cnt) {
    tmpv=v;
    do {
      idx-=tmpv->node_cnt;
      if (idx<0) {
	tmpv->body[idx+tmpv->node_cnt]=ch;
	return;
      }
      if(tmpv->node_cnt!=QUE_VECT_U8_CNT){memoryFault=1;return;}
      tmpv=vectorNode(tmpv->next);
      if(!tmpv)return;
    } while (tmpv!=v);
    memoryFault=1;return;
  } else
    idx-=v->total_cnt;

  while (TRUE) {
    tmpv=(GVector*)(U32)v->last;
    if (tmpv->node_cnt>=QUE_VECT_U8_CNT) {
      tmpv=(GVector*)MAlloc(sizeof(GVector),NULL);
      if(!tmpv){memoryFault=1;return;}
      tmpv->node_cnt=0;
      queueIns(tmpv,(GVector*)(U32)v->last);
    }
    if (idx--) {
      tmpv->body[tmpv->node_cnt++]=0;
      v->total_cnt++;
    } else {
      tmpv->body[tmpv->node_cnt++]=ch;
      v->total_cnt++;
      break;
    }
  }
}
static U0 QueVectU8Del(GVector *v)
{//Free entire queue vector.
  if (v) {
    QueDel((GQueue*)v,FALSE);
    Free((U8*)v);
  }
}
static I64 QueVectU8Get(GVector *v,I64 idx)
{//Get U8 at idx i.
  GVector *tmpv;
  idx=(U64)idx-(U64)v->min_idx;
  if (idx<0||idx>=v->total_cnt) return 0;
  tmpv=v;
  do {
    idx-=tmpv->node_cnt;
    if (idx<0)
      return tmpv->body[idx+tmpv->node_cnt];
    if(tmpv->node_cnt!=QUE_VECT_U8_CNT){memoryFault=1;return 0;}
      tmpv=vectorNode(tmpv->next);
      if(!tmpv)return 0;
  } while (tmpv!=v);
  return 0;
}
static GFifo *FifoU8New(I64 size,CTask *mem_task)
{//Create new fifo.
  GFifo *f;
  if (!mem_task) mem_task=Fs;
  f=(GFifo*)MAlloc(sizeof(GFifo),mem_task);
  if(!f)return NULL;
  f->buf=(U32)MAlloc(size,mem_task);
  if(!f->buf){Free((U8*)f);return NULL;}
  f->mask=size-1;
  f->in_ptr=0;
  f->out_ptr=0;
  return f;
}
static U0 FifoU8Del(GFifo *f)
{//Free fifo.
  Free((U8*)(U32)f->buf);
  Free((U8*)f);
}
static Bool FifoU8Ins(GFifo *f,U8 b)
{//Insert U8 into fifo.
  I64 new_in_ptr;


  new_in_ptr=(f->in_ptr+1)&f->mask;
  if (new_in_ptr==f->out_ptr) {

    return FALSE;
  } else {
    ((U8*)(U32)f->buf)[f->in_ptr]=b;
    f->in_ptr=new_in_ptr;

    return TRUE;
  }
}
static Bool FifoU8Rem(GFifo *f,U8 *_b)
{//Remove U8 from fifo.


  if (f->in_ptr==f->out_ptr) {

    return FALSE;
  } else {
    *_b=((U8*)(U32)f->buf)[f->out_ptr];
    f->out_ptr=(f->out_ptr+1)&f->mask;

    return TRUE;
  }
}
static Bool FifoU8Peek(GFifo *f,U8 *_b)
{//Peek at front of fifo and don't remove.


  if (f->in_ptr==f->out_ptr) {

    return FALSE;
  } else {
    *_b=((U8*)(U32)f->buf)[f->out_ptr];

    return TRUE;
  }
}
static U0 FifoU8Flush(GFifo *f)
{//Flush fifo getting rid of all U8's.


  f->out_ptr=f->in_ptr;

}
static I64 FifoU8Cnt(GFifo *f)
{//Count of U8's in fifo.
  I64 res;


  if (f->out_ptr>f->in_ptr)
    res=f->mask+1-(f->out_ptr-f->in_ptr);
  else
    res=f->in_ptr-f->out_ptr;

  return res;
}
static GFifo *FifoI64New(I64 size,CTask *mem_task)
{//Create new fifo.
  GFifo *f;
  if (!mem_task) mem_task=Fs;
  f=(GFifo*)MAlloc(sizeof(GFifo),mem_task);
  if(!f)return NULL;
  f->buf=(U32)MAlloc(size*sizeof(I64),mem_task);
  if(!f->buf){Free((U8*)f);return NULL;}
  f->mask=size-1;
  f->in_ptr=0;
  f->out_ptr=0;
  return f;
}
static U0 FifoI64Del(GFifo *f)
{//Free fifo.
  Free((U8*)(U32)f->buf);
  Free((U8*)f);
}
static Bool FifoI64Ins(GFifo *f,I64 q)
{//Insert I64 into fifo.
  I64 new_in_ptr;


  new_in_ptr=(f->in_ptr+1)&f->mask;
  if (new_in_ptr==f->out_ptr) {

    return FALSE;
  } else {
    ((I64*)(U32)f->buf)[f->in_ptr]=q;
    f->in_ptr=new_in_ptr;

    return TRUE;
  }
}
static Bool FifoI64Rem(GFifo *f,I64 *_q)
{//Remove I64 from fifo.


  if (f->in_ptr==f->out_ptr) {

    return FALSE;
  } else {
    *_q=((I64*)(U32)f->buf)[f->out_ptr];
    f->out_ptr=(f->out_ptr+1)&f->mask;

    return TRUE;
  }
}
static Bool FifoI64Peek(GFifo *f,I64 *_q)
{//Peek at front of fifo and don't remove.


  if (f->in_ptr==f->out_ptr) {

    return FALSE;
  } else {
    *_q=((I64*)(U32)f->buf)[f->out_ptr];

    return TRUE;
  }
}
static U0 FifoI64Flush(GFifo *f)
{//Flush fifo getting rid of all I64's.


  f->out_ptr=f->in_ptr;

}
static I64 FifoI64Cnt(GFifo *f)
{//Count of I64's in fifo.
  I64 res;


  if (f->out_ptr>f->in_ptr)
    res=f->mask+1-(f->out_ptr-f->in_ptr);
  else
    res=f->in_ptr-f->out_ptr;

  return res;
}
