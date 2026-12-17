// DocFile.HC DocLoad. Stage the queue and the text in a detached document.
// Only attach them when the complete file can be saved byte for byte.
static Bool dgLoadBinary(GDoc *doc, U8 *src, I64 size) {
  I64 offset = StrLen((char *)src) + 1;
  if (size > DG_BIN_LIMIT || offset >= sizeof(ddBuffer) || offset >= size ||
      doc->head.next != (U32)doc || doc->bin_head.next != (U32)&doc->bin_head ||
      (doc->flags & (DOCF_PLAIN_TEXT | DOCF_PLAIN_TEXT_TABS)))
    return FALSE;
  GDoc *tmp = GDocNew(NULL, doc->mem_task);
  if (!tmp)
    return FALSE;
  tmp->flags = doc->flags;
  U8 seen[DG_BIN_MAX + 1] = {0};
  GDocBin *head = &tmp->bin_head;
  Bool ok = FALSE;
  while (offset < size) {
    if (size - offset < DG_BIN_HEADER)
      goto done;
    GDocBin record;
    memcpy(&record.num, src + offset, DG_BIN_HEADER);
    offset += DG_BIN_HEADER;
    if (!record.num || record.num > DG_BIN_MAX || seen[record.num]++ ||
        record.size > size - offset || !record.use_cnt)
      goto done;
    GDocBin *b = (GDocBin *)CAlloc(sizeof(GDocBin), dgOwner(tmp));
    if (!b)
      goto done;
    memcpy(&b->num, &record.num, DG_BIN_HEADER);
    b->data = (U32)MAlloc(b->size ? b->size : 1, dgOwner(tmp));
    if (!b->data) {
      Free((U8 *)b);
      goto done;
    }
    memcpy(GP(b->data), src + offset, b->size);
    offset += b->size;
    b->next = (U32)head;
    b->last = head->last;
    GB(head->last)->next = (U32)b;
    head->last = (U32)b;
  }
  GDocPutS(tmp, (char *)src);
  if (memoryFault || !GDocBinsValidate(tmp, TRUE))
    goto done;
  I64 saved = 0;
  U8 *bytes = GuestDocSave((U32)tmp, &saved);
  if (!bytes)
    goto done;
  ok = saved == size;
  if (ok)
    for (I64 i = 0; i < saved; i++)
      if (bytes[i] != src[i]) {
        ok = FALSE;
        break;
      }
  Free(bytes);
  if (!ok)
    goto done;
  doc->head.next = tmp->head.next;
  doc->head.last = tmp->head.last;
  GE(doc->head.next)->last = GE(doc->head.last)->next = (U32)doc;
  tmp->head.next = tmp->head.last = (U32)tmp;
  doc->bin_head.next = head->next;
  doc->bin_head.last = head->last;
  GB(head->next)->last = GB(head->last)->next = (U32)&doc->bin_head;
  head->last = head->next = (U32)head;
  doc->cur_bin_num = tmp->cur_bin_num;
done:
  GDocDel(tmp);
  return ok;
}
