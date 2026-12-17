// Build a temporary CHashClass for formatted members, or all fields for ClassRep.
// One guest allocation owns every linked metadata record and string.
typedef struct {
  const char *name, *fmt;
  int off, ty, count;
} FormMember;
// Reports can recurse into records owned by the inspected object. Never
// follow pointer values. Preserve DocForm's original editable field types.
static const char *reportedRecord(int type){
  if (nativeRecord(type)) return nativeClasses[type-256].name;
  if (isClass(type) && type-CLASS_T<J.ns) return J.structs[type-CLASS_T].name;
  return NULL;
}
static int formRaw(int type, Bool report) {
  // ClassRep displays a pointer value as one eight-byte word. It
  // never dereferences the target. Keep DocForm's editable types narrow.
  if (report && (type >= PTR || callbackType(type))) return 11; // RT_U64
  if (type == 2 || type == DATE64_T || type == UINT8 + PTR)
    return 10;
  if (type == BOOL8)
    return 5;
  if (type == REAL_T)
    return 14;
  if (type == UINT64)
    return 11;
  if (type >= UINT8 && type <= INT32)
    return 4 + ((type - UINT8) ^ 1);
  return 0;
}
static U8 *formClass(I64 base, char *name, Bool all) {
  FormMember field[128];
  int n = 0, size = 0;
  for (int i = 0; i < J.ns; i++) {
    Structure *s = &J.structs[i];
    if (!equal(s->name, name))
      continue;
    size = s->n;
    for (int j = s->first; j < s->last; j++) {
      Field *f = &J.fields[j];
      if (f->type==1 || f->count<0) continue;
      if (all || f->format) {
        if (n == ITEMS(field))
          return NULL;
        field[n++] = (FormMember){f->name, f->format ? literal(f->format) : "", f->offset,
                                  f->type, f->count};
      }
    }
    break;
  }
  if (!size) {
    for (int i = 0; i < ITEMS(nativeClasses); i++) {
      const NativeClass *s = nativeClasses + i;
      if (!equal((char *)s->name, name) || !s->size)
        continue;
      size = s->size;
      for (int j = s->begin; j < s->end; j++) {
        const NativeField *f = nativeFields + j;
        const char *fmt = NULL;
        for (int k = 0; k < ITEMS(forms); k++)
          if (forms[k].id == i && equal((char *)forms[k].name, (char *)f->name)) {
            fmt = forms[k].format;
            break;
          }
        if (!all && !fmt)
          continue;
        if (n == ITEMS(field))
          return NULL;
        field[n++] = (FormMember){f->name, fmt ? fmt : "", f->offset, f->type, f->count};
      }
      if (n)
        break;
    }
  }
  if (!n || !size || available(base, !all) < size || memoryFault)
    return NULL;
  int stride = FM_SIZE_CMemberLst + FM_SIZE_CMemberLstMeta + FM_SIZE_CHashClass;
  int bytes = FM_SIZE_CHashClass + n * stride + 7;
  for (int i = 0; i < n; i++) {
    I64 widthBytes = width(field[i].ty) * (I64)(field[i].count ? field[i].count : 1);
    const char *record=all ? reportedRecord(field[i].ty) : NULL;
    if (record) bytes+=StrLen((char *)record)+1;
    if ((!record && !formRaw(field[i].ty,all)) || field[i].off < 0 || widthBytes <= 0 ||
        widthBytes > size - field[i].off)
      return NULL;
    bytes += StrLen((char *)field[i].fmt) + StrLen((char *)field[i].name) + 2;
  }
  U8 *out = CAlloc(bytes, NULL);
  if (!out)
    return NULL;
  U8 *first = out + FM_SIZE_CHashClass, *format = first + stride * n, *p = format + 7;
  StrCpy((char *)format, "format");
  putWorld(out + FM_CHashClass_member_lst_and_root, (U32)first, 8);
  putWorld(out + FM_CHashClass_member_cnt, n, 4);
  putWorld(out + FM_CHashClass_size, size, 8);
  for (int i = 0; i < n; i++) {
    FormMember f = field[i];
    U8 *ml = first + stride * i, *meta = ml + FM_SIZE_CMemberLst,
       *cl = meta + FM_SIZE_CMemberLstMeta;
    int raw = formRaw(f.ty,all), w = width(f.ty);
    if (i + 1 < n)
      putWorld(ml + FM_CMemberLst_next, (U32)(ml + stride), 8);
    putWorld(ml + FM_CMemberLst_offset, f.off, 8);
    putWorld(ml + FM_CMemberLst_size, w * (f.count ? f.count : 1), 8);
    putWorld(ml + FM_CMemberLst_member_class, (U32)cl, 8);
    putWorld(ml + FM_CMemberLst_meta, (U32)meta, 8);
    putWorld(ml + FM_CMemberLst_str, (U32)p, 8);
    StrCpy((char *)p, (char *)f.name);
    p += StrLen((char *)p) + 1;
    putWorld(ml + FM_CMemberLst_dim + FM_CArrayDim_total_cnt, 1, 8);
    if (f.count) {
      U8 *dim = ml + FM_CMemberLst_dim;
      putWorld(dim + FM_CArrayDim_next, (U32)dim, 8);
      putWorld(dim + FM_CArrayDim_total_cnt, f.count, 8);
    }
    putWorld(cl + FM_CHashClass_size, w, 8);
    const char *record=all ? reportedRecord(f.ty) : NULL;
    putWorld(cl + FM_CHashClass_type,record ? HTT_CLASS : HTT_INTERNAL_TYPE,4);
    if (record) {
      putWorld(cl+FM_CHashClass_str,(U32)p,8);
      StrCpy((char *)p,(char *)record);
      p+=StrLen((char *)p)+1;
    }
    cl[FM_CHashClass_raw_type] = raw;
    cl[FM_CHashClass_ptr_stars_cnt] = callbackType(f.ty) ? 1 : f.ty / PTR;
    putWorld(meta + FM_CMemberLstMeta_str, (U32)format, 8);
    putWorld(meta + FM_CMemberLstMeta_user_data, (U32)p, 8);
    putWorld(meta + FM_CMemberLstMeta_flags, 1, 8);
    StrCpy((char *)p, (char *)f.fmt);
    p += StrLen((char *)p) + 1;
  }
  return out;
}
// Fill the command arguments needed by DocEntryRun and list widgets.
static void formArgs(GDocEntry *e, char *cmd, CTask *owner) {
  if (e->type_u8 != DOCT_LST && e->type_u8 != DOCT_BTTN &&
      e->type_u8 != DOCT_MENU_VAL && e->type_u8 != DOCT_SPRITE && e->type_u8 != DOCT_DATA)
    return;
  DdLex cc = {.p = cmd};
  while (ddNext(&cc)) {
    if (cc.token != DD_ID)
      continue;
    int flag = ddLookup(cc.cur_str, ST_DOC_FLAGS);
    if (flag != DOCEf_DEFINE && flag != DOCEf_LEFT_EXP && flag != DOCEf_RIGHT_EXP &&
        flag != DOCEf_LEN && flag != DOCEf_RAW_TYPE)
      continue;
    if (ddNext(&cc) != '=')
      continue;
    int ch = ddNext(&cc);
    // PrsDollarCmd preserves the declared type of each data binding.
    // A U32 field such as undo_cnt is adjacent to other packed members.
    if (flag == DOCEf_RAW_TYPE && ch == DD_ID && e->type_u8 == DOCT_DATA) {
      int raw = ddLookup(cc.cur_str, ST_RAW_TYPES);
      if (raw >= 2) { // The first two CInit names are placeholders.
        e->raw_type = raw;
        e->de_flags &= ~DOCEF_DFT_RAW_TYPE;
      }
      continue;
    }
    if (flag == DOCEf_DEFINE && ch == DD_STRING && !e->define_str)
      e->define_str = (U32)StrNew((U8 *)cc.cur_str, owner);
    if (flag != DOCEf_LEFT_EXP && flag != DOCEf_RIGHT_EXP && flag != DOCEf_LEN)
      continue;
    int sign = ch == '-' ? -1 : 1;
    if (sign < 0)
      ddNext(&cc);
    I64 v = 0;
    Bool known = FALSE;
    if (cc.token == DD_NUM) {
      U8 *end = NULL;
      v = (U64)sign * Str2I64((U8 *)cc.cur_str, 10, &end);
      known = end && !*end;
    } else if (cc.token == DD_ID) {
      // The source file can define its own numeric button actions.
      if (sourceAction(cc.cur_str,&v) || findConstant(cc.cur_str,&v)) {
        v = (U64)sign * v;
        known = TRUE;
      }
    }
    if (!known) {
      if (e->type_u8 == DOCT_BTTN || e->type_u8 == DOCT_MENU_VAL || e->type_u8 == DOCT_SPRITE)
        e->scroll_len = -1;
      continue;
    }
    if (flag == DOCEf_LEFT_EXP)
      e->attr = v;
    if (flag == DOCEf_RIGHT_EXP)
      e->cursor_y_offset = v;
    if (flag == DOCEf_LEN) {
      e->len = v;
      e->de_flags &= ~DOCEF_DFT_LEN;
    }
  }
}
static Bool formBind(GDoc *doc, GDocEntry *e, I64 member, I64 base) {
  if (!e || available(member, 0) < FM_SIZE_CMemberLst)
    return FALSE;
  U8 *ml = GP(member);
  I64 offset = getWorld(ml + FM_CMemberLst_offset, 8),
      len = getWorld(ml + FM_CMemberLst_size, 8);
  I64 type = getWorld(ml + FM_CMemberLst_member_class, 8);
  if (available(type, 0) < FM_SIZE_CHashClass || offset < 0 || len < 1 ||
      available(base, 1) < offset || available(base + offset, 1) < len)
    return FALSE;
  U8 *cl = GP(type);
  int raw = cl[FM_CHashClass_raw_type];
  int array = getWorld(ml + FM_CMemberLst_dim + FM_CArrayDim_next, 8) > 0;
  int pointer = cl[FM_CHashClass_ptr_stars_cnt];
  if (e->type_u8 == DOCT_LST)
    return !pointer && !array && raw <= 11 && e->define_str;
  if (e->type_u8 == DOCT_CHECK_BOX)
    return !pointer && !array && raw <= 11 && e->tag;
  if (e->type_u8 != DOCT_DATA || !e->aux_str)
    return FALSE;
  char *fmt = literal(e->aux_str);
  int pos = 0;
  while (fmt[pos] && fmt[pos] != '%')
    pos++;
  if (!fmt[pos] || pos >= 511)
    return FALSE;
  char *tail = fmt + pos + 1;
  while ((*tail >= '0' && *tail <= '9') || *tail == '.' || *tail == '-')
    tail++;
  if (!*tail || tail[1])
    return FALSE;
  if (array || pointer) {
    if (tail != fmt + pos + 1 || *tail != 's' || (array && raw != 5) ||
        (pointer && !(e->de_flags & DOCEF_REMALLOC_DATA)) ||
        (array && (e->de_flags & DOCEF_REMALLOC_DATA)))
      return FALSE;
    if (array) {
      if (len > 4096 || StrLen(literal(base + offset)) >= len)
        return FALSE;
      e->len = len - 1;
      e->de_flags &= ~(DOCEF_REMALLOC_DATA | DOCEF_DEREF_DATA | DOCEF_DFT_LEN);
    } else {
      I64 s = getWorld(GP(base + offset), 8);
      if (s && ((U64)s > 0xffffffffU || !MSize(GP(s)) || StrLen(literal(s)) > 4095))
        return FALSE;
      e->len = 4095;
    }
    e->raw_type = 10;
  } else {
    if (*tail != 'd' && *tail != 'X' && *tail != 'b' && *tail != 'f' && *tail != 'e' &&
        *tail != 'g' && *tail != 'D')
      return FALSE;
    if (e->de_flags & DOCEF_REMALLOC_DATA)
      return FALSE;
    e->len = 128;
    e->de_flags |= DOCEF_DEREF_DATA;
    e->raw_type = raw;
  }
  e->min_col = pos;
  dgFree(e->tag);
  e->tag = (U32)CAlloc(8192, dgOwner(doc));
  return e->tag != 0;
}
static Bool formEdit(GDoc *doc, I64 ch, I64 sc) {
  GDocEntry *e = GE(doc->cur_entry);
  if (e == GE(doc) || e->type_u8 != DOCT_DATA || !e->tag)
    return FALSE;
  char *s = literal(e->tag);
  int term = !!(e->de_flags & DOCEF_HAS_TERMINATOR), n = StrLen(s) - term;
  int lo = e->min_col, at = doc->cur_col;
  if (memoryFault || n < lo || at < lo || at > n || available(e->tag, 1) < n + term + 1)
    return FALSE;
  int key = sc & 255;
  if (!ch && key == 75) {
    if (at > lo)
      at--;
  } else if (!ch && key == 77) {
    if (at < n)
      at++;
  } else if (!ch && key == 71)
    at = lo;
  else if (!ch && key == 79)
    at = n;
  else if (ch == 8 || (!ch && key == 83)) {
    if (ch == 8) {
      if (at <= lo)
        return FALSE;
      at--;
    }
    if (at < n) {
      for (int i = at; i < n + term; i++)
        s[i] = s[i + 1];
      n--;
    }
  } else if (ch >= 32 && ch <= 255) {
    if (at == lo && !e->scroll_len)
      n = lo;
    if (n - lo >= e->len || available(e->tag, 1) < n + term + 2)
      return FALSE;
    for (int i = n; i > at; i--)
      s[i] = s[i - 1];
    s[at++] = ch;
    n++;
  } else
    return FALSE;
  if (term)
    s[n] = '_';
  s[n + term] = 0;
  e->scroll_len = 1;
  e->max_col = n + term;
  doc->cur_col = at;
  return TRUE;
}
static I64 isoRoutine(char *, I64, I64, I64, I64, I64, I64);
// DocDataFmt writes into the entry's own allocated tag. Validate a single
// scalar or string conversion and its largest possible width before the
// synchronous refresh. Keep compound, pointer-to-pointer and editable
// bindings in the normal DocForm path.
static Bool refreshableData(GDocEntry *e) {
  if (!e || e->type_u8 != DOCT_DATA || !(e->de_flags & DOCEF_REFRESH_DATA) ||
      !(e->de_flags & DOCEF_AUX_STR) || (e->de_flags & DOCEF_REMALLOC_DATA) ||
      (U64)e->aux_str > 0xffffffffU || (U64)e->tag > 0xffffffffU ||
      !e->tag || !e->aux_str)
    return FALSE;
  int max = MSize(GP(e->aux_str)), size = MSize(GP(e->tag));
  if (max <= 0 || size <= 0) return FALSE;
  U8 *fmt = GP(e->aux_str);
  int prefix = 0;
  while (prefix < max && prefix < DD_PATH && fmt[prefix] && fmt[prefix] != '%')
    prefix++;
  if (prefix >= max || prefix == DD_PATH || fmt[prefix] != '%') return FALSE;
  int i = prefix + 1, width = 0;
  if (i < max && fmt[i] == '-') i++;
  while (i < max && fmt[i] >= '0' && fmt[i] <= '9') {
    width = width * 10 + fmt[i++] - '0';
    if (width >= DD_PATH) return FALSE;
  }
  if (i + 1 >= max || fmt[i + 1]) return FALSE;
  int reserve;
  if (fmt[i] == 's') {
    if ((e->de_flags & DOCEF_DEREF_DATA) || e->raw_type != RT_I64 || !e->data) return FALSE;
    I64 avail = available(e->data, 0);
    int n = 0;
    while (n < avail && n < DD_PATH && GP(e->data)[n]) n++;
    if (n >= avail || n >= DD_PATH) return FALSE;
    reserve = n;
  } else {
    if (fmt[i] != 'd' && fmt[i] != 'X') return FALSE;
    if (e->raw_type < RT_I8 || e->raw_type > RT_U64) return FALSE;
    int bytes = 1 << ((e->raw_type - RT_I8) >> 1);
    if ((e->de_flags & DOCEF_DEREF_DATA) && available(e->data, 0) < bytes) return FALSE;
    // Bound a signed decimal result, including the sign. A negative
    // hexadecimal result can occupy all sixteen nibbles.
    static const int decimal[4] = {4, 6, 11, 20};
    reserve = fmt[i] == 'X' ? 16 : decimal[(e->raw_type - RT_I8) >> 1];
  }
  if (width > reserve) reserve = width;
  int need = prefix + reserve + !!(e->de_flags & DOCEF_HAS_TERMINATOR) + 1;
  return need <= size && need <= DD_PATH;
}
// A task and its workers share data addresses only while the matching
// module is installed. Keep the last formatted tag after that point.
static void refreshDataFields(CTask *owner, U32 generation) {
  if (!owner || !owner->put_doc || memoryFault || trap || exceptionPending || fuel < 4096)
    return;
  DdLinks *links = linksFor(owner->put_doc);
  if (!links->firstField || !links->count || !taskPtr(owner)) return;
  I64 addr = getWorld((U8 *)taskPtr(owner) + OFF_tasks_put_doc, 8);
  for (U32 id = links->firstField; id <= links->count; id++) {
    if (links->directory[id] != DD_FIELD_SLOT || links->generation[id] != generation)
      continue;
    U32 entry = links->entry[id];
    GDoc *doc = dgCheck(addr, entry);
    if (!doc || (doc->locked_flags & 1) || entry == addr) continue;
    GDocEntry *e = GE(entry);
    if (!refreshableData(e)) continue;
    isoRoutine("DocDataFmt", (U32)doc, entry, -1, 0, 0, 0);
    if (memoryFault || trap || exceptionPending || fuel < 4096) return;
    StrCpy(links->slot[id], (char *)GP(e->tag));
  }
}
static struct {
  U32 doc, entry[DD_LIMIT], count, sprite[VIEW_PICTURES];
  I64 origin;
} formButtons;
// Tree and check entries own their collapsed bit. Leave entries with
// user callbacks or command actions to their dedicated handlers.
static Bool editorToggle(GDocEntry *e) {
  return dgToggleType(e->type_u8) &&
         (e->de_flags & DOCEF_CHECK_COLLAPSABLE) &&
         !(e->de_flags & (DOCEF_LEFT_MACRO | DOCEF_RIGHT_MACRO | DOCEF_LEFT_CB | DOCEF_RIGHT_CB |
                          DOCEF_LEFT_EXP | DOCEF_RIGHT_EXP | DOCEF_ESC | DOCEF_QUIT | DOCEF_LINK));
}
// Read the tags already formatted by DocDataFmt and DocRecalc in the
// suspended editor. The packed border remains owned by that editor.
static void captureEditorBorder(CDoc *term, GDoc *border) {
  if (!border) return;
  editorBorder.count = 0;
  editorBorder.term = term;
  editorBorder.width = Fs->win_width;
  for (GDocEntry *e = GE(border->head.next); e != GE(border); e = GE(e->next)) {
    if (!e->tag || (e->type_u8 != DOCT_DATA && !e->tag_cb)) continue;
    int i = editorBorder.count;
    if (i == ITEMS(editorBorder.tags)) break;
    const char *text = literal(e->tag);
    if (memoryFault) break;
    BorderTag *tag = editorBorder.tags + i;
    tag->x = e->x;
    tag->title = !!(e->de_flags & DOCEF_CENTER_X);
    tag->right = !tag->title && e->x > 1;
    int n = 0;
    while (text[n] && n < sizeof tag->text - 1) {
      tag->text[n] = text[n] == 31 ? ' ' : text[n];
      n++;
    }
    tag->text[n] = 0;
    editorBorder.count++;
  }
}
// DocRecalc stores the outgoing lexer state in each entry and frees its
// temporary highlighted run. Ask the same linked HolyC routine for the
// visible run, starting from the preceding unfiltered entry. Keep the
// editor's saved layout intact when the renderer returns.
static U32 *editorHighlight(GDocEntry *e, GDocSettings *before, int len) {
  if (!len || len > DOC_SIZE) return NULL;
  GDocSettings saved = e->settings;
  e->settings = *before;
  U32 *run = (U32 *)(U32)isoRoutine("DocHighlight", (U32)e, e->tag, len,
                                    saved.final_u32_attr, 0, 0);
  if (run) dgLexState(&saved, &e->settings);
  e->settings = saved;
  return run;
}

