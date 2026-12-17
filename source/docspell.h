// Retain the exact source spelling of unmodified ISO commands. For editable
// links, anchors and numeric settings keep the corresponding original values
// beside it. Copies of the entry bring these bytes with them (MAllocIdent).
static Bool dgLinkType(U8 type) { return type == DOCT_LINK || type == DOCT_ANCHOR; }
static Bool dgNumberType(U8 type) { return DOCT_PAGE_LEN <= type && type <= DOCT_SHIFTED_Y; }
static Bool dgToggleType(U8 type) { return type == DOCT_TREE || type == DOCT_CHECK_BOX; }
static int dgExtra(DdEntry *e) {
  if (dgToggleType(e->type_u8))
    return 1;
  if (dgNumberType(e->type_u8))
    return 8;
  if (dgLinkType(e->type_u8))
    return 2 + (e->tag ? StrLen(e->tag) : 0) + (e->aux_str ? StrLen(e->aux_str) : 0);
  return 0;
}
static void dgKeep(DdEntry *parsed, U8 *extra) {
  if (dgToggleType(parsed->type_u8))
    *extra = (parsed->de_flags & DOCEF_CHECKED_COLLAPSED) != 0;
  if (dgNumberType(parsed->type_u8))
    putWorld(extra, parsed->attr, 8);
  if (dgLinkType(parsed->type_u8)) {
    char *tag = parsed->tag ? parsed->tag : "";
    StrCpy((char *)extra, tag);
    StrCpy((char *)extra + StrLen(tag) + 1, parsed->aux_str ? parsed->aux_str : "");
  }
}
static char *dgCommand(GDocEntry *e) {
  I64 n = MSize((U8 *)e);
  if (n <= sizeof(*e))
    return NULL;
  char *cmd = literal((U32)(e + 1));
  if (memoryFault)
    return NULL;
  U8 *extra = (U8 *)cmd + StrLen(cmd) + 1;
  I64 left = n - (extra - (U8 *)e);
  // Retain untouched flag spellings. A changed +C/-C bit goes back
  // through the same linked Doc2PlainText as other edited commands.
  if (dgToggleType(e->type_u8) &&
      (left != 1 || *extra != ((e->de_flags & DOCEF_CHECKED_COLLAPSED) != 0)))
    return NULL;
  if (dgNumberType(e->type_u8) && (left != 8 || getWorld(extra, 8) != e->attr))
    return NULL;
  if (dgLinkType(e->type_u8)) {
    if (left < 2)
      return NULL;
    char *old = literal((U32)extra);
    if (memoryFault || StrLen(old) + 2 > left || !equal(old, e->tag ? literal(e->tag) : "") ||
        !equal(literal((U32)(extra + StrLen(old) + 1)),
               e->aux_str ? literal(e->aux_str) : ""))
      return NULL;
  }
  return cmd;
}
