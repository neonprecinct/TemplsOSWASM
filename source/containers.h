// KernelA's pointer fields are always 64 bits, including in user classes
// derived from CQue and CHash. Never narrow an unchecked offset to Wasm32.
#include "containersconstants.inc"
#define GPACK __attribute__((packed))
typedef struct GPACK {
  U64 next;
} GLink;
typedef struct GPACK {
  U64 next, last;
} GQueue;
typedef struct GPACK {
  U64 next, last;
  I64 total_cnt, node_cnt, min_idx;
  U8 body[QUE_VECT_U8_CNT];
} GVector;
typedef struct GPACK {
  U64 buf;
  I64 mask, in_ptr, out_ptr;
} GFifo;
typedef struct GPACK {
  U64 next;
  I64 mask, locked_flags;
  U64 body;
} GTable;
typedef struct GPACK {
  U64 next, str;
  U32 type, use_cnt;
  union {
    struct GPACK {
      I64 user_data0, user_data1, user_data2;
    };
    struct GPACK {
      U64 src_link, idx, dbg_info, import_name, ie_lst, data, sub_idx;
      I64 cnt;
    };
  };
} GHash;
#define HASH_BASE __builtin_offsetof(GHash, user_data0)
#define HASH_GENERIC __builtin_offsetof(GHash, import_name)
_Static_assert(sizeof(GQueue) == 16 && sizeof(GVector) == 552 && sizeof(GFifo) == 32,
               "queue ABI");
_Static_assert(sizeof(GTable) == 32 && sizeof(GHash) == 88 && HASH_BASE == 24 &&
                   HASH_GENERIC == 48,
               "hash ABI");
static Bool validOwned(U64 address, U32 bytes) {
  if (address > 0xffffffffU || MSize((U8 *)(U32)address) < bytes) {
    memoryFault = 1;
    return FALSE;
  }
  return TRUE;
}
// Brent's cycle detector needs constant space. Broken lists fail validation
// before any nodes are freed, copied or linked into another list.
typedef struct {
  U64 anchor;
  U32 distance, limit;
} ChainWalk;
static Bool stepChain(ChainWalk *w, U64 p) {
  if (!p)
    return TRUE;
  if (p == w->anchor) {
    memoryFault = 1;
    return FALSE;
  }
  if (w->distance == w->limit) {
    w->anchor = p;
    w->distance = 0;
    w->limit = w->limit ? 2 * w->limit : 1;
  }
  ++w->distance;
  return TRUE;
}
static GLink *checkedChain(I64 p, Bool owned) {
  GLink *first = (GLink *)(U32)p;
  ChainWalk w = {0};
  while (p) {
    GLink *node = (GLink *)checked(p, sizeof(GLink), 0);
    if (!node || !stepChain(&w, p) || (owned && !validOwned(p, sizeof(GLink))))
      return NULL;
    p = node->next;
  }
  return first;
}

