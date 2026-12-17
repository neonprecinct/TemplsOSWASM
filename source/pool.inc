U8 *MemPagAlloc(I64 pags,CBlkPool *bp)
{/*Alloc pags from BlkPool. Don't link to task.
(Linking to a task means they will be freed when the task dies.)
It might give you more than you asked for.

Return: NULL if out of memory.
*/
  CMemBlk *res=NULL,*m;
  I64 i;
  if (!bp) bp=sys_code_bp;




  if (pags<MEM_FREE_PAG_HASH_SIZE) {
    if (res=bp->free_pag_hash[pags].ptr) {
      bp->free_pag_hash[pags].ptr=res->next;
      goto at_done;
    }
    i=Bsr(MEM_FREE_PAG_HASH_SIZE)+1;
  } else {
//We'll now round-up to a power of two.
    //There is some overhead on allocations and
    //we wouldn't want to round to the next
    //power of two if a power of two was requested.
    //So we use a little more than a power of two.
    pags-=MEM_EXTRA_HASH2_PAGS;
    i=Bsr(pags)+1;
    pags=(1LL<<i)+MEM_EXTRA_HASH2_PAGS;
    if (res=bp->free_pag_hash2[i].ptr) {
      bp->free_pag_hash2[i].ptr=res->next;
      goto at_done;
    }
  }
  m=(CMemBlk*)&bp->mem_free_lst;
  while (TRUE) {
    if (!(res=m->next)) {
//We're probably out of luck, but lets search for a
      //freed larger size block... and, screw-it, return the whole thing.
      do {
	if (res=bp->free_pag_hash2[++i].ptr) {
	  pags=(1LL<<i)+MEM_EXTRA_HASH2_PAGS;
	  bp->free_pag_hash2[i].ptr=res->next;
	  goto at_done;
	}
      } while (i<64-MEM_PAG_BITS-1);
      pags=0;
      res=NULL; //Out of memory
      goto at_done2;
    }
    if (res->pags<pags)
      m=res;
    else {
      if (res->pags==pags) {
	m->next=res->next;
	goto at_done;
      } else {
	res->pags-=pags;
	res=(CMemBlk*)((U8*)res+(res->pags<<MEM_PAG_BITS));
	res->pags=pags;
	goto at_done;
      }
    }
  }
at_done:
  bp->used_u8s+=res->pags<<MEM_PAG_BITS;
at_done2:


  return (U8*)res;
}