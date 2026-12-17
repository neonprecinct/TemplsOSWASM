// V5.03 CDocBin.start..end is persisted verbatim (KernelA.HH).
// The preceding links and following data pointer are guest addresses.
#define GB(a) ((GDocBin *)GP(a))
#define DG_BIN_MAX 1024
#define DG_BIN_LIMIT (8 << 20)
enum { DG_BIN_HEADER = __builtin_offsetof(GDocBin, data) - __builtin_offsetof(GDocBin, num) };
_Static_assert(DG_BIN_HEADER == 16, "CDocBin disk record");

static Bool dgBinCheck(GDoc *doc) {
  GDocBin *head = &doc->bin_head;
  I64 prev = (U32)head, size = 0;
  U8 seen[DG_BIN_MAX + 1] = {0};
  for (I64 p = head->next; p != (U32)head;) {
    if ((U64)p > 0xffffffffU || MSize(GP(p)) != sizeof(GDocBin))
      return FALSE;
    GDocBin *b = GB(p);
    if (b->last != prev || !b->num || b->num > DG_BIN_MAX || seen[b->num]++ ||
        (U64)b->data > 0xffffffffU || MSize(GP(b->data)) < (b->size ? b->size : 1) ||
        (b->tag && ((U64)b->tag > 0xffffffffU || !MSize(GP(b->tag)))))
      return FALSE;
    if ((size += DG_BIN_HEADER + b->size) > DG_BIN_LIMIT)
      return FALSE;
    prev = p;
    p = b->next;
  }
  return prev == head->last;
}
static void dgBinRemove(GDocBin *b) {
  GB(b->last)->next = b->next;
  GB(b->next)->last = b->last;
  dgFree(b->tag);
  dgFree(b->data);
  Free((U8 *)b);
}
static void dgBinReset(GDoc *doc) {
  GDocBin *head = &doc->bin_head;
  while (head->next != (U32)head)
    dgBinRemove(GB(head->next));
}
// DocBinDel from Adam/DolDoc/DocBin.HC. Confirm membership before
// following a pointer that can also have been supplied by guest code.
static void dgBinDel(GDoc *doc, I64 addr) {
  if (!addr)
    return;
  for (GDocBin *b = GB(doc->bin_head.next); b != &doc->bin_head; b = GB(b->next))
    if ((U32)b == addr) {
      if (b->use_cnt && !--b->use_cnt)
        dgBinRemove(b);
      return;
    }
}
// Locate a literal BI= argument outside quoted text. Keep all other
// arguments and escaping exactly as the ISO spelled them.
static char *dgBinArg(char *cmd, int *num) {
  char *arg = NULL;
  int quoted = 0;
  for (char *p = cmd; *p; p++) {
    if (quoted && *p == '\\' && p[1]) {
      p++;
      continue;
    }
    if (*p == '"')
      quoted = !quoted;
    if (!quoted && *p == ',') {
      char *s = p + 1;
      while (*s == ' ')
        s++;
      if (s[0] != 'B' || s[1] != 'I' || s[2] != '=')
        continue;
      if (arg)
        return NULL;
      arg = s += 3;
      int n = 0;
      while (*s >= '0' && *s <= '9') {
        n = n * 10 + *s++ - '0';
        if (n > DG_BIN_MAX)
          return NULL;
      }
      if (!n || (*s && *s != ','))
        return NULL;
      *num = n;
    }
  }
  return arg;
}

// A copied entry owns its own bin, even when its source shares one. Check
// the incoming guest addresses and document limits before any queue change.
static Bool dgCopyableBin(GDoc *doc, GDocEntry *source) {
  if (MSize((U8 *)source) == sizeof(GDocEntryBase))
    return dgSeparator(source->type_u8, source->de_flags);
  I64 addr = source->bin_data;
  if (!(source->de_flags & DOCEF_HAS_BIN))
    return !addr;
  if (source->de_flags & DOCEF_BIN_PTR_LINK || (U64)addr > 0xffffffffU ||
      MSize(GP(addr)) != sizeof(GDocBin) || !doc->cur_bin_num ||
      doc->cur_bin_num > DG_BIN_MAX)
    return FALSE;
  GDocBin *b = GB(addr);
  if (!b->num || b->num != source->bin_num || !b->use_cnt || (U64)b->data > 0xffffffffU ||
      MSize(GP(b->data)) < (b->size ? b->size : 1))
    return FALSE;
  I64 size = DG_BIN_HEADER + (I64)b->size;
  for (GDocBin *p = GB(doc->bin_head.next); p != &doc->bin_head; p = GB(p->next)) {
    if (p->num == doc->cur_bin_num)
      return FALSE;
    size += DG_BIN_HEADER + p->size;
  }
  return size <= DG_BIN_LIMIT;
}
