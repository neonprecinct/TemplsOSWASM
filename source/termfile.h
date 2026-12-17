// The terminal stores optimized cell runs, while the source handler takes
// a locked CDoc and CDocEntry. Rebuild only the clicked record. The path
// is guest data, not a source fragment in the compiled event handler.
API int terminalFileMenu(int x, int y) {
  if (!started || question || editing || anim || menuOpen || docAction.fp)
    return 0;
  screenPoint(&x, &y);
  if (x < 0 || y < 0)
    return 0;
  x /= FONT_WIDTH;
  y /= FONT_HEIGHT;
  if (x >= text.cols || y >= text.rows)
    return 0;
  for (CTask *t = sys_winmgr_task->last_task; t != sys_winmgr_task; t = t->last_task) {
    if (!windowHit(t, x, y))
      continue;
    if (t < tasks + 2 || t >= tasks + 2 + MAX_USERS)
      return 0;
    if (WinBorderHit(t,x,y)==WIN_HIT_MENU) {
      openWindowActions(t);
      return 1;
    }
    if (docViewing(t)) return 0;
    U32 cell = cells[y * text.cols + x];
    unsigned id = (cell >> DD_LINK) & (DD_LIMIT - 1);
    DdLinks *links = linksFor(t->display_doc);
    if (!id || id > links->count || links->directory[id] ||
        (cell & DD_EFFECT_MASK) == DD_FORM)
      return 0;
    char *link = links->slot[id];
    if ((!match(link, "FI:") && !match(link, "FL:") && !match(link, "MN:")) ||
        !validSourceName(link) || StrFirstOcc(link, "$*?;"))
      return 0;
    Fs = WinFocus(t);
    GDoc *doc = GDocNew(NULL, taskPtr(t));
    if (!doc)
      return 0;
    GDocEntry *entry = GDocEntryNewBase(doc, DOCT_LINK, DOCEF_LINK | DOCEF_TAG, 0, 0, 0);
    if (!entry) {
      GDocDel(doc);
      return 0;
    }
    entry->tag = (U32)StrNew((U8 *)link, t);
    if (!entry->tag) {
      Free((U8 *)entry);
      GDocDel(doc);
      return 0;
    }
    entry->max_col = StrLen(link);
    GDocInsEntry(doc, entry);
    char call[] = "DocLock(0x00000000);TermRightClickLink(0x00000000,0x00000000);DocDel(0x00000000);";
    char *p = call;
    for (int i = 0; i < 4; i++) {
      while (*p != 'x')
        p++;
      digits(++p, i == 2 ? (U32)entry : (U32)doc, 8, 16);
      p += 8;
    }
    Fs->started = now();
    Fs->page = Fs->answer_type = 0;
    RawPutChar(10);
    executeSource(call, 0);
    if (!question && !anim && !editing) {
      // A pre-execution compiler failure leaves this allocation here.
      if (MSize((U8 *)doc) == sizeof *doc && doc->doc_signature == DOC_SIGNATURE_VAL)
        GDocDel(doc);
      finish();
      deliverMessages();
    }
    updateAC();
    return 1;
  }
  return 0;
}

static int ddLinkedSource(char *name, char *out) {
  int i = findNative(name);
  if (i < 0 || !tableSlot(i) || !match((char *)sourceLinks[i], "FL:") ||
      StrLen((char *)sourceLinks[i]) >= DD_PATH)
    return 0;
  StrCpy(out, (char *)sourceLinks[i]);
  return 1;
}
