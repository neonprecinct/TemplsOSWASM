// Text documents owned by task heaps. Guest fields have the HolyC ABI even
// where pointers are four bytes in the code generated for the browser.
#include "docguestabi.inc"
#define GP(a) ((U8 *)(U32)(a))
#define GE(a) ((GDocEntry *)(U32)(a))

static CTask *dgTask(I64 p) {
  for (int j = 0; j < ITEMS(world.tasks); j++)
    if (p == (U32)world.tasks[j])
      return &tasks[j];
  return NULL;
}
static CTask *dgOwner(GDoc *d) { return dgTask(d->mem_task); }
static I64 dgSize(I64 p) { return (U64)p <= 0xffffffffU ? MSize2(GP(p)) : 0; }
static void dgFree(I64 p) {
  if ((U64)p <= 0xffffffffU)
    Free(GP(p));
}
// DocEntryNewBase allocates the packed prefix. A hard newline in a
// bulk text file owns no optional pointer or command fields. Keep full
// slots for live commands and entries an editor can change into widgets.
static GDoc *dgPlainInput;
static Bool dgSeparator(U8 type, I64 flags) {
  return type == DOCT_NEW_LINE &&
         !(flags & ~(DOCEF_SKIP | DOCEF_SKIP_IN_FORM | DOCEF_FILTER_SKIP |
                     DOCEF_HIGHLIGHT | DOCEF_WORD_WRAP | (I64)DOCF_BLINK |
                     (I64)DOCF_INVERT | (I64)DOCF_UNDERLINE));
}
static GDocEntry *dgEntry(I64 p) {
  if ((U64)p > 0xffffffffU) return NULL;
  I64 size = MSize(GP(p));
  if (size >= sizeof(GDocEntry)) return GE(p);
  return size == sizeof(GDocEntryBase) && dgSeparator(GE(p)->type_u8, GE(p)->de_flags)
             ? GE(p) : NULL;
}
#include "docbins.h"
#define GU(a) ((GDocUndo *)GP(a))
// Validate the undo chain before an operation can free or follow its items.
// The source temporarily detaches this chain around DocRst, so undo_cnt
// is recomputed by DocUndoCntSet instead of being a validation input.
static Bool dgUndoCheck(GDoc *doc) {
  I64 head = (U32)&doc->undo_head, prev = head;
  for (I64 p = doc->undo_head.next; p != head;) {
    if ((U64)p > 0xffffffffU || MSize(GP(p)) != sizeof(GDocUndo)) return FALSE;
    GDocUndo *u = GU(p);
    if (u->last != prev || (U64)u->body > 0xffffffffU ||
        (U64)u->size >= MSize(GP(u->body))) return FALSE;
    prev = p;
    p = u->next;
  }
  return prev == doc->undo_head.last;
}
// Validate the circular queue once per operation before traversing it. The
// expected predecessor also catches cycles that omit the head sentinel.
// Sort and other queue clients can temporarily detach the current entry.
// Deleting a different node compares the cursor without dereferencing it.
// Keep validating the target membership and both links on every node.
static GDoc *dgCheckQueue(I64 p, I64 needle, int requireCursor) {
  GDoc *doc = (GDoc *)GP(p);
  if ((U64)p > 0xffffffffU || MSize(GP(p)) != sizeof(GDoc) ||
      doc->doc_signature != DOC_SIGNATURE_VAL || !dgOwner(doc))
    return NULL;
  I64 prev = p;
  int cursor = doc->cur_entry == p, found = !needle || needle == p;
  if (doc->head.type_u8 != DOCT_ERROR || !dgBinCheck(doc) || !dgUndoCheck(doc))
    return NULL;
  for (I64 i = doc->head.next; i != p;) {
    GDocEntry *e = dgEntry(i);
    if (!e || e->last != prev || e->type_u8 >= DOCT_TYPES_NUM)
      return NULL;
    if (i == doc->cur_entry)
      cursor = 1;
    if (i == needle)
      found = 1;
    prev = i;
    i = e->next;
  }
  return (!requireCursor || cursor) && found && prev == doc->head.last ? doc : NULL;
}
static GDoc *dgCheck(I64 p, I64 needle) { return dgCheckQueue(p, needle, 1); }
static void dgInsert(GDocEntry *e, GDocEntry *prev) {
  e->last = (U32)prev;
  e->next = prev->next;
  GE(e->next)->last = (U32)e;
  prev->next = (U32)e;
}
static void dgRemove(GDocEntry *e) {
  GE(e->last)->next = e->next;
  GE(e->next)->last = e->last;
}
static GDoc *dgTaskDoc(I64 task, int field);
static GDocEntry *GDocPutS(GDoc *doc, char *text);
static void formArgs(GDocEntry *e, char *cmd, CTask *owner);
static U64 dgSquare(U64 v) { return v * v; }
static U8 *dgClone(I64 p, CTask *t) {
  return (U64)p <= 0xffffffffU ? MAllocIdent(GP(p), t) : NULL;
}
// DocHighlight carries these four V5.03 settings between spans.
// Geometry and text attributes are owned by the layout pass.
static void dgLexState(GDocSettings *dest, const GDocSettings *source) {
  dest->state = source->state;
  dest->comment_depth = source->comment_depth;
  dest->paren_depth = source->paren_depth;
  dest->brace_depth = source->brace_depth;
}
#include "docguestcode.inc"

