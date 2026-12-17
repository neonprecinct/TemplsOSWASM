// GrUpdateScrn paints text and its background before the task's draw_it.
// A program that sends colored lines to its output document keeps that
// document underneath the application drawing, including on a redraw.
static void gxDrawDocument(CDC *dc, U8 *owner) {
  if (!J.outputDoc || J.outputDoc != getWorld(owner + OFF_tasks_display_doc, 8))
    return;
  GDoc *doc = dgCheck(J.outputDoc, 0);
  if (!doc || doc->head.next == J.outputDoc)
    return;
  int styled = 0;
  for (GDocEntry *e = GE(doc->head.next); e != GE(doc); e = GE(e->next))
    if (e->type_u8 == DOCT_BACKGROUND || e->type_u8 == DOCT_FOREGROUND ||
        e->type_u8 == DOCT_SPRITE) {
      styled = 1;
      break;
    }
  // RECALCt_NORMAL measures labels and sprites without entering the
  // TO_SCRN branch (which also plays songs and draws border controls).
  // The graphics child has no text cursor. Preserve its viewport when
  // a program reserves more rows than the local surface (WaterFowl).
  // Only traverse the result if callbacks left a valid live document.
  if (!styled || !isoRoutine("DocRecalc", (U32)doc, 0, 0, 0, 0, 0) ||
      memoryFault || trap || question || J.outputDoc != (U32)doc || !dgCheck(J.outputDoc, 0))
    return;
  I64 w = dc->width / FONT_WIDTH, h = dc->height / FONT_HEIGHT;
  for (GDocEntry *e = GE(doc->head.next); e != GE(doc); e = GE(e->next)) {
    I64 y = e->y - doc->top_line_num, x = e->x - doc->line_start_col;
    if ((U64)y >= h || x >= w || e->de_flags & (DOCEF_SKIP | DOCEF_FILTER_SKIP))
      continue;
    int nl = e->type_u8 == DOCT_NEW_LINE || e->type_u8 == DOCT_SOFT_NEW_LINE;
    if (!nl && (e->type_u8 != DOCT_TEXT || !e->tag))
      continue;
    I64 end = nl ? w : x + e->max_col;
    if (end > w)
      end = w;
    I64 left = x < 0 ? 0 : x;
    if (left >= end)
      continue;
    U8 *s = nl ? NULL : checked(e->tag, end - x, 0);
    if (!s && !nl)
      return;
    U8 attr = e->type >> 8; // DocRecalc resolves this through DocTmpAttr.
    U8 *row = dc->body + y * FONT_HEIGHT * dc->width_internal;
    for (I64 i = 0; i < FONT_HEIGHT; i++)
      memset(row + i * dc->width_internal + left * FONT_WIDTH, attr >> 4,
             (end - left) * FONT_WIDTH);
    if (s)
      for (I64 j = left; j < end; j++)
        if (s[j - x] != ' ') {
          U64 glyph = screenGlyph(s[j - x]);
          for (int i = 0; i < FONT_HEIGHT; i++, glyph >>= 8)
            for (int bit = 0; bit < FONT_WIDTH; bit++)
              if ((glyph >> bit) & 1)
                row[i * dc->width_internal + j * FONT_WIDTH + bit] = attr & 15;
        }
  }
  // Layout-only newlines reserve the rows under an image. Draw the
  // sprites after background attributes so those rows remain visible.
  for (GDocEntry *e = GE(doc->head.next); e != GE(doc); e = GE(e->next)) {
    I64 y = e->y - doc->top_line_num, x = e->x - doc->line_start_col;
    if ((U64)y >= h || x >= w || e->de_flags & (DOCEF_SKIP | DOCEF_FILTER_SKIP))
      continue;
    // DocRecalc.HC, DOCT_SPRITE. Resolve the document's own bin at the
    // measured character position before calling the task's draw_it.
    if (e->type_u8 == DOCT_SPRITE) {
      if (!(e->de_flags & DOCEF_DONT_DRAW) && (U64)e->bin_data <= 0xffffffffU &&
          MSize(GP(e->bin_data)) == sizeof(GDocBin)) {
        GDocBin *bin = GB(e->bin_data);
        if ((U64)bin->data <= 0xffffffffU && bin->size &&
            MSize(GP(bin->data)) >= bin->size &&
            SpriteSize(GP(bin->data), GP(bin->data) + bin->size)) {
          if (!(e->de_flags & DOCEF_FROM_START))
            x += e->max_col;
          gxSprite(dc, x * FONT_WIDTH, y * FONT_HEIGHT, 0, bin->data, 0);
        }
      }
    }
  }
}

// DocEd and FileMgr write their modal viewport into the calling terminal.
// Composite those same cells above the graphics child so keyboard prompts
// and the active filename field stay visible even on a 640 by 480 canvas.
static void gxPresentModal(void) {
  if (!J.modalStart || (!J.drawOwner && !J.modalOwner) || question >= 0)
    return;
  CTask *t = gxTaskByPtr(J.modalOwner ? J.modalOwner : J.drawOwner);
  if (!TaskValidate(t) || !t->put_doc)
    return;
  CDoc *d = t->put_doc;
  int origin = J.modalStart - 1, w = 0, h = 0, x = 0;
  if (origin < 0 || origin >= d->n)
    return;
  for (int i = origin; i < d->n; ++i) {
    if ((U8)d->data[i] == 10) {
      ++h;
      x = 0;
    } else {
      if (x == 76) {
        ++h;
        x = 0;
      }
      if (++x > w)
        w = x;
    }
  }
  h = ClampI64(h + !!x, 1, 56);
  int left = (80 - w) / 2, top = (60 - h) / 2;
  for (int v = -1; v <= h; v++)
    for (int u = -1; u <= w; u++)
      drawingGlyph(left + u, top + v, 0xf120);
  TextBorder(&drawingWin.child, left - 1, left + w, top - 1, top + h, 0x90, TRUE);
  x = 0;
  int y = 0;
  for (int i = origin; i < d->n && y < h; ++i) {
    U32 cell = d->data[i];
    if ((U8)cell == 10) {
      x = 0;
      ++y;
    } else {
      if (x == 76) {
        ++y;
        x = 0;
      }
      if (y < h)
        drawingGlyph(left + x++, top + y, cell | 0xf000);
    }
  }
}
