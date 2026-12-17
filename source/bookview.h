static I64 bookStart(I64 book) {
  return Str2I64(DefineSub(book, (U8 *)"ST_BIBLE_BOOK_LINES"), 10, NULL);
}

static Bool bookTrees(GDoc *res) {
  GDocEntry *doc_e = GE(res->head.next), *doc_e1;
  Bool open_chapter = FALSE;
  I64 book, book_cnt = DefineCnt((U8 *)"ST_BIBLE_BOOK_LINES") - 1;
  if (book_cnt < 1 || book_cnt != DefineCnt((U8 *)"ST_BIBLE_BOOKS") || book_cnt > 256 ||
      doc_e == GE(res) || res->bin_head.next != (U32)&res->bin_head)
    return FALSE;
  I64 chapter, line = bookStart(0);
#include "godtree.inc"
  return !memoryFault;
}

static int bookRows(void) {
  int rows = (Fs->win_height - 5) / 2;
  return ClampI64(rows, 2, 50);
}

static void bookPage(GDoc *doc, I64 origin) {
  if (origin < 0 || origin > Fs->put_doc->n)
    return;
  formPaint(doc, origin, TRUE);
  puts1("Bible   PgUp/PgDn   Left/Right chapter   Esc close\n");
  int rows = bookRows();
  for (GDocEntry *e = GE(doc->cur_entry); e != GE(doc) && rows > 0; e = GE(e->next)) {
    if (e->type_u8 == DOCT_NEW_LINE) {
      RawPutChar(10);
      rows--;
    } else if (e->type_u8 == DOCT_TEXT || e->type_u8 == DOCT_TREE) {
      if (e->type_u8 == DOCT_TREE)
        puts1("  ");
      char *s = literal(e->tag);
      for (int i = 0; s[i] && Fs->put_doc->n < DOC_SIZE - 256; i++)
        RawPutChar((U8)s[i]);
    }
  }
}

static void bookMove(GDoc *doc, I64 scan) {
  GDocEntry *e = GE(doc->cur_entry), *head = GE(doc);
  Bool backward = scan == 75 || scan == 72 || scan == 73 || scan == 79;
  Bool jump = scan == 75 || scan == 77;
  int n = scan == 72 || scan == 80 ? 1 : bookRows();
  if (scan == 71) {
    GDocTop(doc);
    return;
  }
  if (scan == 79)
    e = head;
  else if (!jump && scan != 72 && scan != 80 && scan != 73 && scan != 81)
    return;
  if (backward) {
    if (e != head && e->last == (U32)head)
      return;
    do {
      e = GE(e->last);
      if (jump && e->type_u8 == DOCT_TREE)
        break;
      if (!jump && e->type_u8 == DOCT_NEW_LINE && --n < 0) {
        e = GE(e->next);
        break;
      }
    } while (e->last != (U32)head);
  } else if (e != head) {
    while (e->next != (U32)head) {
      Bool newline = e->type_u8 == DOCT_NEW_LINE;
      e = GE(e->next);
      if (jump && e->type_u8 == DOCT_TREE)
        break;
      if (!jump && newline && --n <= 0)
        break;
    }
    if (e->next == (U32)head)
      return;
  }
  doc->cur_entry = (U32)e;
}