// Play accepts octave, length and meter changes before a note.
// A CurSongTask loops forever, so a modifier-only string that never
// reaches SleepUntil cannot be started as a background song.
static Bool editorScore(I64 addr) {
  if (!addr || (U64)addr > 0xffffffffU) return FALSE;
  const U8 *p = GP(addr), *end = p + MSize(GP(addr));
  Bool notes = FALSE;
  while (p < end) {
    U8 ch = *p++;
    if (!ch) return notes;
    if (ch >= 'A' && ch <= 'G') {
      notes = TRUE;
      if (p < end && (*p == 'b' || *p == '#')) p++;
    } else if (ch == 'R') {
      notes = TRUE;
    } else if (ch == 'M') {
      if (p < end && *p >= '0' && *p <= '9') p++;
      if (p < end && *p == '/') p++;
      if (p < end && *p >= '0' && *p <= '9') p++;
    } else if (!(ch >= '0' && ch <= '9') && ch != '(' && ch != '.' && ch != 't' &&
               ch != 'w' && ch != 'h' && ch != 'q' && ch != 'e' && ch != 's')
      return FALSE;
  }
  return FALSE;
}
static Bool editorMenu(GDoc *doc) {
  return doc->desc == 0x756e654d73726550ULL; // 'PersMenu'
}
static Bool editorMacro(GDocEntry *e) {
  return e->type_u8 == DOCT_MACRO ||
         ((e->type_u8 == DOCT_SPRITE || e->type_u8 == DOCT_BTTN) && (e->de_flags & DOCEF_POPUP));
}