static GDoc *dgTaskDoc(I64 task, int field) {
  U8 *p = GP(task);
  I64 addr = getWorld(p + field, 8);
  if (addr)
    return dgCheck(addr, 0);
  GDoc *doc = GDocNew(NULL, task);
  if (!doc)
    return NULL;
  if (field == OFF_tasks_border_doc)
    putWorld(p + field, (U32)doc, 8);
  else {
    putWorld(p + OFF_tasks_put_doc, (U32)doc, 8);
    putWorld(p + OFF_tasks_display_doc, (U32)doc, 8);
  }
  return doc;
}
static int dgOutput(GDoc *doc) {
  U8 *p = guestTask();
  return doc && p && getWorld(p + OFF_tasks_put_doc, 8) == (U32)doc;
}
// Synchronous DolDoc callers have no continuation for arbitrary tag
// callbacks. Only use the normal ISO layout path on a checked queue.
// Modal forms and the editor keep entry pointers across key waits.
// Their paint loop must retain those entries during synchronous updates.
static Bool dgSyncLayout(GDoc *doc) {
  if (dgOutput(doc) || (doc->flags & (DOCF_FORM | DOCF_ALLOW_UNDO)))
    return FALSE;
  if ((doc->flags & DOCF_NO_CURSOR) &&
      (doc->flags & (DOCF_PLAIN_TEXT | DOCF_PLAIN_TEXT_TABS)))
    return FALSE;
  for (GDocEntry *e = GE(doc->head.next); e != GE(doc); e = GE(e->next))
    if ((e->de_flags & DOCEF_TAG_CB) && e->tag_cb)
      return FALSE;
  return TRUE;
}
// The form loop retains field pointers across waits. For long documents
// containing only ordinary text and separators the checked linear sweep
// avoids per-character service calls. Always defer markup and callbacks
// to the linked editor, even in a file that started out as plain text.
static Bool dgBulkLayout(GDoc *doc,I64 mode) {
  // Mode zero retains the editor's bulk pass. Mounted DocRecalc passes
  // 1 + its original mode so only long, plain, non-display work qualifies.
  int count=0;
  if (mode && ((U64)mode>2 || !(doc->flags&DOCF_NO_CURSOR) ||
      !(doc->flags&(DOCF_PLAIN_TEXT|DOCF_PLAIN_TEXT_TABS)) ||
      (doc->flags&(DOCF_FORM|DOCF_ALLOW_UNDO)) || dgOutput(doc) ||
      ((doc->locked_flags&(1LL<<DOClf_LOCKED)) && doc->owning_task!=(U32)guestTask())))
    return FALSE;
  if (!(doc->flags & DOCF_FORM)) {
    for (GDocEntry *e = GE(doc->head.next); e != GE(doc); e = GE(e->next)) {
      count++;
      if ((e->type_u8 != DOCT_TEXT && e->type_u8 != DOCT_TAB && e->type_u8 != DOCT_NEW_LINE) ||
          (e->de_flags & (DOCEF_TAG_CB | DOCEF_DEFINE | DOCEF_LST)))
        return FALSE;
    }
  }
  if (mode && count<4096) return FALSE;
  return GDocRecalc(doc, mode==2);
}
// Each DocPrint may append a single new line to a very long document.
// For both detached files and terminals, when the cursor is the sentinel
// GDocInsEntry only uses the tail. Check both sentinel links in O(1).
// Any operation walking the queue still checks the complete chain.
static GDoc *dgAppendTarget(I64 addr) {
  U8 *task = guestTask();
  I64 current = addr ? addr : task ? getWorld(task + OFF_tasks_put_doc, 8) : 0;
  if (!current)
    return GDocPut(0);
  GDoc *doc = (GDoc *)GP(current);
  if ((U64)current > 0xffffffffU || MSize(GP(current)) != sizeof(GDoc) ||
      doc->doc_signature != DOC_SIGNATURE_VAL || !dgOwner(doc))
    return NULL;
  if (doc->cur_entry != current)
    return dgCheck(current, 0);
  if (doc->head.type_u8 != DOCT_ERROR || !dgBinCheck(doc) || !dgUndoCheck(doc))
    return NULL;
  if (doc->head.next == current || doc->head.last == current)
    return doc->head.next == doc->head.last ? doc : NULL;
  GDocEntry *first = dgEntry(doc->head.next), *last = dgEntry(doc->head.last);
  return first && last && first->last == current && last->next == current &&
      first->type_u8 < DOCT_TYPES_NUM && last->type_u8 < DOCT_TYPES_NUM ? doc : NULL;
}
// After a guest DocClear the remaining writes of this command belong
// to that output document. GDocPutS sends each entry to the screen too.
static void clearDocOutput(GDoc *doc) {
  clear();
  U8 attr = guestTask()[OFF_tasks_text_attr];
  J.outputDoc = (U32)doc;
  J.outputStyle = (DdOutput){.settings={attr,attr}};
}
static void outputString(U8 *text) {
  GDoc *doc = (GDoc *)J.outputDoc;
  if (doc && dgOutput(doc) && MSize((U8 *)doc) == sizeof(GDoc) &&
      doc->doc_signature == DOC_SIGNATURE_VAL)
    GDocPutS(doc, (char *)text);
  else
    dol((char *)text);
}
static I64 printDocVector(I64 addr, U8 *fmt, I64 count, I64 *args, Bool atomic) {
  GDoc *doc = dgAppendTarget(addr);
  if (!doc)
    return 0;
  if (atomic) {
    GDocPrintAtomic(doc, fmt, count, args);
    return 0;
  }
  return (U32)GDocPrint(doc, fmt, count, args);
}
static void dgForget(GDoc *doc) {
  if (J.outputDoc == (U32)doc)
    J.outputDoc = 0;
  for (int i = 0; i < ITEMS(world.tasks); i++) {
    int off[] = {OFF_tasks_put_doc, OFF_tasks_display_doc, OFF_tasks_border_doc};
    for (int j = 0; j < 3; j++) {
      U8 *p = world.tasks[i] + off[j];
      if (getWorld(p, 8) == (U32)doc)
        putWorld(p, 0, 8);
    }
  }
}
static int dgStop(GDoc *doc, int ch) {
  return !ch || ch == 10 || ch == 13 || (ch == 5 && !(doc->flags & DOCF_NO_CURSOR)) ||
         (ch == 9 && !(doc->flags & DOCF_PLAIN_TEXT_TABS)) ||
         (ch == '$' && !(doc->flags & (DOCF_PLAIN_TEXT_TABS | DOCF_PLAIN_TEXT)));
}
#include "docguestparse.inc"
#include "docspell.h"

