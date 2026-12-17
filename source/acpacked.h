// The Bible and dictionary share ac.hash_table. Both the terminal and
// compiled HolyC functions see the ISO CHashAC fields, including 64-bit
// links. The first-byte index preserves bucket order and stays private.
#define CH_CURSOR 5
#define AC_FILLINS_NUM 10
typedef struct __attribute__((packed)) {
  U64 next, str;
  U32 type, use_cnt;
  I32 num;
  U32 hits;
} CHashAC;
typedef struct __attribute__((packed)) {
  I64 num_words;
  U64 hash_table, cur_word, flags, task;
  I64 partial_len, num_fillins, fillin_hits[11];
  U64 fillin_matches[11];
} ACState;
#define liveAC (*(ACState *)world.ac[0])
_Static_assert(sizeof(ACState) == sizeof world.ac[0] &&
                   __builtin_offsetof(ACState, fillin_matches) == OFF_ac_fillin_matches &&
                   sizeof(CHashAC) == 32,
               "packed completion layout");
static int alpha(int ch) {
  return (ch >= '0' && ch <= '9') || (upper(ch) >= 'A' && upper(ch) <= 'Z') || ch == '_';
}
// Boot and ACInit use the same compiled scanner. Also check table
// ownership and bucket links after the guest has been able to edit them.
static CHashAC *HashFind(U8 *w) {
  GTable *table = hashTableChecked(liveAC.hash_table);
  return (CHashAC *)taskFind(w, table, HTT_WORD, sizeof(CHashAC));
}
static void HashAdd(CHashAC *w) {
  guestHashAdd((GHash *)w, NULL, hashTableChecked(liveAC.hash_table));
}
static int MemCmp(U8 *a, U8 *b, int n) {
  while (n--)
    if (*a++ != *b++)
      return 1;
  return 0;
}
typedef struct {
  U32 address, next;
} ACIndexEntry;
static ACIndexEntry candidates[65536];
static U32 initial[256], indexTable;
// Include words added at run time by ACHashAdd or ACSingleFileAdd.
static void acBuildIndex(void) {
  U32 tail[256] = {0};
  U32 count = 0;
  memset(initial, 0, sizeof initial);
  indexTable = 0;
  GTable *table = hashTableChecked(liveAC.hash_table);
  if (!table)
    return;
  U64 *body = (U64 *)(U32)table->body;
  for (I64 i = 0; i <= table->mask; i++) {
    ChainWalk walk = {0};
    for (U64 ptr = body[i]; ptr;) {
      GHash *entry = checkedHash(ptr, HASH_BASE);
      if (!entry || !stepChain(&walk, ptr))
        return;
      if ((entry->type & HTT_WORD) && count + 1 < ITEMS(candidates)) {
        U8 first = (U8)*literal(entry->str);
        if (memoryFault)
          return;
        candidates[++count] = (ACIndexEntry){ptr, 0};
        if (tail[first])
          candidates[tail[first]].next = count;
        else
          initial[first] = count;
        tail[first] = count;
      }
      ptr = entry->next;
    }
  }
  indexTable = (U32)table;
  acReindex = 0;
}
static CHashAC *acEntry(U64 addr) {
  if (!addr || addr > 0xffffffffU || MSize((U8 *)(U32)addr) < sizeof(CHashAC))
    return NULL;
  CHashAC *e = (CHashAC *)(U32)addr;
  if (!(e->type & HTT_WORD) || !e->str)
    return NULL;
  return e;
}
#define ac liveAC
#include "ac.inc"
#undef ac
