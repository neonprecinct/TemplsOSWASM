// The original allocator looks for an exact hash bucket, unallocated
// pages, or one larger cached block. On exhaustion in the single Wasm
// arena, a long session may still have enough adjacent released pages.
// Never move live allocations or join pages across an active block.
enum { ARENA_PAGES=sizeof region.arena/MEM_PAG_SIZE,
       HEADER_PAGES=(sizeof(CBlkPool)+MEM_PAG_SIZE-1)/MEM_PAG_SIZE };
static U8 freeBits[ARENA_PAGES/8];
static int pageIsFree(U32 p){return freeBits[p/8]&(1u<<(p&7));}
static int collectPages(CMemBlk *m,U32 *count){
  for(;m;m=m->next){
    U32 off=(U32)m-(U32)region.arena,p=off>>MEM_PAG_BITS;
    if((off&(MEM_PAG_SIZE-1)) || p<HEADER_PAGES || p>=ARENA_PAGES ||
       !m->pags || m->pags>ARENA_PAGES-p || m->mb_signature!=MBS_UNUSED_SIGNATURE_VAL)return 0;
    for(U32 j=0;j<m->pags;j++){
      U32 i=p+j;
      if(pageIsFree(i))return 0;
      freeBits[i/8]|=1u<<(i&7);
    }
    *count+=m->pags;
  }
  return 1;
}
static int joinReleasedPages(U32 need){
  U32 count=0,run=0,longest=0;
  memset(freeBits,0,sizeof freeBits);
  if(!collectPages(pool.mem_free_lst,&count))return 0;
  for(int i=0;i<MEM_FREE_PAG_HASH_SIZE;i++)
    if(!collectPages(pool.free_pag_hash[i].ptr,&count))return 0;
  for(int i=0;i<64-MEM_PAG_BITS;i++)
    if(!collectPages(pool.free_pag_hash2[i].ptr,&count))return 0;
  if((count+HEADER_PAGES)*MEM_PAG_SIZE+pool.used_u8s!=pool.alloced_u8s)return 0;
  for(U32 i=HEADER_PAGES;i<ARENA_PAGES;i++){
    run=pageIsFree(i)?run+1:0;
    if(longest<run)longest=run;
  }
  if(longest<need)return 0;
  memset(pool.free_pag_hash,0,sizeof pool.free_pag_hash);
  memset(pool.free_pag_hash2,0,sizeof pool.free_pag_hash2);
  CMemBlk **link=&pool.mem_free_lst;
  for(U32 i=HEADER_PAGES;i<ARENA_PAGES;){
    if(!pageIsFree(i)){i++;continue;}
    U32 first=i++;
    while(i<ARENA_PAGES && pageIsFree(i))i++;
    CMemBlk *m=(CMemBlk*)(region.arena+first*MEM_PAG_SIZE);
    *m=(CMemBlk){.mb_signature=MBS_UNUSED_SIGNATURE_VAL,.pags=i-first};
    *link=m;
    link=&m->next;
  }
  *link=NULL;
  return 1;
}
static int releaseCachedBlocks(void);
static U8 *MemPagAlloc(I64 n,CBlkPool *bp){
  U8 *p=guestPageAlloc(n,bp);
  if(p || (bp && bp!=&pool) || n<1 || n>=ARENA_PAGES)return p;
  U32 need=n<MEM_FREE_PAG_HASH_SIZE?n:
    (1u<<(Bsr(n-MEM_EXTRA_HASH2_PAGS)+1))+MEM_EXTRA_HASH2_PAGS;
  if(joinReleasedPages(need))return guestPageAlloc(n,bp);
  if(!releaseCachedBlocks())return NULL;
  p=guestPageAlloc(n,bp);
  return p || !joinReleasedPages(need)?p:guestPageAlloc(n,bp);
}
