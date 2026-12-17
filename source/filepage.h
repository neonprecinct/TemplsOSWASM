#define FM_ENTRY(a) ((GDocEntry *)(U32)(a))
// The original File Manager writes TR and MU entries with back-pointers
// into its CDirEntry tree. These are temporary row indices, never owners.
typedef struct {
  GDocEntry *e;
  GfEntry *file;
  int depth;
} FMRow;
static FMRow fmRows[32768];
static int fmRowCount, fmCursor, fmFirstY, fmFirst, fmHeight;
static GDoc *fmOwner;
static Bool fmCollect(GDoc *doc) {
  fmCursor = -1;
  fmRowCount = 0;
  if (!doc)
    return FALSE;
  for (GDocEntry *e = FM_ENTRY(doc->head.next); e != FM_ENTRY(doc); e = FM_ENTRY(e->next)) {
    if (e->type_u8 != DOCT_TREE && e->type_u8 != DOCT_MENU_VAL)
      continue;
    GfEntry *file = gfNode(e->user_data);
    if (!file || file->data_hi || file->user_data != (U8 *)e || file->name_hi ||
        file->parent_hi)
      return FALSE;
    int depth = 0;
    Bool hidden = FALSE;
    for (GfEntry *p = file->parent; p; p = p->parent) {
      if (!gfNode((U32)p) || p->data_hi || p->parent_hi || ++depth > 128)
        return FALSE;
      GDocEntry *parent = dgEntry((U32)p->user_data);
      if (!parent || parent->type_u8 != DOCT_TREE || parent->user_data != (U32)p)
        return FALSE;
      if (parent->de_flags & DOCEF_CHECKED_COLLAPSED) {
        hidden = TRUE;
        break;
      }
    }
    if (hidden)
      continue;
    if (fmRowCount >= ITEMS(fmRows))
      return FALSE;
    if (doc->cur_entry == (U32)e)
      fmCursor = fmRowCount;
    fmRows[fmRowCount++] = (FMRow){e, file, depth};
  }
  if (!fmRowCount)
    return FALSE;
  if (fmCursor < 0) {
    fmCursor = 0;
    doc->cur_entry = (U32)fmRows[0].e;
  }
  return TRUE;
}
static void fmLine(char *s, int max) {
  int n = StrLen(s);
  if (n > max && max >= 4) {
    puts1("...");
    s += n - max + 3;
    max -= 3;
  }
  while (max-- > 0 && *s)
    RawPutChar((U8)*s++);
  RawPutChar(10);
}
static void fmPage(GDoc *doc, I64 origin) {
  Bool keep = fmOwner == doc;
  fmOwner = NULL;
  if (origin == -1)
    return;
  if (!fmCollect(doc) || origin < 0 || origin > Fs->put_doc->n) {
    memoryFault = 1;
    return;
  }
  formPaint(doc, origin, TRUE);
  int width = Fs->win_width - 1, saved = ink;
  CDoc *term = Fs->put_doc;
  if (width < 8 || Fs->win_height < 6)
    return;
  char *title = "File Manager";
  for (GDocEntry *e = FM_ENTRY(doc->head.next); e != FM_ENTRY(doc); e = FM_ENTRY(e->next))
    if (e->type_u8 == DOCT_TEXT && e->tag) {
      title = literal(e->tag);
      break;
    }
  Bool archive = doc->desc == 0x776569564f5349ULL; // 'ISOView'
  ink = 5;
  // The title reports the manager's private clipboard. FMRebuildDoc
  // clears it together with the old CDirEntry tree.
  GDoc *clip = dgCheck(getWorld(world.sys_clip_doc, 8), 0);
  GDocEntry *first = clip && clip->head.next != (U32)clip ? FM_ENTRY(clip->head.next) : NULL;
  GfEntry *source = first ? gfValidate(first->user_data, 1) : NULL;
  if (!archive && source && source->full_name && width >= StrLen(title) + 18) {
    puts1(title);
    ink = 2;
    puts1("  Clip: ");
    fmLine(first->next == (U32)clip ? literal((U32)source->full_name) : "Multiple",
           width - StrLen(title) - 8);
  } else if (!archive && width >= StrLen(title) + 38) {
    puts1(title);
    ink = 2;
    fmLine("   Ctrl-F find  F3 next  Shift-F3 prev", width - StrLen(title));
  } else
    fmLine(title, width);
  ink = 1;
  fmLine(literal((U32)fmRows[fmCursor].file->full_name), width);
  int firstY = layout(term, Fs->win_width, 0, NULL);
  fmHeight = ClampI64(Fs->win_height - 5, 1, 120);
  if (!keep)
    fmFirst = fmCursor - fmHeight / 2;
  if (fmFirst > fmCursor)
    fmFirst = fmCursor;
  if (fmFirst + fmHeight <= fmCursor)
    fmFirst = fmCursor - fmHeight + 1;
  fmFirst = ClampI64(fmFirst, 0, fmRowCount > fmHeight ? fmRowCount - fmHeight : 0);
  int n = 0;
  for (int i = fmFirst; i < fmRowCount && n < fmHeight && term->n < DOC_SIZE - 1024;
       i++, n++) {
    FMRow row = fmRows[i];
    Bool dir = row.e->type_u8 == DOCT_TREE;
    ink = i == fmCursor ? 4 : dir ? 1 : 0;
    if (row.e->type & (1U << ATTRf_SEL))
      ink |= UNDERLINE;
    RawPutChar(i == fmCursor ? '>' : ' ');
    int pad = ClampI64(row.depth * 2, 0, width - 8);
    for (int p = 0; p < pad; p++)
      RawPutChar(' ');
    if (dir)
      puts1(row.e->de_flags & DOCEF_CHECKED_COLLAPSED ? "[+] " : "[-] ");
    else
      puts1("    ");
    fmLine(row.depth ? row.file->name : literal((U32)row.file->full_name), width - pad - 5);
  }
  ink = 2;
  fmLine(archive ? (width >= 55 ? "Space/Enter open or extract to current folder   Esc back"
                                 : "Enter extract   Esc back")
               : width >= 72
             ? "Space open Enter menu N new C copy M merge Z/U zip F1 help F5 run Esc"
         : width >= 39 ? "Space  Enter menu  Ctrl-F find F3 Esc"
                       : "Space  F1  Esc",
         width);
  ink = saved;
  int last = layout(term, Fs->win_width, 0, NULL) + Fs->used / Fs->win_width;
  int skip = last - Fs->win_height + 1;
  fmFirstY = firstY - (skip > 0 ? skip : 0);
  if (J.drawOwner == taskPtr(Fs))
    J.modalStart = origin + 1;
  fmOwner = doc;
}
static Bool fmHit(GDoc *doc, I64 x, I64 y) {
  if (!doc || doc != fmOwner || x < 0 || y < 0 || x >= Fs->win_width * 8 ||
      y >= Fs->win_height * 8)
    return FALSE;
  int row = y / 8 - fmFirstY;
  if (row < 0 || row >= fmHeight || !fmCollect(doc) || fmFirst + row >= fmRowCount)
    return FALSE;
  doc->cur_entry = (U32)fmRows[fmFirst + row].e;
  return TRUE;
}
static void fmMove(GDoc *doc, I64 scan) {
  if (!fmCollect(doc))
    return;
  FMRow row = fmRows[fmCursor];
  Bool dir = row.e->type_u8 == DOCT_TREE;
  Bool collapsed = !!(row.e->de_flags & DOCEF_CHECKED_COLLAPSED);
  int next = fmCursor;
  switch (scan & 255) {
  case FMP_SC_HOME:
    next = 0;
    break;
  case FMP_SC_END:
    next = fmRowCount - 1;
    break;
  case FMP_SC_CURSOR_UP:
    next--;
    break;
  case FMP_SC_CURSOR_DOWN:
    next++;
    break;
  case FMP_SC_PAGE_UP:
    next -= fmHeight;
    break;
  case FMP_SC_PAGE_DOWN:
    next += fmHeight;
    break;
  case FMP_SC_CURSOR_LEFT:
    if (dir && !collapsed)
      row.e->de_flags |= DOCEF_CHECKED_COLLAPSED;
    else if (row.file->parent)
      doc->cur_entry = (U32)row.file->parent->user_data;
    return;
  case FMP_SC_CURSOR_RIGHT:
    if (dir && collapsed)
      row.e->de_flags &= ~DOCEF_CHECKED_COLLAPSED;
    else if (dir && row.file->sub && next + 1 < fmRowCount)
      next++;
    break;
  default:
    return;
  }
  next = ClampI64(next, 0, fmRowCount - 1);
  if (scan & (1 << FMP_SCf_SHIFT))
    for (int i = fmCursor; i != next; i += i < next ? 1 : -1)
      fmRows[i].e->type |= 1U << ATTRf_SEL;
  doc->cur_entry = (U32)fmRows[next].e;
}
#undef FM_ENTRY
