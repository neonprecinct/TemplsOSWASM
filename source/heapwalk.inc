static Bool heapContains(U8 *a,CHeapCtrl *hc){
  if(!hc)return FALSE; CMemBlk *m;
  m=hc->ring.next;
  while (m!=&hc->ring) {
    if ((U32)a>=(U32)m && (U32)a-(U32)m<(m->pags<<MEM_PAG_BITS)) {
      return TRUE;
    }
    m=m->next;
  }
  return FALSE;
}
static Bool heapIntegrity(CHeapCtrl *hc){
  if(!hc||hc->hc_signature!=HEAP_CTRL_SIGNATURE_VAL)return FALSE;
  I64 i,left=hc->alloced_u8s/sizeof(CMemUnused)+1; CMemUnused *uum;
  for (i=0;i<(MEM_HEAP_HASH_SIZE>>3);i++) {
    uum=hc->heap_hash[i];
    while (uum) {
      if (!--left || !heapContains((U8*)uum,hc))
	goto hc_false;
      uum=uum->next;
    }
  }
  uum=hc->malloc_free_lst;
  while (uum) {
    if (!--left || !heapContains((U8*)uum,hc))
      goto hc_false;
    uum=uum->next;
  }

  return TRUE;
hc_false:
  return FALSE;
}