// Wasm implementations of QueInit, QueIns, QueInsRev and QueRem intrinsics.
static void queueInit(void *node) {
  GQueue *n = node;
  n->last = n->next = (U32)n;
}
static void queueIns(void *node, void *pred) {
  GQueue *n = node, *p = pred, *s = (GQueue *)(U32)p->next;
  n->last = (U32)p;
  n->next = (U32)s;
  p->next = s->last = (U32)n;
}
static void queueRem(void *node) {
  GQueue *n = node, *p = (GQueue *)(U32)n->last, *s = (GQueue *)(U32)n->next;
  p->next = (U32)s;
  s->last = (U32)p;
}
static GQueue *queueNode(U64 address) {
  return (GQueue *)checked(address, sizeof(GQueue), 1);
}
static GQueue *queueNeighbors(U64 address) {
  GQueue *n = queueNode(address);
  if (!n)
    return NULL;
  GQueue *p = queueNode(n->last), *s = queueNode(n->next);
  if (!p || !s || p->next != address || s->last != address) {
    memoryFault = 1;
    return NULL;
  }
  return n;
}
static GQueue *queueInsertionPoint(I64 a, I64 b, Bool reverse) {
  GQueue *entry = queueNode(a), *ref = queueNeighbors(b);
  if (!entry || !ref)
    return 0;
  GQueue *pred = reverse ? (GQueue *)(U32)ref->last : ref;
  if (overlaps(a, 16, (U32)pred, 16) || overlaps(a, 16, pred->next, 16)) {
    memoryFault = 1;
    return 0;
  }
  return pred;
}
static I64 queueInsert(I64 a, I64 b, Bool reverse) {
  GQueue *pred=queueInsertionPoint(a,b,reverse);
  if (pred) queueIns((U8 *)(U32)a, pred);
  return 0;
}
// A chain with consistent backlinks can only cycle at the start. Validate
// the head separately since QueDel leaves the sentinel in the caller's hands.
static GQueue *queueChecked(U64 address, Bool freeMembers, Bool copyHead) {
  GQueue *head = queueNode(address);
  if (!head || (copyHead && !validOwned(address, 16)))
    return NULL;
  U64 prev = address;
  for (U64 cur = head->next; cur != address;) {
    GQueue *q = queueNode(cur);
    if (!q || q->last != prev || (freeMembers && !validOwned(cur, 16))) {
      memoryFault = 1;
      return NULL;
    }
    prev = cur;
    cur = q->next;
  }
  if (head->last != prev) {
    memoryFault = 1;
    return NULL;
  }
  return head;
}
static GVector *vectorNode(U64 address) {
  if (!validOwned(address, sizeof(GVector)))
    return NULL;
  GVector *n = (GVector *)(U32)address;
  if ((U64)n->node_cnt > QUE_VECT_U8_CNT) {
    memoryFault = 1;
    return NULL;
  }
  return n;
}
// Append checks are O(1). For existing indexes the lowered ISO traversal
// validates each subsequent page and enforces a full page before advancing.
static GVector *vectorChecked(U64 address) {
  GVector *v = vectorNode(address);
  if (!v || !queueNeighbors(address))
    return NULL;
  GVector *tail = vectorNode(v->last);
  if (!tail)
    return NULL;
  if ((U64)v->total_cnt > sizeof region.arena ||
      (v == tail ? v->node_cnt != v->total_cnt
                 : v->node_cnt != QUE_VECT_U8_CNT || v->total_cnt < QUE_VECT_U8_CNT ||
                       (v->total_cnt - tail->node_cnt) % QUE_VECT_U8_CNT)) {
    memoryFault = 1;
    return NULL;
  }
  return v;
}
static Bool powerOfTwoSize(I64 n, U32 width) {
  return n > 0 && (U64)n <= sizeof region.arena / width && !(n & (n - 1));
}
static GFifo *fifoChecked(U64 address, U32 width) {
  if (!validOwned(address, sizeof(GFifo)))
    return NULL;
  GFifo *f = (GFifo *)(U32)address;
  if ((U64)f->mask >= sizeof region.arena / width || !powerOfTwoSize(f->mask + 1, width) ||
      (U64)f->in_ptr > f->mask || (U64)f->out_ptr > f->mask || f->buf == address ||
      !validOwned(f->buf, (f->mask + 1) * width)) {
    memoryFault = 1;
    return NULL;
  }
  return f;
}

#include "containers.inc"

