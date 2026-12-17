// Task heap for the Wasm32 port. TempleOS page allocation is in pool.inc.
// heappages.inc and heapalloc.inc come directly from the V5.03 HolyC files.
// The original assembly entry points are implemented below in portable C.
#include "heapconstants.inc"

typedef struct CHeapCtrl CHeapCtrl;
typedef struct CMemUnused {
  struct CMemUnused *next;
  U32 pad, size, tail;
} CMemUnused;

typedef struct {
  CHeapCtrl *hc;
  U32 start, size, requested;
} CMemUsed;

_Static_assert(sizeof(CMemUnused) == 16 && sizeof(CMemUsed) == 16, "16 byte chunk prefix");
_Static_assert(__builtin_offsetof(CMemUsed, size) == __builtin_offsetof(CMemUnused, size),
               "shared size");

struct CHeapCtrl {
  CBlkPool *bp;
  U32 hc_signature;
  I64 alloced_u8s, used_u8s;
  CTask *mem_task;
  CMemBlk ring;
  CMemUnused *malloc_free_lst;
  CMemUnused *heap_hash[MEM_HEAP_HASH_SIZE / 8];
};

#define HEAP_TASKS (sizeof tasks / sizeof *tasks)
// One scratch heap per live program, including the foreground command.
// Workers from the same Wasm module retain their original shared heap.
#define HEAP_SLOTS (HEAP_TASKS + 1 + BACKGROUND_TASKS)
static CHeapCtrl taskHeaps[HEAP_SLOTS];
static int programHeap;

static int logPause;
static CHeapCtrl loggingHeap, *heaplog_hc_watched, *heaplog_hc;
static void HeapLogMAlloc(U8 *), HeapLogFree(U8 *), stopHeapLog(void);
static CHeapCtrl *taskHeap(CTask *task) {
  if (task == (CTask *)&loggingHeap)
    return &loggingHeap;
  if (!task)
    task = Fs;
  // In 5.03 an allocation owner can be either a task or its controller.
  if (task == &program)
    return &taskHeaps[HEAP_TASKS + programHeap];
  for (int k = HEAP_TASKS; k < HEAP_SLOTS; k++)
    if (task == (CTask *)&taskHeaps[k]) return &taskHeaps[k];
  for (int j = 0; j < HEAP_TASKS; j++)
    if (task == &tasks[j] || task == (CTask *)&taskHeaps[j])
      return &taskHeaps[j];
  return NULL;
}

static void heapInsert(CMemBlk *block, CMemBlk *after) {
  block->last = after;
  block->next = after->next;
  block->next->last = block;
  after->next = block;
}

static void heapRemove(CMemBlk *block) {
  block->last->next = block->next;
  block->next->last = block->last;
}

// The user can give us any integer as a pointer. Keep a separate index of
// in-use chunks, outside their writable range. Small allocations need one
// bit per eight bytes. Large ones have an owner pointer for each page.
#define HEAP_PAGES (sizeof region.arena / MEM_PAG_SIZE)
static U64 liveStarts[HEAP_PAGES];
static CMemUsed *largeOwners[HEAP_PAGES];

static U32 pageOf(void *ptr) { return ((U32)ptr - (U32)region.arena) >> MEM_PAG_BITS; }
static U64 startBit(void *ptr) { return 1ULL << (((U32)ptr / 8) & 63); }

static void forgetPages(CMemBlk *m) {
  U32 page = pageOf(m);
  memset(&liveStarts[page], 0, m->pags * sizeof *liveStarts);
  memset(&largeOwners[page], 0, m->pags * sizeof *largeOwners);
}

#include "heappages.inc"

// Long-lived shells keep freed document entries in their size hashes.
// When the pool is full, return whole unused blocks to MemPagAlloc so
// other tasks can reuse them. Never move a live allocation or split a ring.

