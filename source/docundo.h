// Capture the ISO DocSave wire format with a temporary DOCT_CURSOR.
// A preexisting explicit cursor must never be lost to an undo operation.
static I64 dgUndoSave(GDoc *doc, I64 sizeOut) {
  if (!sizeOut || !GDocBinsValidate(doc, FALSE)) return 0;
  for (GDocEntry *e = GE(doc->head.next); e != GE(doc); e = GE(e->next))
    if (e->type_u8 == DOCT_CURSOR) return 0;
  I64 n = dgSerialize(doc, NULL, DG_BIN_LIMIT, TRUE);
  if (n < 0 || memoryFault) return 0;
  U8 *p = MAlloc(n + 1, dgOwner(doc));
  if (!p) return 0;
  if (dgSerialize(doc, p, n, TRUE) != n || memoryFault) {
    Free(p);
    return 0;
  }
  p[n] = 0;
  memoryAccess(MEM_UPDATE, sizeOut, 8, n, '=', 0);
  if (memoryFault) { Free(p); return 0; }
  return (U32)p;
}

// Stage DocLoad and round-trip through the same serializer before DocRst.
// Invalid records must leave both the old text and its attached bins intact.
static Bool dgUndoLoad(GDoc *doc, I64 address) {
  if (!dgTask(doc->win_task) || (U64)address > 0xffffffffU || MSize(GP(address)) != sizeof(GDocUndo) ||
      doc->undo_head.next != (U32)&doc->undo_head) return FALSE;
  GDocUndo *u = GU(address);
  if ((U64)u->size > DG_BIN_LIMIT || (U64)u->body > 0xffffffffU ||
      MSize(GP(u->body)) <= u->size) return FALSE;
  U8 *src = GP(u->body);
  if (src[u->size]) return FALSE;
  I64 len = StrLen((char *)src);
  if (len + 1 >= sizeof ddBuffer) return FALSE;
  GDoc *tmp = GDocNew(NULL, doc->mem_task);
  if (!tmp) return FALSE;
  Bool ok = FALSE;
  tmp->flags = u->doc_flags & ~DOCF_NO_CURSOR;
  if (len == u->size) {
    GDocLoad(tmp, src, len);
    I64 size = 0;
    U8 *check = GuestDocSave((U32)tmp, &size);
    if (!check) goto done;
    Bool same = size == len && equal((char *)src, (char *)check);
    Free(check);
    if (!same) goto done;
  } else {
    if (!dgLoadBinary(tmp, src, u->size)) goto done;
    GDocTop(tmp);
  }
  for (GDocEntry *e = GE(tmp->head.next); e != GE(tmp); e = GE(e->next))
    if (e->type_u8 == DOCT_CURSOR) {
      tmp->cur_entry = e->next;
      tmp->cur_col = GE(e->next)->min_col;
      GDocEntry *left = GE(e->last), *right = GE(e->next);
      GDocEntryDel(tmp, e);
      // DocWordWrapDel rejoins the two spans that RECALCF_ADD_CURSOR
      // split. The editor must still find text across the restored caret.
      if (left != GE(tmp) && right != GE(tmp) && GIsEditableText(left) &&
          left->type == right->type && left->de_flags == right->de_flags &&
          left->de_flags == DOCEF_TAG && left->tag && right->tag) {
        I64 k = StrLen(literal(left->tag)), j = StrLen(literal(right->tag));
        U8 *ptr = MAlloc(k + j + 1, dgOwner(tmp));
        if (!ptr) goto done;
        memcpy(ptr, GP(left->tag), k);
        memcpy(ptr + k, GP(right->tag), j + 1);
        dgFree(left->tag);
        left->tag = (U32)ptr;
        left->max_col = k + j;
        tmp->cur_entry = (U32)left;
        tmp->cur_col = k;
        GDocEntryDel(tmp, right);
      }
      break;
    }
  GDocRst(doc, TRUE);
  doc->flags = u->doc_flags;
  doc->cur_bin_num = tmp->cur_bin_num;
  if (tmp->head.next != (U32)tmp) {
    doc->head.next = tmp->head.next;
    doc->head.last = tmp->head.last;
    GE(doc->head.next)->last = GE(doc->head.last)->next = (U32)doc;
    tmp->head.next = tmp->head.last = (U32)tmp;
  }
  if (tmp->bin_head.next != (U32)&tmp->bin_head) {
    doc->bin_head.next = tmp->bin_head.next;
    doc->bin_head.last = tmp->bin_head.last;
    GB(doc->bin_head.next)->last = GB(doc->bin_head.last)->next = (U32)&doc->bin_head;
    tmp->bin_head.next = tmp->bin_head.last = (U32)&tmp->bin_head;
  }
  doc->cur_entry = tmp->cur_entry == (U32)tmp ? (U32)doc : tmp->cur_entry;
  doc->cur_col = tmp->cur_col;
  tmp->cur_entry = (U32)tmp;
  // DocLoad ends by laying out the restored entries. The staged cursor
  // is already on the joined text run. Keep this call synchronous so a
  // suspended modal editor keeps its own continuation. The NORMAL path
  // has no screen yield and serialized rows carry no user callbacks.
  isoRoutine("DocRecalc", (U32)doc, RECALCF_HAS_CURSOR, 0, 0, 0, 0);
  ok = TRUE;
done:
  GDocDel(tmp);
  return ok;
}