// Both ordinary editor previews and form actions use DocSprite's owned
// binary, independently of the lifetime of the caller's original data.
static int formSprite(CDoc *term, GDocEntry *e) {
  int i = term->np;
  if (i >= PICTURES || !e->bin_data || (U64)e->bin_data > 0xffffffffU ||
      MSize(GP(e->bin_data)) != sizeof(GDocBin))
    return -1;
  GDocBin *bin = GB(e->bin_data);
  if ((U64)bin->data <= 0xffffffffU && bin->size > 0 &&
      MSize(GP(bin->data)) >= bin->size &&
      SpriteSize(GP(bin->data), GP(bin->data) + bin->size))
    drawDocumentSprite(bin->data);
  return term->np > i ? i : -1;
}
static I64 formPaint(GDoc *doc, I64 origin, I64 done) {
  CDoc *term = Fs->put_doc;
  // A DocClear followed by DocMenu(DocPut) already owns the terminal.
  // Repaint that document in place instead of appending a second menu.
  Bool own = (doc->flags & DOCF_FORM) && dgOutput(doc) && J.outputDoc == (U32)doc;
  if (origin == -1) {
    if (own) return 0;
    // Leave one half-history free so redraws can rewind to the prompt.
    if (term->n > DOC_SIZE / 2) ddRetainTail(term);
    // The source editor borrows the terminal's tail for text and sprite
    // previews. Save both positions and whether a graphics window was
    // already present before a nested editor began using the screen.
    if (!(doc->flags & DOCF_FORM))
      return term->n | ((I64)term->np << 32) | ((I64)graphicActive << 40);
    // FileMgr, Bible and custom pages also use this routine to save
    // a plain text offset. Only a sprite form needs an image checkpoint.
    for (GDocEntry *e = GE(doc->head.next); e != GE(doc); e = GE(e->next))
      if (e->type_u8 == DOCT_SPRITE)
        return term->n | ((I64)term->np << 32) | (1LL << 48);
    return term->n;
  }
  I64 savedOrigin = origin;
  if (origin >= 0 && (!(doc->flags & DOCF_FORM) || own || (origin & (1LL << 48)))) {
    int count = (origin >> 32) & 255;
    if (count < term->np) term->np = count;
    if (!(doc->flags & DOCF_FORM) && !J.drawOwner && !(origin >> 40)) {
      graphicActive = 0;
      J.modalStart = J.modalOwner = 0;
    }
    origin = (U32)origin;
  }
  if (origin < 0 || origin > term->n || guestSilent())
    return 0;
  editorView.term = editorBorder.term = NULL;
  formButtons.doc = formButtons.count = 0;
  memset(formButtons.sprite, 0, sizeof formButtons.sprite);
  term->n = origin;
  // A persistent CDC can own the graphics window without draw_it.
  if (J.drawOwner == taskPtr(Fs) || graphicActive) {
    J.modalOwner = done ? 0 : taskPtr(Fs);
    J.modalStart = done ? 0 : origin + 1;
  }
  if (done && !own)
    return 0;
  if (!(doc->flags & DOCF_FORM)) {
    if (doc->desc == 0x72694472756f54ULL) // TourDir
      puts1("Tab select   Space open   Enter file options   Esc leave lesson\n");
    else if (editorMenu(doc))
      puts1("Personal Menu  Tab select  Space open  Esc back\n");
    else if (((GEdFindText *)(U32)doc->find_replace)->filter_lines)
      puts1((doc->flags & DOCF_NO_CURSOR) ?
            "Esc clear filter  Arrow keys or PgUp/PgDn scroll\n" :
            "Esc clear filter  Alt-Shift-H delete hidden lines\n");
    else if (world.semas[GUEST_RECORD_MACRO][0] & 1)
      puts1("RECORDING  F2 macro menu  Shift-F2 stop and play  Esc save  Shift-Esc cancel\n");
    else if (getWorld(world.macro_limit, 8))
      puts1("Macro limit is 4096 keys  F2 macro menu  Esc save  Shift-Esc cancel\n");
    else {
      puts1("Esc save Shift-Esc cancel F2 macro Ctrl-R sprite Ctrl-Shift-L F8 menu F9 text\n");
      if (doc->flags & DOCF_ALLOW_UNDO) {
        puts1("Alt-Bksp Undo ");
        RawPutChar('0' + (doc->undo_cnt / 10) % 10);
        RawPutChar('0' + doc->undo_cnt % 10);
        puts1("  Shift-Alt-Bksp Redo  Ctrl-F/G  Alt-L link  Alt-F8 pick file\n");
      }
    }
    formButtons.doc = (U32)doc;
    formButtons.origin = origin;
    Bool editing = getWorld(world.macro_editor_doc, 8) == (U32)doc;
    I64 score = 0;
    int caret = -1;
    int margin = (doc->flags & DOCF_ALLOW_UNDO) ? 6 : 5;
    int rows = Fs->win_height > margin ? Fs->win_height - margin : 1;
    int first = doc->y >= rows ? doc->y - rows + 1 : 0;
    GDocEntry *e = GE(doc->head.next);
    U32 effects = 0;
    DdSettings style = {0};
    GDocSettings *previous = &doc->settings_head;
    for (; e != GE(doc) && term->n < DOC_SIZE - 128; e = GE(e->next)) {
      // Linked DocRecalc has already marked collapsed subtrees. Their
      // contents cannot paint, install click targets or change the style.
      if (e->de_flags & (DOCEF_SKIP | DOCEF_FILTER_SKIP))
        continue;
      GDocSettings *before = previous;
      previous = &e->settings;
      // Resolve style directives before clipping so an off-screen command
      // still governs the first visible line. Share DocRecalc with ddRender.
      if (e->type_u8 >= DOCT_WORD_WRAP && e->type_u8 <= DOCT_SHIFTED_Y) {
        U32 prior = dd.flags;
        DdEntry entry = {.type = e->type, .de_flags = e->de_flags, .attr = e->attr};
        dd.flags = effects;
        DocRecalc(&dd, &entry, &style);
        effects = dd.flags;
        dd.flags = prior;
      }
      if (e->y < first)
        continue;
      if (e->y >= first + rows)
        break;
      if (editing && Fs == sys_focus_task && e->type_u8 == DOCT_SONG &&
          !(e->de_flags & DOCEF_DONT_DRAW) && editorScore(e->aux_str))
        score = e->aux_str;
      Bool cursor = doc->cur_entry == (U32)e;
      // The source carries the accumulated ID indentation on each
      // entry. Keep padding outside the active label's hit rectangle.
      if (term->n && (term->data[term->n - 1] & 255) == 10 &&
          (e->de_flags & DOCEF_TAG) && e->tag && e->settings.indent < Fs->win_width)
        for (int i = 0; i < e->settings.indent && term->n < DOC_SIZE - 128; i++)
          RawPutChar(' ');
      int oldInk = ink;
      int start = term->n;
      U32 *highlight = NULL;
      Bool macro = editorMacro(e) &&
                   (e->left_macro || e->right_macro);
      Bool link = (e->de_flags & DOCEF_LINK) != 0;
      if (link)
        ink = DOC_COLOR_LINK;
      else if (macro)
        ink = DOC_COLOR_MACRO;
      else if (e->type_u8 == DOCT_TREE)
        ink = DOC_COLOR_TREE;
      if (e->type & (1U << ATTRf_SEL))
        ink = 4 | UNDERLINE;
      if (e->type_u8 == DOCT_NEW_LINE || e->type_u8 == DOCT_TAB) {
        // Carry state across visible lines even when a long document
        // has only run the geometry pass since the preceding edit.
        if (editing && (e->de_flags & DOCEF_HIGHLIGHT)) {
          dgLexState(&e->settings, before);
          if (e->type_u8 == DOCT_NEW_LINE && e->settings.state == DOCSS_CPP_Z_COMMENT)
            e->settings.state = DOCSS_NORMAL;
        }
        if (cursor)
          RawPutChar('|');
        // RawPutChar emits four spaces. Preserve the tab so the two
        // desktop layout passes can compute the next stop after a resize.
        if (editing && e->type_u8 == DOCT_TAB)
          ddCell(term, 9, 0, TRUE);
        else
          RawPutChar(e->type_u8 == DOCT_TAB ? 9 : 10);
      } else if (e->de_flags & DOCEF_TAG && e->tag) {
        char *p = literal(e->tag);
        if (editing && e->type_u8 == DOCT_TEXT && (e->de_flags & DOCEF_HIGHLIGHT) &&
            !(e->type & (1U << ATTRf_SEL)))
          highlight = editorHighlight(e, before, StrLen(p));
        int i = 0;
        for (; p[i] && term->n < DOC_SIZE - 128; i++) {
          if (cursor && doc->cur_col == i) {
            caret = term->n;
            RawPutChar('|');
          }
          // RawPutChar can suppress a control or expand it into several
          // cells. Index the returned colors by source byte, never by
          // painted column (which also counts the editor's caret).
          int at = term->n;
          RawPutChar((U8)p[i] == 31 ? ' ' : (U8)p[i]);
          if (highlight)
            for (; at < term->n; at++)
              term->data[at] = (term->data[at] & ~0xff00U) | (highlight[i] & 0xff00U);
        }
        if (cursor && doc->cur_col == i) {
          caret = term->n;
          RawPutChar('|');
        }
      } else if (cursor)
        RawPutChar('|');
      if (cursor && caret < 0 && term->n > start)
        caret = start + ClampI64(doc->cur_col, 0, term->n - start - 1);
      // DocTmpAttr in DocRecalc stores the resolved background and
      // foreground in type.u8[1]. The Tour also uses this renderer for
      // noninteractive excerpts, which retain the shell's own ink.
      Bool action = (link || macro || editorToggle(e)) &&
                    !(e->de_flags & DOCEF_NO_CLICK_ON) && formButtons.count < DD_LIMIT;
      if ((editing || effects) && !(e->type & (1U << ATTRf_SEL))) {
        // V5.03 DocTmpAttr combines the running flags with the entry's
        // own +UL/+IV/+BK bits. A labeled action reserves the shift bits
        // for its clickable cell identifier, just as other controls do.
        U32 flags = effects, extra = 0;
        if (editing) {
          flags |= e->type & (DOCF_UNDERLINE | DOCF_INVERT | DOCF_BLINK);
          if (e->de_flags & DOCEF_CENTER_X) extra |= CENTER;
          if (!action) extra |= (U32)ClampI64(style.shifted_y, -3, 3) << 29;
        }
        if (flags & DOCF_UNDERLINE) extra |= UNDERLINE;
        extra |= flags & DOCF_BLINK;
        for (int i = start; i < term->n; i++) {
          U32 cell = term->data[i];
          if (editing && (!highlight || i == caret))
            cell = (cell & ~0xff00U) | (e->type & 0xff00U);
          if (flags & DOCF_INVERT)
            cell = (cell & ~0xff00U) | ((U32)gxTextAttr(cell | DOCF_INVERT, FALSE) << 8);
          ddSetWrap(term, i, !!(flags & DOCF_WORD_WRAP));
          term->data[i] = cell | extra;
        }
      }
      if (highlight) Free((U8 *)highlight);
      // Use the rendered cells, including any wrapping and scroll offset.
      if (action) {
        U32 id = formButtons.count++;
        formButtons.entry[id] = (U32)e;
        for (int i = start; i < term->n; i++)
          term->data[i] |= DD_FORM | (id << DD_LINK);
      }
      if (e->type_u8 == DOCT_SPRITE) {
        int i = formSprite(term, e);
        // A linked or popup sprite can have an empty tag. The image
        // retains its own live entry even when no text cells were made.
        if (editing && action && i >= 0 && i < ITEMS(formButtons.sprite))
          formButtons.sprite[i] = (U32)e;
      }
      ink = oldInk;
    }
    if (doc->cur_entry == (U32)doc)
      RawPutChar('|');
    // Tour previews can append instructions after painting. Only the
    // interactive DocEd owner knows this is the last row of its page.
    if (!J.modalStart && editing) {
      captureEditorBorder(term, dgCheck(getWorld(guestTask() + OFF_tasks_border_doc, 8), 0));
      if (caret < origin) return score;
      editorView.term = term;
      editorView.origin = origin;
      editorView.caret = caret;
      editorView.end = term->n;
    }
    return score;
  }
  if (!done) formButtons.doc = (U32)doc;
  formButtons.origin = savedOrigin;
  if (!own) puts1("Tab next   Space toggle   Esc save   Shift-Esc cancel\n");
  for (GDocEntry *e = GE(doc->head.next); e != GE(doc); e = GE(e->next)) {
    if (term->n >= DOC_SIZE - 8192)
      break;
    if (e->type_u8 == DOCT_NEW_LINE) {
      RawPutChar(10);
      continue;
    }
    if (e->type_u8 == DOCT_TAB) {
      RawPutChar(9);
      continue;
    }
    if (e->de_flags & DOCEF_TAG && e->tag) {
      // CM commands can position several menu buttons on a single
      // line. Keep their labels distinct in the modal text view.
      if (e->type_u8 == DOCT_BTTN && term->n && e != GE(doc->head.next))
        RawPutChar(' ');
      int start = term->n;
      Bool active = !done && doc->cur_entry == (U32)e;
      Bool sprite = e->type_u8 == DOCT_SPRITE &&
                    (e->de_flags & (DOCEF_ESC | DOCEF_QUIT)) &&
                    !(e->de_flags & DOCEF_NO_CLICK_ON);
      if (e->type_u8 == DOCT_SPRITE) {
        int i = formSprite(term, e);
        if (i >= 0) {
          if (sprite && !done) formButtons.sprite[i] = (U32)e;
          // Keep the caption beside the bitmap. Leave transparent pixels
          // untagged so clicks through a sprite hole do not select it.
          int right = term->images[i].left + term->images[i].w;
          int space = ClampI64((right + 7) / 8, 1, Fs->win_width);
          while (space--) RawPutChar(' ');
          start = term->n;
        }
      }
      // Single-character menu values can form a fixed grid. Highlight
      // the selected glyph in place so keyboard traversal never reflows it.
      Bool formLink = (e->de_flags & (DOCEF_LINK | DOCEF_POPUP)) ==
                      (DOCEF_LINK | DOCEF_POPUP) && !(e->de_flags & DOCEF_NO_CLICK_ON);
      Bool compact=e->type_u8==DOCT_MENU_VAL && StrLen(literal(e->tag))==1;
      if (active && !compact)
        puts1("> ");
      if (e->type_u8 == DOCT_CHECK_BOX)
        puts1(e->de_flags & DOCEF_CHECKED_COLLAPSED ? "[X] " : "[ ] ");
      // PopUpTimerOk installs these two text callbacks. Invoke only
      // these linked V5.03 symbols, never an arbitrary user pointer.
      if (e->tag_cb && (e->de_flags & DOCEF_TAG_CB)) {
        char *cb = e->tag_cb == NATIVE_ID + findNative("TimeStampCB")   ? "TimeStampCB"
                   : e->tag_cb == NATIVE_ID + findNative("KbdMsTimeCB") ? "KbdMsTimeCB"
                                                                        : NULL;
        if (cb) {
          I64 label = isoRoutine(cb, (U32)doc, (U32)e, doc->mem_task, 0, 0, 0);
          if (label) {
            puts1(literal(label));
            dgFree(label);
          }
          continue;
        }
      }
      char *ptr = literal(e->tag);
      // Modal forms draw a live box above. Skip its reserved tag bytes.
      if (e->type_u8 == DOCT_CHECK_BOX && ptr[0] == '[' && ptr[1] &&
          ptr[2] == ']' && ptr[3] == ' ')
        ptr += 4;
      for (int i = 0; ptr[i] && term->n < DOC_SIZE - 16; i++) {
        if (active && e->type_u8 == DOCT_DATA && i == doc->cur_col)
          RawPutChar('|');
        RawPutChar((U8)ptr[i] == 31 ? ' ' : (U8)ptr[i]);
      }
      if (active && e->type_u8 == DOCT_DATA && doc->cur_col == StrLen(ptr))
        RawPutChar('|');
      if (formLink)
        for (int i=start; i<term->n; ++i)
          term->data[i] = (term->data[i] & ~0x0f00u) | (DOC_COLOR_LINK << 8) | UNDERLINE;
      if (!done && (formLink || sprite || e->type_u8 == DOCT_BTTN || e->type_u8 == DOCT_MENU_VAL ||
           e->type_u8 == DOCT_CHECK_BOX || e->type_u8 == DOCT_LST ||
           e->type_u8 == DOCT_DATA) && formButtons.count < DD_LIMIT) {
        U32 id = formButtons.count++;
        formButtons.entry[id] = (U32)e;
        for (int i = start; i < term->n; i++) {
          term->data[i] |= DD_FORM | (id << DD_LINK);
          if(active && compact)term->data[i]=(term->data[i]&~0xff00u)|0x1f00;
        }
      }
    }
  }
  return 0;
}
// StrScan reads the literal field width. Swapping in a variable-width
// conversion for an edited number also permits shorter replacements.
static Bool formScan(GDoc *doc, GDocEntry *e) {
  if (!e || e->type_u8 != DOCT_DATA || !e->scroll_len || !e->aux_str)
    return FALSE;
  char *fmt = literal(e->aux_str);
  int n = StrLen(fmt), pos = e->min_col;
  if (pos < 0 || pos + 2 >= n || fmt[pos] != '%' || available(e->aux_str, 1) < n + 1)
    return FALSE;
  fmt[pos + 1] = fmt[n - 1];
  fmt[pos + 2] = 0;
  return TRUE;
}