static void unlinkEmpty(CMemUnused **link) {
  while (*link) {
    U32 p = pageOf(*link);
    if (pageIsFree(p)) *link = (*link)->next;
    else link = &(*link)->next;
  }
}
static int releaseCachedBlocks(void) {
  int released = 0;
  CMemBlk *m;
  for (int i=0; i<HEAP_SLOTS; i++) {
    CHeapCtrl *hc = &taskHeaps[i];
    if (hc->hc_signature!=HEAP_CTRL_SIGNATURE_VAL || hc->alloced_u8s-hc->used_u8s < 16*MEM_PAG_SIZE) continue;
    memset(freeBits,0,sizeof freeBits);
    Bool found = FALSE;
    CMemBlk *prev = &hc->ring;
    I64 left = hc->alloced_u8s;
    for (m=hc->ring.next; m!=&hc->ring; m=m->next) {
      U32 pos = (U32)m - (U32)region.arena;
      if (pos<HEADER_PAGES*MEM_PAG_SIZE || pos>=sizeof region.arena ||
          pos%MEM_PAG_SIZE || m->last!=prev || m->mb_signature!=MBS_USED_SIGNATURE_VAL ||
          !m->pags || m->pags>HEAP_PAGES-pageOf(m)) break;
      prev = m;
      U32 pages = m->pags;
      left -= pages*MEM_PAG_SIZE;
      if (left<0) break;
      U32 p = pageOf(m), k = 0;
      while (k<pages && !largeOwners[p+k] && !liveStarts[p+k]) k++;
      if (k==pages) {
        found = TRUE;
        for (k=p; k<p+pages; k++) freeBits[k/8] |= 1U << (k%8);
      }
    }
    if (!found || left || m!=&hc->ring || prev!=hc->ring.last) continue;
    unlinkEmpty(&hc->malloc_free_lst);
    for (int j=0; j<MEM_HEAP_HASH_SIZE/8; j++) unlinkEmpty(&hc->heap_hash[j]);
    for (m=hc->ring.next; m!=&hc->ring;) {
      CMemBlk *next = m->next;
      U32 p = pageOf(m);
      if (pageIsFree(p)) MemPagTaskFree(m,hc);
      m = next;
    }
    released = 1;
  }
  return released;
}

static void heapInit(void) {
  for (int i = 0; i < HEAP_TASKS; i++)
    HeapCtrlInit(&taskHeaps[i], &tasks[i], &pool);
  for (int k = HEAP_TASKS; k < HEAP_SLOTS; k++)
    HeapCtrlInit(&taskHeaps[k], &program, &pool);
}

static void mem64Release(CTask *owner);
static void heapReset(CTask *owner) {
  mem64Release(owner);
  CHeapCtrl *hc = taskHeap(owner);
  if (!hc)
    return;
  if (hc == heaplog_hc_watched)
    stopHeapLog();
  CTask *task = hc->mem_task;
  HeapCtrlDel(hc);
  HeapCtrlInit(hc, task, &pool);
}

// Resolve a pointer against the nearest registered start. Subtract the
// prefix before the lookup so an exact end pointer still resolves safely.
static CMemUsed *heapLookup(U8 *p) {
  U32 off = (U32)p - (U32)region.arena;
  if (off < sizeof(CMemUsed) || off > sizeof region.arena)
    return NULL;
  off -= sizeof(CMemUsed);
  U32 page = off >> MEM_PAG_BITS;
  CMemUsed *u = largeOwners[page];
  if (!u) {
    U64 mask = ~0ULL >> (63 - ((off / 8) & 63));
    int count = 0;
    while (!(liveStarts[page] & mask)) {
      if (!page || ++count > 2)
        return NULL;
      --page;
      mask = ~0ULL;
    }
    U32 offset = page * MEM_PAG_SIZE + 8 * Bsr(liveStarts[page] & mask);
    u = (CMemUsed *)(region.arena + offset);
  }
  if (u->hc == &loggingHeap && !logPause)
    return NULL;
  U32 delta = (U32)p - ((U32)u + u->start);
  return delta <= u->requested ? u : NULL;
}

static CMemUsed *heapBase(U8 *ptr) {
  CMemUsed *u = heapLookup(ptr);
  return u && (U8 *)u + u->start == ptr ? u : NULL;
}
// Only the linked pool bootstrap runs before the first live allocation.
// It can initialize the actual pool descriptor and first free block. No
// writable guest flag or run-level bit grants access to either header.
static int openingPool;
#define FIRST_BLOCK ((sizeof(CBlkPool)+MEM_PAG_SIZE-1)&~(MEM_PAG_SIZE-1))
static I64 heapRemaining(U8 *ptr) {
  if (openingPool) {
    U32 offset=(U32)ptr-(U32)region.arena;
    if (offset<sizeof(CBlkPool)) return sizeof(CBlkPool)-offset;
    if (offset-FIRST_BLOCK<sizeof(CMemBlk)) return sizeof(CMemBlk)-(offset-FIRST_BLOCK);
    return -1;
  }
  CMemUsed *u = heapLookup(ptr);
  return u ? (I64)u->requested - ((U32)ptr - ((U32)u + u->start)) : -1;
}
static I64 MSize(U8 *ptr) {
  if (openingPool && ptr==region.arena) return sizeof region.arena;
  CMemUsed *u = heapBase(ptr);
  return u ? u->requested : 0;
}
static I64 MSize2(U8 *ptr) {
  CMemUsed *u = heapBase(ptr);
  return u ? u->size : 0;
}
static CHeapCtrl *MHeapCtrl(U8 *ptr) {
  CMemUsed *u = heapBase(ptr);
  return u ? u->hc : NULL;
}