static int acReindex;
// Both completion and prompt-side
// hash tables and entries follow the public 5.03 ABI, with 8-byte links.
static GTable *taskTables[HEAP_SLOTS];
static GTable *currentTable(void);
static GTable *hashTableChecked(U64 a) {
  if (!validOwned(a, sizeof(GTable)))
    return NULL;
  GTable *t = (GTable *)(U32)a;
  if ((U64)t->mask >= sizeof region.arena / 8 || !powerOfTwoSize(t->mask + 1, 8) || t->body == a ||
      !validOwned(t->body, (t->mask + 1) * 8)) {
    memoryFault = 1;
    return NULL;
  }
  return t;
}
static GTable *guestTable(U64 a) { return a ? hashTableChecked(a) : currentTable(); }
static GHash *checkedHash(U64 a, U32 size) {
  if (!a)
    return NULL;
  if (!validOwned(a, size))
    return NULL;
  return (GHash *)(U32)a;
}
// KHashA SYS_HASH_STR shifts with carry, adds the next byte, then folds
// the high bits with the carry from the shift by sixteen.
static U64 HashStr(U8 *s) {
  U64 v = 0;
  if (s)
    while (*s)
      v = ((v << 1) | (v >> 63)) + *s++;
  return v + (v >> 16) + ((v >> 15) & 1);
}
static U64 *HashBucketFind(U8 *s, GTable *table) {
  if (!table)
    return NULL;
  return (U64 *)(U32)table->body + (HashStr(s) & table->mask);
}
static GHash *guestHashLookup(U8 *name, GTable *table, U32 mask, I64 instance, Bool single,
                              U64 **slot) {
  if (!name || !table || instance < 1 || memoryFault)
    return NULL;
  U64 h = HashStr(name);
  ChainWalk tables = {0};
  while (table && stepChain(&tables, (U32)table)) {
    U64 *link = (U64 *)(U32)table->body + (h & table->mask);
    ChainWalk entries = {0};
    while (*link) {
      GHash *item = checkedHash(*link, HASH_BASE);
      if (!item || !stepChain(&entries, *link))
        return NULL;
      if ((item->type & mask) && !StrCmp(name, (U8 *)literal(item->str)) && !memoryFault &&
          !--instance) {
        item->use_cnt++;
        if (slot)
          *slot = link;
        return item;
      }
      if (memoryFault)
        return NULL;
      link = (U64 *)item;
    }
    if (single || !table->next)
      break;
    table = hashTableChecked(table->next);
  }
  return NULL;
}
static GHash *taskFind(U8 *name, GTable *table, U32 mask, int size) {
  GHash *p = guestHashLookup(name, table, mask, 1, FALSE, NULL);
  return checkedHash((U32)p, size);
}
static Bool guestHashAdd(GHash *entry, GHash *after, GTable *table) {
  if (!table || !entry || memoryFault)
    return FALSE;
  U64 *link = HashBucketFind((U8 *)literal(entry->str), table);
  if (memoryFault)
    return FALSE;
  if (after) {
    ChainWalk walk = {0};
    while (*link && *link != (U32)after) {
      GHash *h = checkedHash(*link, HASH_BASE);
      if (!h || !stepChain(&walk, *link))
        return FALSE;
      link = (U64 *)h;
    }
    if (!*link)
      return FALSE;
    link = (U64 *)after;
  }
  if (*link == (U32)entry || entry == after)
    return FALSE;
  entry->next = *link;
  *link = (U32)entry;
  if (entry->type&HTT_WORD) acReindex=1;
  return TRUE;
}
static void guestFree(U64 address) {
  if (address && address <= 0xffffffffU)
    Free((U8 *)(U32)address);
}
static void HashDel(GHash *);
static Bool HashRemDel(GHash *entry, GTable *table, I64 instance) {
  if (!entry || !table)
    return FALSE;
  U64 *slot = NULL;
  GHash *match = guestHashLookup((U8 *)literal(entry->str), table,
                                 entry->type & ~HTG_FLAGS_MASK, instance, TRUE, &slot);
  if (match != entry)
    return FALSE;
  *slot = entry->next;
  if (entry->type&HTT_WORD) acReindex=1;
  HashDel(entry);
  return TRUE;
}
#include "containershash.inc"

static GTable *compiledSymbols(void);
// CInit runs once while Adam owns the shared compiler symbol table.
// Publish its DefineLstLoad entries alongside the AOT symbols so that
// new terminal tables inherit them without sharing private definitions.
static GTable *compilerDefinitions;
static GTable *currentTable(void) {
  if (compilerDefinitions) return compilerDefinitions;
  CHeapCtrl *hc = taskHeap(Fs);
  if (!hc)
    return NULL;
  GTable **tab = taskTables + (hc - taskHeaps);
  if (!*tab) {
    *tab = HashTableNew(TASK_HASH_TABLE_SIZE, Fs);
    if (!*tab)
      return NULL;
    SysDefinesLoad();
    (*tab)->next = (U32)compiledSymbols();
  }
  return hashTableChecked((U32)*tab);
}
#undef GPACK

static U32 guestHashTable(void) {
  CTask *saved = Fs;
  if (Fs == &program)
    Fs = sys_focus_task;
  GTable *t = currentTable();
  Fs = saved;
  return (U32)t;
}