static GDocEntry *GDocPutS(GDoc *doc, char *text) {
  if (!doc || !text || memoryFault)
    return NULL;
  int n = StrLen(text);
  if (n >= sizeof(ddBuffer)) {
    memoryFault = 1;
    return NULL;
  }
  dd.head.next = dd.head.last = dd.cur_entry = &dd.head;
  dd.head.type = DOCT_ERROR;
  dd.full = dd.cur_col = dd.size = dd.count = 0;
  dd.flags = 0;
  dd.plain = doc->flags & (DOCF_PLAIN_TEXT | DOCF_PLAIN_TEXT_TABS);
  int k = 0;
  for (int i = 0; i < n; i++)
    if (text[i] != 5 || !(doc->flags & DOCF_NO_CURSOR))
      ddBuffer[k++] = text[i];
  ddBuffer[k] = 0;
  DdEntry *last = dgParse(&dd, ddBuffer, doc);
  if (dd.full) {
    memoryFault = 1;
    return NULL;
  }
  GDocEntry *res = NULL;
  ddInline.count = ddInline.next = 0;
  ddInline.nfields = ddInline.field = 0;
  CTask *owner = dgOwner(doc);
  for (DdEntry *e = dd.head.next; e != &dd.head; e = e->next) {
    char *cmd = e->command; // DocSave retains the original spelling.
    GDocEntry *entry;
    if (cmd) {
      I64 l = StrLen(cmd) + 1;
      entry = (GDocEntry *)CAlloc(sizeof(GDocEntry) + l + dgExtra(e), owner);
      if (!entry) {
        memoryFault = 1;
        break;
      }
      memcpy(entry + 1, cmd, l);
      entry->type = e->type;
      entry->de_flags = e->de_flags;
      entry->attr = e->attr;
      if (e->type_u8 == DOCT_CURSOR_MOVEMENT)
        entry->cursor_y_offset = e->cursor_y_offset;
      dgKeep(e, (U8 *)(entry + 1) + l);
      formArgs(entry, cmd, owner);
      if (entry->de_flags & DOCEF_HAS_BIN) {
        int num = 0;
        if (dgBinArg(cmd, &num))
          entry->bin_num = num;
      }
    } else
      entry = GDocEntryNewBase(doc, e->type | (doc->settings_head.dft_text_attr << 8),
                               e->de_flags, 0, 0, 0);
    if (!entry) {
      memoryFault = 1;
      break;
    }
    if (e->tag) {
      // PrsDollarCmd reserves three indicator bytes for a tree, four
      // for a check box. DocRecalc updates these prefixes in place and
      // Doc2PlainText removes them when saving a changed command.
      Bool check = entry->type_u8 == DOCT_CHECK_BOX;
      if (check || (entry->de_flags & DOCEF_TREE)) {
        Bool on = (entry->de_flags & DOCEF_CHECKED_COLLAPSED) != 0;
        int offset = check ? 4 : 3;
        char *tag = (char *)MAlloc(StrLen(e->tag) + offset + 1, owner);
        if (tag) {
          StrCpy(tag, check ? (on ? "[X] " : "[ ] ") : (on ? "+] " : "-] "));
          StrCpy(tag + offset, e->tag);
        }
        entry->raw_type = check ? RT_I8 : RT_I64;
        entry->tag = (U32)tag;
        entry->min_col = 1;
      } else
        entry->tag = (U32)StrNew((U8 *)e->tag, owner);
      entry->de_flags |= DOCEF_TAG;
      entry->max_col = StrLen(e->tag);
    }
    if (e->aux_str) {
      entry->aux_str = (U32)StrNew((U8 *)e->aux_str, owner);
      entry->de_flags |= DOCEF_AUX_STR;
      // DocPlain.HC DataTagWidth. Standalone $DA fields (e.g. sprite
      // extents) are formatted before DocForm binds any class members.
      if (entry->type_u8 == DOCT_DATA && !entry->tag) {
        if (!entry->raw_type) entry->raw_type = RT_I64;
        if (entry->de_flags & DOCEF_DFT_LEN)
          entry->len = 64; // KernelA.HH DOCE_LEN_DFT
        for (int j = 0; e->aux_str[j]; j++)
          if (e->aux_str[j] == ':') {
            entry->min_col = j + 1;
            break;
          }
        if ((U64)entry->len <= sizeof(ddBuffer))
          entry->tag = (U32)CAlloc(entry->len + entry->min_col + 2, owner);
        entry->de_flags |= DOCEF_TAG;
      }
    }
    // DocPlain.HC, DOCEf_DEFINE. The parser's definition name belongs
    // to the temporary dollar-command arena, unlike the guest entry.
    if (e->type_u8 == DOCT_TEXT && e->define_str) {
      entry->define_str = (U32)StrNew((U8 *)e->define_str, owner);
      entry->de_flags |= DOCEF_DEFINE;
    }
    if (e->html_link)
      entry->html_link = (U32)StrNew((U8 *)e->html_link, owner);
    if (e->left_macro)
      entry->left_macro = (U32)StrNew((U8 *)e->left_macro, owner);
    if (e->right_macro)
      entry->right_macro = (U32)StrNew((U8 *)e->right_macro, owner);
    if ((e->type_u8 == DOCT_TEXT && e->define_str && !entry->define_str) ||
        (e->html_link && !entry->html_link) ||
        (e->left_macro && !entry->left_macro) || (e->right_macro && !entry->right_macro) ||
        ((e->tag || (e->aux_str && entry->type_u8 == DOCT_DATA)) && !entry->tag) || (e->aux_str && !entry->aux_str)) {
      if (cmd) {
        dgFree(entry->define_str);
        dgFree(entry->html_link);
        dgFree(entry->left_macro);
        dgFree(entry->right_macro);
        dgFree(entry->aux_str);
      }
      dgFree(entry->tag);
      Free((U8 *)entry);
      memoryFault = 1;
      break;
    }
    GDocInsEntry(doc, entry);
    if (!entry->next) {
      if (cmd) {
        dgFree(entry->define_str);
        dgFree(entry->html_link);
        dgFree(entry->left_macro);
        dgFree(entry->right_macro);
        dgFree(entry->aux_str);
      }
      dgFree(entry->tag);
      Free((U8 *)entry);
      memoryFault = 1;
      break;
    }
    if ((e->de_flags & DOCEF_LEFT_CB) && e->tag && e->tag[0] &&
        e->type_u8 != DOCT_SPRITE && ddInline.count < DD_LIMIT)
      ddInline.entry[ddInline.count++] = (U32)entry;
    Bool callback = e->type_u8 == DOCT_TEXT && (e->de_flags & DOCEF_TAG_CB);
    if (callback && !(doc->flags & (DOCF_FORM | DOCF_ALLOW_UNDO)) &&
        Fs >= tasks + 2 && Fs < tasks + 2 + MAX_USERS && outputTagCount < ITEMS(outputTags)) {
      Bool border = getWorld(guestTask() + OFF_tasks_border_doc, 8) == (U32)doc;
      if (border || dgOutput(doc))
        outputTags[outputTagCount++] = (LiveDocTag){.owner=Fs, .doc=(U32)doc,
                                                   .entry=(U32)entry, .border=border};
    }
    if ((callback || (e->type_u8 == DOCT_DATA && (e->de_flags & DOCEF_REFRESH_DATA))) &&
        !(doc->flags & DOCF_FORM) && ddInline.nfields < DD_LIMIT)
      ddInline.fields[ddInline.nfields++] = (U32)entry;
    if (e == last)
      res = entry;
  }
  // DocPrint can target another live terminal's DocPut, for example
  // when a Spawn worker reports back to the parent. Mirror that
  // document in its own window without changing the active task.
  CTask *saved = Fs;
  int visible = dgOutput(doc);
  if (!visible && owner && TaskValidate(owner) && !owner->closed &&
      owner >= tasks + 2 && owner < tasks + 2 + MAX_USERS && owner->put_doc) {
    U8 *task = (U8 *)taskPtr(owner);
    visible = task && getWorld(task + OFF_tasks_put_doc, 8) == (U32)doc &&
              getWorld(task + OFF_tasks_display_doc, 8) == (U32)doc;
    if (visible) Fs = owner;
  }
  if (visible && !memoryFault) {
    if (doc->flags & (DOCF_PLAIN_TEXT | DOCF_PLAIN_TEXT_TABS))
      puts1(text);
    else
      dolOutput(text, J.outputDoc == (U32)doc ? &J.outputStyle : NULL);
  }
  ddInline.count = ddInline.next = 0;
  ddInline.nfields = ddInline.field = 0;
  Fs = saved;
  return res;
}
// Retain the source's two-pass size/emit algorithm. Each output pass has
// its own cursor, so pointers supplied as optional outputs cannot alias it.
static I64 dgSerialize(GDoc *doc, U8 *dst, I64 capacity, Bool undo) {
  I64 count = 0;
#define DG_BYTE(c)                                                                           \
  do {                                                                                       \
    if (count >= capacity)                                                                   \
      return -1;                                                                             \
    if (dst)                                                                                 \
      dst[count] = (c);                                                                      \
    count++;                                                                                 \
  } while (0)
  for (GDocEntry *e = GE(doc->head.next); e != GE(doc); e = GE(e->next)) {
    // DocSave's RECALCF_ADD_CURSOR for undo only. The packed queue and
    // ordinary disk saves are unchanged. Cursor markers never enter a BI.
    Bool mark = undo && doc->cur_entry == (U32)e && (count || doc->cur_col > 0);
    if (mark && (e->type_u8 != DOCT_TEXT || !doc->cur_col)) DG_BYTE(5);
    char *cmd = dgCommand(e);
    if (cmd) {
      DG_BYTE('$');
      if (e->de_flags & DOCEF_HAS_BIN) {
        if (doc->bin_head.next == (U32)&doc->bin_head)
          return -1;
        int old;
        char *arg = dgBinArg(cmd, &old);
        if (!arg)
          return -1;
        if (old != e->bin_num) {
          while (cmd != arg) {
            DG_BYTE(*cmd);
            cmd++;
          }
          int n = e->bin_num, div = 1;
          while (div <= n / 10)
            div *= 10;
          for (; div; div /= 10)
            DG_BYTE('0' + (n / div) % 10);
          while (*cmd >= '0' && *cmd <= '9')
            cmd++;
        }
      }
      while (*cmd) {
        DG_BYTE(*cmd);
        cmd++;
      }
      DG_BYTE('$');
      continue;
    }
    if (e->type_u8 > DOCT_CURSOR) {
      // Fresh PrsDollarCmd output and modified commands have no usable
      // source spelling. The linked ISO serializer emits the new arguments.
      U8 *s = (U8 *)(U32)isoRoutine("Doc2PlainText", (U32)doc, (U32)e, 0, 0, 0, 0);
      if (!s || memoryFault)
        return -1;
      I64 len = StrLen((char *)s);
      if (len + 2 > capacity - count) {
        Free(s);
        return -1;
      }
      DG_BYTE('$');
      if (dst)
        memcpy(dst + count, s, len);
      count += len;
      DG_BYTE('$');
      Free(s);
      continue;
    }
#include "docguestsave.inc"
    if (memoryFault || count > sizeof(region.arena))
      return -1;
  }
  if (undo && count && doc->cur_entry == (U32)doc) DG_BYTE(5);
  if (undo && count + 1 >= sizeof ddBuffer) return -1;
  GDocBin *head = &doc->bin_head;
  if (head->next != (U32)head) {
    DG_BYTE(0);
    for (GDocBin *b = GB(head->next); b != head; b = GB(b->next)) {
      if (b->use_cnt <= b->tmp_use_cnt)
        continue;
      if (DG_BIN_HEADER + (I64)b->size > capacity - count)
        return -1;
      if (dst) {
        memcpy(dst + count, &b->num, DG_BIN_HEADER);
        memcpy(dst + count + DG_BIN_HEADER, GP(b->data), b->size);
      }
      count += DG_BIN_HEADER + b->size;
    }
  }
#undef DG_BYTE
  return count;
}
static U8 *GuestDocSave(I64 p, I64 *size) {
  GDoc *doc = dgCheck(p, 0);
  if (!doc)
    return NULL;
  if (!GDocBinsValidate(doc, FALSE))
    return NULL;
  I64 cnt = dgSerialize(doc, NULL, sizeof(region.arena), FALSE);
  if (cnt < 0 || memoryFault)
    return NULL;
  U8 *res = MAlloc(cnt + 1, NULL);
  if (res) {
    if (dgSerialize(doc, res, cnt, FALSE) != cnt || memoryFault) {
      Free(res);
      return NULL;
    }
    res[cnt] = 0;
    if (size)
      *size = cnt;
  }
  return res;
}
// Parse large plain files into a real guest queue, one batch of complete
// lines at a time. Never pass a split command or tag to the DolDoc parser.
// Reserve at least two thirds of the pool for tags, allocator metadata,
// the rest of the session and a possible output document.
static Bool dgReadPlain(GDoc *doc, U8 *src, I64 size) {
  if (size > (8 << 20))
    return FALSE;
  int plain = doc->flags & (DOCF_PLAIN_TEXT | DOCF_PLAIN_TEXT_TABS);
  int split_tabs = !(doc->flags & DOCF_PLAIN_TEXT_TABS);
  I64 entries = 0;
  Bool run = FALSE;
  for (I64 i = 0; i < size; i++) {
    U8 ch = src[i];
    if ((!plain && ch == '$') || ch == 5 || ch == '\r')
      return FALSE;
    if (ch == '\n' || (split_tabs && ch == '\t')) {
      entries++;
      run = 0;
    } else if (!run) {
      entries++;
      run = 1;
    }
    if (entries * sizeof(GDocEntry) > sizeof(region.arena) / 3)
      return FALSE;
  }
  for (I64 pos = 0; pos < size;) {
    I64 stop = pos + ITEMS(dd.entries) - 2;
    if (stop > size)
      stop = size;
    I64 end = stop;
    if (stop != size) {
      while (end > pos && src[end - 1] != '\n')
        end--;
      if (end == pos)
        return FALSE;
    }
    memcpy(ddBuffer, src + pos, end - pos);
    ddBuffer[end - pos] = 0;
    dgPlainInput = doc;
    GDocPutS(doc, ddBuffer);
    dgPlainInput = NULL;
    if (memoryFault)
      return FALSE;
    pos = end;
  }
  return TRUE;
}
#include "docbinload.h"
#include "docguestfile.inc"
// DocBinPtrRst and DocBinFindTag (Adam/DolDoc/DocBin.HC) also accept
// a tag after the path. Copy the payload to this compiler activation
// before releasing the validated guest document and its queue.
static int graphicNamedRecord(char *path, char *selector) {
  if (graphicCount >= GRAPHIC_LIMIT) return 0;
  GDoc *doc = GDocRead(path,0,FALSE);
  if (!doc) return 0;
  GDocBin *head = &doc->bin_head;
  int selected = 0;
  for (GDocBin *b = GB(head->next); b != head; b = GB(b->next)) {
    if (!b->tag || !equal((char *)GP(b->tag),selector)) continue;
    if (b->size && b->size <= sizeof graphicData - graphicUsed) {
      graphicObjects[graphicCount++] = (GraphicObject){graphicUsed,b->size,b->num,NULL};
      memcpy(graphicData+graphicUsed,GP(b->data),b->size);
      graphicUsed += b->size;
      selected = graphicCount;
    }
    break;
  }
  GDocDel(doc);
  return selected;
}
#include "docundo.h"
#undef GU
#include "forms.h"
#include "bookview.h"
#include "graphicsdoc.h"
#undef GB
#undef GP
#undef GE