static U8 *MAlloc(I64 size, CTask *owner) {
  CHeapCtrl *hc = taskHeap(owner);
  if (!hc || hc->hc_signature != HEAP_CTRL_SIGNATURE_VAL || size < 0 ||
      size > (I64)sizeof region.arena)
    return NULL;
  U32 n = (size + sizeof(CMemUsed) + 7) & ~7ULL;
  CMemUsed *u;
  if (n >= MEM_HEAP_HASH_SIZE) {
    CMemBlk *m =
        MemPagTaskAlloc((n + sizeof(CMemBlk) + MEM_PAG_SIZE - 1) >> MEM_PAG_BITS, hc);
    if (!m)
      return NULL;
    u = (CMemUsed *)(m + 1);
    n = m->pags * MEM_PAG_SIZE - sizeof(CMemBlk);
    U32 first = pageOf(m);
    for (U32 i = 0; i < m->pags; i++)
      largeOwners[first + i] = u;
  } else {
    CMemUnused *piece = hc->heap_hash[n / 8];
    if (piece) {
      hc->heap_hash[n / 8] = piece->next;
      u = (CMemUsed *)piece;
    } else {
      CMemUnused **link = &hc->malloc_free_lst;
      for (;;) {
        piece = *link;
        if (!piece) {
          CMemBlk *m = MemPagTaskAlloc((n + 16 * MEM_PAG_SIZE - 1) >> MEM_PAG_BITS, hc);
          if (!m)
            return NULL;
          // MemPagTaskAlloc may have moved small remainders to heap_hash.
          link = &hc->malloc_free_lst;
          piece = (CMemUnused *)(m + 1);
          piece->size = m->pags * MEM_PAG_SIZE - sizeof(CMemBlk);
          piece->next = *link;
          *link = piece;
        }
        if (piece->size == n) {
          *link = piece->next;
          u = (CMemUsed *)piece;
          break;
        }
        if (piece->size >= n + sizeof(*piece)) {
          piece->size -= n;
          u = (CMemUsed *)((U8 *)piece + piece->size);
          break;
        }
        link = &piece->next;
      }
    }
    liveStarts[pageOf(u)] |= startBit(u);
  }
  hc->used_u8s += n;
  u->hc = hc;
  u->start = sizeof(*u);
  u->size = n;
  u->requested = size;
  if (hc == heaplog_hc_watched && !logPause)
    HeapLogMAlloc((U8 *)u + u->start);
  return (U8 *)u + u->start;
}

static void Free(U8 *ptr) {
  CMemUsed *u = heapBase(ptr);
  if (!u)
    return;
  CHeapCtrl *hc = u->hc;
  U32 n = u->size;
  if (hc == heaplog_hc_watched && !logPause) {
    logPause = 1;
    HeapLogFree(ptr);
    logPause = 0;
  }
  hc->used_u8s -= n;
  if (n >= MEM_HEAP_HASH_SIZE) {
    MemPagTaskFree((CMemBlk *)u - 1, hc);
  } else {
    liveStarts[pageOf(u)] &= ~startBit(u);
    CMemUnused *piece = (CMemUnused *)u;
    piece->next = hc->heap_hash[n / 8];
    hc->heap_hash[n / 8] = piece;
  }
}

static void heapAlign(U8 *ptr, U8 *res, I64 size) {
  CMemUsed *u = heapBase(ptr);
  if (u->hc == heaplog_hc_watched && !logPause) {
    logPause = 1;
    HeapLogFree(ptr);
    logPause = 0;
  }
  u->start = (U32)res - (U32)u;
  u->requested = size;
  if (u->hc == heaplog_hc_watched && !logPause)
    HeapLogMAlloc(res);
}

// Non-heap input here must be a trusted NUL-terminated string from the
// compiler's literal table. Ordinary heap strings must terminate in bounds.
static I64 heapStringSize(U8 *ptr) {
  if ((U32)ptr - (U32)region.arena > sizeof region.arena)
    return StrLen(ptr) + 1;
  I64 limit = heapRemaining(ptr);
  for (I64 i = 0; i < limit; i++)
    if (!ptr[i])
      return i + 1;
  return -1;
}

#include "heapalloc.inc"
