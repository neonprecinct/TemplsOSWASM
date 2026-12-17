// The editor's linked list and string storage are consumed in a single pass
// and then recycled. Each terminal retains its own rendered doc and links.
#include "docsdefs.inc"
#define DOC_DFT (-2147483647 - 1)
#define DOCF_WORD_WRAP DOCEF_WORD_WRAP
#define DOCF_HIGHLIGHT DOCEF_HIGHLIGHT
#define DOCF_BLINK (1u << DOCEf_BLINK)
#define DOCF_INVERT (1u << DOCEf_INVERT)
#define DOCF_UNDERLINE (1u << DOCEf_UNDERLINE)
// The full tree of the ISO has over 700 distinct links. Pass the
// wrap bit only during emission and use all ten bits 18..27 for IDs.
#define DD_WORD (1ULL << 32)
#define DD_LINK 18
#define DD_LIMIT 1024
// Interactive form controls carry an index in the same rendered cells
// as ordinary DolDoc links. A resize or word wrap therefore moves hit
// testing and the displayed label together.
#define DD_EFFECT_MASK (7u << 29)
#define DD_FORM (4u << 29)
static U8 gxTextAttr(U32, Bool);
static int ddShiftPresent;
static int ddShift(U32 cell) {
  // Keep seven signed sub-cell offsets, reserving -4 for form controls.
  int v = (int)cell >> 29;
  return v == -4 ? 0 : v;
}
#define DD_PATH 320
#define DD_DEPTH 12
#define DD_ENTRIES 16384
typedef struct DdEntry {
  struct DdEntry *next, *last;
  union {
    U32 type;
    U8 type_u8;
  };
  I64 de_flags, attr;
  int min_col, max_col, x, y, page_line_num, cursor_y_offset;
  char *tag, *aux_str, *define_str, *html_link, *left_macro, *right_macro;
  // ddAlloc clears this with each entry. A single DocPrint should not
  // have to zero the entire command arena for a one-line document edit.
  char *command;
} DdEntry;
typedef struct {
  int cur_text_attr, dft_text_attr, indent, shifted_x, shifted_y;
} DdSettings;
// DocRecalc normally walks one persistent list. Mirror its terminal state
// across individual writes into the current guest output document.
typedef struct {
  DdSettings settings;
  U32 flags;
} DdOutput;
typedef struct {
  // KernelA.HH alone needs over 13,000 entries including tabs and links.
  DdEntry head, *cur_entry, entries[DD_ENTRIES];
  int cur_col, count, size, full, plain;
  U32 flags;
  char strings[262144];
} DdDoc;
typedef struct {
  char slot[DD_LIMIT][DD_PATH];
  U8 directory[DD_LIMIT];
  U32 entry[DD_LIMIT], generation[DD_LIMIT];
  unsigned count, firstField;
} DdLinks;
// Cell offsets stay valid when the browser changes the terminal width.
// Keep occurrences separate even when appendLink shares their target.
typedef struct { int first, end; U32 id; } DdChoice;
typedef struct {
  CDoc page;
  DdChoice options[DD_LIMIT];
  int choices, selected[DD_DEPTH], focusWidth, focusHeight, expandHelp;
  char history[DD_DEPTH][DD_PATH], source[DD_DEPTH][DD_PATH];
  int scroll[DD_DEPTH], depth, last, definition;
  // Each page keeps changes to the original +C/-C tree bits. The
  // parser reuses the same arena for every document in every task.
  U8 toggled[DD_DEPTH][DD_ENTRIES/8];
  U8 treeMode[DD_DEPTH], hasTrees;
  int seek;
  char title[64];
} DdView;
static DdLinks ddLinks[TASK_SLOTS + MAX_USERS];
static DdView ddViews[MAX_USERS];
static DdDoc dd;
// Bind +LC links only to the command that emitted their guest records.
// An index in the next JIT module can name an unrelated HolyC function.
static U32 ddGeneration;
static struct {
  U32 entry[DD_LIMIT], count, next;
  U32 fields[DD_LIMIT], nfields, field;
} ddInline;
// Only the foreground command can install a live +TC function. Its
// typed procedure indices cease to be valid on the next compilation.
typedef struct {
  CTask *owner;
  U32 doc, entry, border;
  int x, y, attr;
  char value[DD_PATH];
} LiveDocTag;
static LiveDocTag outputTags[32];
static int outputTagCount;
static double outputTagTime;
static void clickCallback(U32 entry);
static char ddTmp[4096], ddBuffer[262144];
static struct {
  I64 dft_de_flags[DOCT_TYPES_NUM];
  U32 dft_type_flags[DOCT_TYPES_NUM];
} doldoc;
typedef struct {
  char *p;
  int token;
  int macro;
  char cur_str[sizeof ddTmp];
} DdLex;
enum { DD_ID = 256, DD_STRING, DD_NUM };
static int ddLookup(char *text, char *lst) {
  int i = 0;
  while (*lst) {
    if (equal(text, lst))
      return i;
    i++;
    lst += StrLen(lst) + 1;
  }
  return -1;
}
static int ddHex(U8 ch) {
  if(ch>='0' && ch<='9') return ch-'0';
  ch=upper(ch);
  return ch>='A' && ch<='F' ? ch-'A'+10 : -1;
}
static int ddNext(DdLex *cc) {
  char *p = cc->p, *s = cc->cur_str;
  int n = 0, k;
  while (*p && (U8)*p <= 32)
    p++;
  k = *p;
  if (k == '"') {
    p++;
    int max = cc->macro ? sizeof(cc->cur_str) - 1 : 511;
    while (*p && *p != '"') {
      if (*p == '\\' && p[1]) {
        p++;
        // Process quoted byte escapes after command tokenization. A
        // literal dollar is data here, not a new DolDoc delimiter.
        if (*p=='x' && ddHex(p[1])>=0 && ddHex(p[2])>=0) {
          int byte = (ddHex(p[1]) << 4) | ddHex(p[2]);
          if (!byte && cc->macro) cc->macro = -1;
          if (n < max) s[n++] = byte;
          p+=3;
          continue;
        }
        if (cc->macro && (*p == 'n' || *p == 'r' || *p == 't')) {
          if (n < max) s[n++] = *p == 'n' ? '\n' : *p == 'r' ? '\r' : '\t';
          p++;
          continue;
        }
      }
      if (n < max)
        s[n++] = *p;
      else if (cc->macro)
        cc->macro = -1;
      p++;
    }
    // Never run a truncated or unterminated saved program.
    k = cc->macro && (!*p || cc->macro < 0) ? 0 : DD_STRING;
    cc->macro = 0;
    if (*p)
      p++;
  } else if ((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9')) {
    k = k <= '9' ? DD_NUM : DD_ID;
    // MU and BT entries use HolyC hex/binary literals such as LE=0x%X.
    while ((*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_' ||
           (k == DD_NUM && *p >= 'a' && *p <= 'z')) {
      if (n < 511)
        s[n++] = *p;
      p++;
    }
  } else if (k)
    p++;
  s[n] = 0;
  cc->p = p;
  return cc->token = k;
}
static I64 ddNum(DdLex *cc) {
  int neg = cc->token == '-';
  if (neg || cc->token == '+')
    ddNext(cc);
  int n = cc->token == DD_NUM ? decimal(cc->cur_str) : ddLookup(cc->cur_str, ST_COLORS);
  ddNext(cc);
  n = ClampI64(n, 0, 65535);
  return neg ? -n : n;
}
// PrsDollarCmd processes the two CM expressions in order or by name.
// Keep one parser for packed documents and the terminal's transient list.
static void ddCursorArgs(DdLex *cc, DdEntry *e) {
  int used = 0;
  while (cc->token && used != 3) {
    if (cc->token == ',') { ddNext(cc); continue; }
    int bit = used & 1 ? 2 : 1;
    if (cc->token == DD_ID) {
      int flag = ddLookup(cc->cur_str, ST_DOC_FLAGS);
      if (flag != DOCEf_LEFT_EXP && flag != DOCEf_RIGHT_EXP) break;
      bit = flag == DOCEf_LEFT_EXP ? 1 : 2;
      if (ddNext(cc) != '=') break;
      ddNext(cc);
    }
    if (used & bit || (cc->token != DD_NUM && cc->token != '-' && cc->token != '+')) break;
    if (bit == 1) e->attr = ddNum(cc);
    else e->cursor_y_offset = ddNum(cc);
    used |= bit;
  }
}
static int ddStop(int plain, int ch) {
  return !ch || ch == 5 || ch == 9 || ch == 10 || ch == 13 || (!plain && ch == '$');
}
static char *ddFind(char *needle, char *hay) {
  for (; *hay; hay++) {
    int j = 0;
    while (needle[j] && upper(needle[j]) == upper(hay[j]))
      j++;
    if (!needle[j])
      return hay;
  }
  return NULL;
}
static DdEntry *ddAlloc(DdDoc *d) {
  const int limit = sizeof(d->entries) / sizeof(d->entries[0]) - 1;
  if (d->count >= limit)
    d->full = 1;
  DdEntry *e = &d->entries[d->full ? limit : d->count++];
  memset(e, 0, sizeof(*e));
  return e;
}
static char *ddCopy(DdDoc *d, char *p, int n) {
  if (n < 0 || n >= sizeof(d->strings) - d->size) {
    d->full = 1;
    return "";
  }
  char *q = d->strings + d->size;
  memcpy(q, p, n);
  q[n] = 0;
  d->size += n + 1;
  return q;
}
static void ddInsert(DdEntry *e, DdEntry *prev) {
  if (dd.full)
    return;
  e->next = prev->next;
  e->last = prev;
  e->next->last = e;
  prev->next = e;
}
#include "docscode.inc"

static int docViewing(CTask *t) {
  for (int i = 2; i < 2 + MAX_USERS; i++)
    if (t == tasks + i)
      return t->display_doc != t->put_doc;
  return 0;
}
static DdView *docViewer(CTask *t) { return &ddViews[t - tasks - 2]; }
static DdChoice *ddSelection(DdView *v) {
  if (!v || !v->depth) return NULL;
  int i = v->selected[v->depth-1];
  return i > 0 && i <= v->choices ? &v->options[i] : NULL;
}
static DdLinks *linksFor(CDoc *d) {
  for (int i = 0; i < TASK_SLOTS; i++)
    if (d == docs + i)
      return &ddLinks[i];
  for (int i = 0; i < MAX_USERS; i++)
    if (d == &ddViews[i].page)
      return &ddLinks[TASK_SLOTS + i];
  return ddLinks;
}
// Keep cursor movement in the retained stream so the measuring pass
// and actual paint use the same column width after a browser resize.
// Two control bytes excluded by ddCell carry signed 17-bit offsets.
enum { DD_CM_X = 11, DD_CM_Y = 12, DD_DATA = 13, DD_FIELD_SLOT = 5, DD_TREE_SLOT = 6 };
// Share repeated targets within a document. Retire links only after their
// last cell has scrolled out of the terminal's retained history.
// +LC and +RD entries each own a distinct record even if their tag
// strings match. Only the retained cell holds the slot number.
static U32 appendLink(CDoc *d, char *target, int directory) {
  if (!target || !*target || StrLen(target) >= DD_PATH)
    return 0;
  DdLinks *links = linksFor(d);
  for (int i = 1; directory != 2 && directory < DD_FIELD_SLOT && i <= links->count; i++)
    if (links->directory[i] == directory && equal(links->slot[i], target))
      return (U32)i << DD_LINK;
  int i;
  if (links->count < DD_LIMIT - 1)
    i = ++links->count;
  else {
    U8 active[DD_LIMIT] = {0};
    for (int j = 0; j < d->n; j++) {
      int code = d->data[j] & 255;
      if (code == DD_CM_X || code == DD_CM_Y) continue;
      unsigned id = (d->data[j] >> DD_LINK) & (DD_LIMIT-1);
      if (id < DD_LIMIT)
        active[id] = 1;
    }
    // A linked picture with an empty tag has no text cell. Retain its
    // action until the picture also leaves the terminal history.
    for (int j = 0; j < d->np; j++) {
      Picture *p = &d->images[j];
      if ((unsigned)p->offset <= (unsigned)d->n && (unsigned)p->linked < DD_LIMIT)
        active[p->linked] = 1;
    }
    for (i = 1; i < DD_LIMIT && active[i]; i++)
      ;
    if (i == DD_LIMIT)
      return 0;
  }
  links->directory[i] = directory;
  StrCpy(links->slot[i], target);
  return (U32)i << DD_LINK;
}
static void ddPushCell(CDoc *d, U64 cell, int viewer) {
  if (d->n == DOC_SIZE) {
    if (viewer)
      return;
    ddRetainTail(d);
  }
  ddSetWrap(d, d->n, !!(cell & DD_WORD));
  d->data[d->n++] = (U32)cell;
}
static void ddCell(CDoc *d, int ch, U64 attr, int viewer) {
  if (ch == 31)
    ch = 32;
  if (ch < 32 && ch != 9 && ch != 10)
    return;
  ddPushCell(d, attr | (ch & 255), viewer);
}
static char *documentDefine(char *name);
static int personalLoad(DdView *,char *,I64);
static int personalIcon(CDoc *,int);
static void skipPersonalIcon(void);
static CDoc *menuPage;
static U8 menuPixels[MAX_USERS][512*1024];
static int ddRender(CDoc *d, char *s, int plain, int viewer, int type, char *needle,
                    int num, DdOutput *out) {
  static int ready = 0;
  if (!ready) {
    DocInit();
    ready = 1;
  }
  DdLinks *links = linksFor(d);
  if (!d->n)
    links->count = links->firstField = 0;
  int size = StrLen(s);
  if (size >= sizeof(ddBuffer))
    size = sizeof(ddBuffer) - 1;
  memcpy(ddBuffer, s, size);
  ddBuffer[size] = 0;
  dd.head.next = dd.head.last = dd.cur_entry = &dd.head;
  dd.head.type = DOCT_ERROR;
  dd.full = dd.cur_col = dd.size = dd.count = 0;
  dd.flags = 0;
  dd.plain = plain;
  DocPutS(&dd, ddBuffer);
  if (needle) {
    if (type == LK_FILE_ANCHOR)
      DocAnchorFind(&dd, needle);
    else
      DocFind(&dd, 0, needle, num);
  }
  int attr = (Fs->text_attr & 0xf0) | (ink & 15);
  DdSettings state = out ? out->settings : (DdSettings){attr, attr, 0};
  if (out) dd.flags = out->flags;
  DdView *menu = viewer && d == menuPage ? docViewer(Fs) : NULL;
  if (menu) {
    int mode = menu->treeMode[menu->depth-1];
    if (mode || menu->expandHelp) ddCollapse(&dd, mode == 2);
  }
  int start = 0, line = 1;
  int need_indent = !out || !d->n || (d->data[d->n-1] & 255) == 10;
  for (DdEntry *e = dd.head.next; e != &dd.head; e = e->next) {
    if (menu && (e->de_flags & DOCEF_SKIP)) {
      // The parallel DocBin queue still includes folded pictures.
      if (e->type_u8 == DOCT_SPRITE) skipPersonalIcon();
      continue;
    }
    if (e == dd.cur_entry)
      start = d->n;
    if (e->type_u8 >= DOCT_FOREGROUND && e->type_u8 <= DOCT_DFT_BACKGROUND &&
        e->attr != DOC_DFT)
      e->attr &= 15;
    DocRecalc(&dd, e, &state);
    state.indent = ClampI64(state.indent, 0, 32);
    Bool tree = menu && (e->de_flags & DOCEF_TREE);
    int index = e - dd.entries;
    if (tree) {
      menu->hasTrees = 1;
      if (menu->toggled[menu->depth-1][index/8] & (1 << (index&7)))
        e->de_flags ^= DOCEF_CHECKED_COLLAPSED;
      ddRecalcTree(&dd, e, &state);
    }
    U64 a = (U32)DocTmpAttr(&dd, e, state.cur_text_attr);
    U32 flags = a | dd.flags;
    a &= 0xff00;
    if (flags & DOCF_UNDERLINE)
      a |= UNDERLINE;
    if (flags & DOCF_INVERT)
      a = (a & UNDERLINE) | ((U32)gxTextAttr(a | DOCF_INVERT, FALSE) << 8);
    a |= flags & DOCF_BLINK;
    a |= (U32)ClampI64(state.shifted_y, -3, 3) << 29;
    if ((flags & DOCF_WORD_WRAP) && (viewer || out))
      a |= DD_WORD;
    if (!viewer && d == Fs->put_doc && e->type_u8 == DOCT_CURSOR_MOVEMENT &&
        !(e->de_flags & (DOCEF_PAGE_REL_Y | DOCEF_MARGIN_REL_X |
                         DOCEF_TOP_Y | DOCEF_BOTTOM_Y | DOCEF_CENTER_Y))) {
      U32 flags = (e->de_flags >> DOCEf_LEFT_X) & 7;
      if (flags || e->attr)
        ddPushCell(d, DD_CM_X | (((U32)e->attr & 0x1ffff) << 8) | (flags << 25), 0);
      if (e->cursor_y_offset)
        ddPushCell(d, DD_CM_Y | (((U32)e->cursor_y_offset & 0x1ffff) << 8), 0);
      continue;
    }
    if (e->type_u8 == DOCT_NEW_LINE) {
      ddCell(d, 10, a, viewer);
      need_indent = 1;
      if (++line == num && (type == LK_FILE_LINE || type == LK_PLAIN_LINE))
        start = d->n;
      continue;
    }
    if (e->type_u8 == DOCT_TAB) {
      ddCell(d, 9, a, viewer);
      need_indent = 0;
      continue;
    }
    if (e->type_u8 == DOCT_TEXT && e->define_str) {
      char *value=documentDefine(e->define_str);
      if(value)e->tag=value;
    }
    if (!viewer && ddInline.field < ddInline.nfields &&
        ((e->type_u8 == DOCT_DATA && (e->de_flags & DOCEF_REFRESH_DATA)) ||
         (e->type_u8 == DOCT_TEXT && (e->de_flags & DOCEF_TAG_CB)))) {
      U32 entry = ddInline.fields[ddInline.field++];
      U32 id = appendLink(d, "+RD", DD_FIELD_SLOT) >> DD_LINK;
      if (id) {
        links->slot[id][0] = 0;
        if (e->tag && StrLen(e->tag) < DD_PATH) StrCpy(links->slot[id], e->tag);
        links->entry[id] = entry;
        links->generation[id] = ddGeneration;
        if (!links->firstField || id < links->firstField)
          links->firstField = id;
        ddPushCell(d, DD_DATA | a | (id << DD_LINK), 0);
      }
      continue;
    }
    Bool sprite = e->type_u8 == DOCT_SPRITE;
    Bool label = e->tag && *e->tag;
    if (sprite ? d != menuPage : !label && !tree) continue;
    if (need_indent) {
      for (int k = 0; k < state.indent; k++)
        ddCell(d, ' ', a & ~UNDERLINE, viewer);
      need_indent = 0;
    }
    int first = d->n;
    Picture *icon = NULL;
    if (sprite && personalIcon(d, !label || (e->de_flags & DOCEF_FROM_START) ? 0 : 8*StrLen(e->tag)))
      icon = &d->images[d->np-1];
    if (tree) {
      U32 key = appendLink(d, "+TR", DD_TREE_SLOT);
      if (key) links->entry[key >> DD_LINK] = index;
      a |= key;
      // PrsDollarCmd prepends "+] " and DocRecalc refreshes the sign.
      ddCell(d, e->de_flags & DOCEF_CHECKED_COLLAPSED ? '+' : '-', a, viewer);
      ddCell(d, ']', a, viewer);
      ddCell(d, ' ', a, viewer);
    } else if (d==menuPage && e->left_macro &&
        (e->type_u8==DOCT_MACRO || e->type_u8==DOCT_SPRITE))
      a |= appendLink(d,e->left_macro,(e->type_u8==DOCT_MACRO && (e->de_flags&DOCEF_POPUP)) ? 4 : 3);
    else if (!viewer && (e->de_flags & DOCEF_LEFT_CB) && ddInline.next < ddInline.count) {
      U32 id = appendLink(d, "+LC", 2);
      if (id) {
        links->entry[id >> DD_LINK] = ddInline.entry[ddInline.next];
        links->generation[id >> DD_LINK] = ddGeneration;
        a |= id;
      }
      ddInline.next++;
    } else
      a |= appendLink(d, DocEntryLink(&dd, e), 0);
    // DocEntryLink permits an image-only SP+L. Do not read a link from
    // the following label when the sprite contributes zero characters.
    if (icon) icon->linked = (a >> DD_LINK) & (DD_LIMIT-1);
    if (!label) continue;
    if (e->de_flags & (1LL << DOCEf_CENTER_X))
      a |= CENTER;
    for (char *p = e->tag; *p; p++)
      ddCell(d, (U8)*p, a, viewer);
    U32 id = (a >> DD_LINK) & (DD_LIMIT-1);
    if (menu && id && d->n > first && !(e->de_flags & DOCEF_SKIP_IN_FORM) &&
        menu->choices < DD_LIMIT-1)
      menu->options[++menu->choices] = (DdChoice){first, d->n, id};
  }
  if (out) {
    out->settings = state;
    out->flags = dd.flags;
  }
  return start;
}
static void dolOutput(char *s, DdOutput *out) {
  // A running input filter writes to the target's keyboard stream.
  // Preserve newlines, quotes and markup for the recipient's parser.
  if (s && ((inputSink && inputSink->target == Fs) || rawConsole())) {
    puts1(s);
    return;
  }
  if (s && !muted && Fs->put_doc)
    ddRender(Fs->put_doc, s, 0, 0, 0, NULL, 0, out);
}
static void dol(char *s) { dolOutput(s, NULL); }
static int ddLinkedSource(char *name, char *out);
static int ddSymbol(char *name, char *link) {
  if (!*name || StrLen(name) > 128)
    return 0;
  char prefix[160] = "$LK,\"";
  StrCpy(prefix + 5, name);
  StrCpy(prefix + StrLen(prefix), "\",A=\"");
  for (int j = 0; j < 2; j++) {
    char *p = (char *)fileIO(j ? "::/Compiler/Compiler.MAP" : "::/Kernel/Kernel.MAP", NULL);
    if (!p)
      continue;
    while (*p) {
      if (match(p, prefix)) {
        p += StrLen(prefix);
        int i = 0;
        while (*p && *p != '"' && i < DD_PATH - 1)
          link[i++] = *p++;
        link[i] = 0;
        return i && *p == '"';
      }
      p++;
    }
  }
  // Adam functions do not appear in the Kernel and Compiler MAP files.
  // Use the same FL source metadata as their loaded CHashFun records.
  return ddLinkedSource(name, link);
}
// Compare mounted names against DocPutKey's paths. Accept the .Z
// variant and the CD parent fallback of a Home file.
static int ddStartupFile(char *mounted, char *path) {
  if (!match(mounted,"T:/")) return 0;
  mounted += 2;
  if (*path == '~') {
    if (match(mounted, "/Home/")) mounted += 5;
    path++;
  } else if (match(path, "::"))
    path += 2;
  while (*mounted && *mounted == *path) { mounted++; path++; }
  return (!*mounted && (!*path || equal(path, ".Z"))) ||
         (!*path && equal(mounted, ".Z"));
}
// File links under Help and Personal Menu keep the same controls as
// the initial page. Search, anchor, line and plain links retain their
// seek behavior. F1 opens the index expanded for the guided Tour.
static int startupPage(DdView *v, int type) {
  v->expandHelp = 0;
  if (type != LK_FILE || v->depth <= 0) return 0;
  char *name = v->source[v->depth-1];
  int n = StrLen(name);
  if (n >= 2 && name[n-2] == '.' && upper(name[n-1]) == 'Z') n -= 2;
  if (n < 3 || name[n-3] != '.' || upper(name[n-2]) != 'D' || upper(name[n-1]) != 'D')
    return 0;
  v->expandHelp = ddStartupFile(name,DOC_HELP_PATH) &&
                  (v->depth == 1 || equal(v->history[v->depth-1],DOC_HELP_PATH));
  for (int j = v->depth-1; j >= 0; j--) {
    name = v->source[j];
    if (ddStartupFile(name,PERSONAL_MENU_PATH) || ddStartupFile(name,DOC_HELP_PATH) ||
        ddStartupFile(name,DOC_ABOUT_PATH))
      return 1;
  }
  return 0;
}
static int ddLoad(DdView *v, char *link, int back) {
  if (!link || StrLen(link) >= DD_PATH || (!back && v->depth >= DD_DEPTH))
    return 0;
  char stage[DD_PATH], *name, *needle;
  I64 num;
  StrCpy(stage, link);
  if (StrLen(stage) > 3 && stage[2] == ':') {
    stage[0] = upper(stage[0]);
    stage[1] = upper(stage[1]);
  }
  int type = EdLinkCvt(stage, &name, &needle, &num);
  if (type == LK_MAN_PAGE) {
    char mapped[DD_PATH];
    if (!ddSymbol(name, mapped))
      return 0;
    StrCpy(stage, mapped);
    type = EdLinkCvt(stage, &name, &needle, &num);
  }
  if (type < 0 || type > LK_PLAIN_LINE || type == LK_MAN_PAGE)
    return 0;
  // DocLinkChk enters the source document's directory for relative
  // links. Resolve against that same directory without changing the
  // terminal's working directory, which may contain a different file.
  char path[512], resolved[512];
  if (back) {
    if (v->depth <= 0) return 0;
    name = v->source[v->depth - 1];
  } else if (v->depth && *name != '/' && *name != '~' &&
             !match(name, "::") && !match(name, "T:")) {
    StrCpy(path, v->source[v->depth - 1]);
    StrLastRem(path, "/", NULL);
    int n = StrLen(path);
    if (n + 1 + StrLen(name) >= sizeof path) return 0;
    path[n++] = '/';
    StrCpy(path + n, name);
    name = path;
  }
  char *s = (char *)accessRecord(name, NULL, 0, 0, 0, 0, resolved);
  if (!s || StrLen(resolved) >= DD_PATH)
    return 0;
  // Preserve the target before the shared scratch list and its link array
  // are rebuilt. A back operation restores the scroll of the prior page.
  if (!back) {
    if(!v->depth)v->definition=0;
    StrCpy(v->history[v->depth], link);
    StrCpy(v->source[v->depth], resolved);
    memset(v->toggled[v->depth], 0, sizeof v->toggled[0]);
    v->treeMode[v->depth] = 0;
    v->selected[v->depth] = 0;
    v->scroll[v->depth++] = 0;
  }
  v->hasTrees = 0;
  v->choices = 0;
  v->page.n = v->page.np = 0;
  if (startupPage(v,type) && personalLoad(v,s,readSize))
    v->seek=-1;
  else
    v->seek = ddRender(&v->page, s, type >= LK_PLAIN || !at(name, ".DD"), 1, type, needle, num, NULL);
  if (back || !v->seek)
    v->seek = -1;
  DdChoice *active = ddSelection(v);
  if (active) v->seek = active->first;
  else v->selected[v->depth-1] = 0;
  name = resolved;
  int n = StrLen(name);
  if (n > 48)
    name += n - 48;
  StrCpy(v->title, name);
  Fs->display_doc = &v->page;
  return 1;
}
// Run the guest file resolved by ddLoad, never the displayed title (which
// may be truncated) or the clicked caption (which can be arbitrary text).
static int validSourceName(char *);
static int viewerSource(CTask *t) {
  if (!docViewing(t)) return 0;
  DdView *v = docViewer(t);
  if (v->depth <= 0 || v->depth > DD_DEPTH) return 0;
  char *path = v->source[v->depth - 1];
  int n = StrLen(path);
  if (n < 7 || path[1] != ':' || path[2] != '/') return 0;
  if (path[n-2] == '.' && upper(path[n-1]) == 'Z') n -= 2;
  return n > 6 && path[n-3] == '.' && upper(path[n-2]) == 'H' &&
         upper(path[n-1]) == 'C' && validSourceName(path) &&
         !StrFirstOcc(path, "$*?;");
}
static void runViewedSource(void);
static int docActivate(CTask *, unsigned);
static int docMenuInput(void);
// CH_CTRLO applies to all tree controls, including descendants hidden by
// a parent. A later click is a local change relative to this new state.
API int collapseDocument(int shift) {
  if (!docMenuInput() || !docViewing(sys_focus_task)) return 0;
  DdView *v = docViewer(sys_focus_task);
  if (!v->choices || !v->hasTrees || !v->depth) return 0;
  Fs = sys_focus_task;
  int page = v->depth - 1;
  U8 previous[DD_ENTRIES/8], mode = v->treeMode[page];
  int choice = v->selected[page];
  memcpy(previous, v->toggled[page], sizeof previous);
  memset(v->toggled[page], 0, sizeof previous);
  v->treeMode[page] = shift ? 2 : 1;
  v->selected[page] = 0;
  if (!ddLoad(v, v->history[page], 1)) {
    memcpy(v->toggled[page], previous, sizeof previous);
    v->treeMode[page] = mode;
    v->selected[page] = choice;
  }
  return 1;
}
static int docKey(int ch) {
  if (ch == 330) {
    DdView *v=docViewer(Fs);
    // MENU on an already open Personal Menu keeps the current scroll.
    if (v->depth && equal(v->history[v->depth-1],PERSONAL_MENU_PATH)) return 1;
    return ddLoad(v,PERSONAL_MENU_PATH,0);
  }
  if (ch == 333 || (ch == 301 && (!Fs->used || docViewing(Fs)))) {
    DdView *v = docViewer(Fs);
    char *path = ch == 333 ? DOC_ABOUT_PATH : DOC_HELP_PATH;
    if (v->depth && ddStartupFile(v->source[v->depth-1], path)) return 1;
    return ddLoad(v, path, 0);
  }
  if (!docViewing(Fs)) return 0;
  DdView *v = docViewer(Fs);
  int *pos = &v->scroll[v->depth - 1];
  int *choice = &v->selected[v->depth - 1];
  DdChoice *active = ddSelection(v);
  if (v->choices && docMenuInput()) {
    // Match DocFormFwd/DocFormBwd and the Space action in DocEntryRun.
    // Before selecting an entry, arrows and Space still scroll the page.
    if (ch == 9 || ch == 331 || (active && (ch == 294 || ch == 296))) {
      if (ch == 331 || ch == 294)
        *choice = *choice > 1 ? *choice - 1 : v->choices;
      else
        *choice = *choice < v->choices ? *choice + 1 : 1;
      v->seek = v->options[*choice].first;
      return 1;
    }
    if (ch == 32 && active)
      return docActivate(Fs, active->id);
    if (ch == 291 || ch == 292 || ch == 297 || ch == 298) {
      *choice = 0;
      v->seek = -1;
    }
  }
  switch (ch) {
  case 305: // F5, as in the file manager
    if (viewerSource(Fs)) runViewedSource();
    break;
  case 27:
  case 28:
    v->depth = 0;
    Fs->display_doc = Fs->put_doc;
    break;
  case 8:
  case 293:
    if (--v->depth <= 0 || !ddLoad(v, v->history[v->depth - 1], 1)) {
      v->depth = 0;
      Fs->display_doc = Fs->put_doc;
    }
    break;
  case 294:
    *pos -= 1;
    break;
  case 296:
    *pos += 1;
    break;
  case 297:
    *pos -= Fs->win_height - 1;
    break;
  case 298:
  case 32:
    *pos += Fs->win_height - 1;
    break;
  case 292:
    *pos = 0;
    break;
  case 291:
    *pos = v->last;
    break;
  case 323:
  case 324:
  case 325:
  case 326:
    return 0;
  }
  return 1;
}
static int docWheel(int delta) {
  if (!docViewing(Fs))
    return 0;
  DdView *v = docViewer(Fs);
  if (ddSelection(v)) {
    v->selected[v->depth - 1] = 0;
    v->seek = -1;
  }
  v->scroll[v->depth - 1] -= delta;
  return 1;
}
static void XTalk(CTask *, char *);
static int launchMenuAction(char *,Bool);
static void deliverMessages(void);
// The ISO stores bare #include directives in sprite macros. Both the
// ordinary command line and the modal popup need a terminated command.
static int docMacroLine(char *action, char *source) {
  StrCpy(action,source);
  int n=StrLen(action);
  while (n && (action[n-1]=='\n' || action[n-1]=='\r')) action[--n]=0;
  if (!n) return 0;
  if (match(action,"#include") && action[n-1]!=';') action[n++]=';';
  action[n] = 0;
  return n;
}
static int docClick(int pointX, int pointY, CTask *iconOwner) {
  if (pointX < 0 || pointY < 0)
    return 0;
  int x = pointX / 8, y = pointY / 8;
  if ((unsigned)x >= text.cols || (unsigned)y >= text.rows)
    return 0;
  for (CTask *t = sys_winmgr_task->last_task; t != sys_winmgr_task; t = t->last_task) {
    if (!windowHit(t, x, y))
      continue;
    if (iconOwner && iconOwner != t) return 0;
    if (!iconOwner && y == t->win_bottom + 1 && x >= t->win_left + 2 &&
        x < t->win_left + 8 && viewerSource(t)) {
      Fs = WinFocus(t);
      return docKey(305);
    }
    U32 cell = cells[y * text.cols + x];
    if ((cell & DD_EFFECT_MASK) == DD_FORM) return 0;
    unsigned id = (cell >> DD_LINK) & (DD_LIMIT-1);
    // Test the last rendered Sprite3 pixels, in the same coordinates and
    // reverse paint order as the compositor. A new time sample here could
    // pick a different orientation from the mesh shown to the user.
    if (queuedPictures(t) && x >= t->win_left && x <= t->win_right &&
        y >= t->win_top && y <= t->win_bottom) {
      CDoc *d = t->display_doc;
      unsigned recent = 0;
      for (int j = d->np - 1; j >= 0; j--) {
        Picture *p = d->images + j;
        int px = pointX - t->pix_left - p->x * 8 - p->left;
        int py = pointY - t->pix_top - p->y * 8 - p->top;
        if (!p->linked || (unsigned)px >= (unsigned)p->w || (unsigned)py >= (unsigned)p->h ||
            (unsigned)p->offset > (unsigned)d->n)
          continue;
        int pixel = py * p->w + px;
        unsigned link = p->linked;
        if (p->body[pixel] != PICTURE_TRANSPARENT) {
          id = link;
          break;
        }
        // A current pixel or text link always wins over a recent pose.
        if (!id && !recent && p->mesh && p->meshX == p->x && p->meshY == p->y) {
          I64 elapsed = (I64)clockms() - p->meshStamp;
          if ((U64)elapsed < p->mesh[p->meshLength + pixel])
            recent = link;
        }
      }
      if (!id) id = recent;
    }
    // A modal form can explicitly allow the underlying Type() popup
    // icons. Queue the original LM on its own terminal. The form still
    // owns input until its guest continuation returns.
    if (iconOwner) {
      if (!id || t == popup || t->display_doc != t->put_doc) return 0;
      DdLinks *links = linksFor(t->put_doc);
      // ddRender records SP left macros as slot kind 3. Only accept
      // actual linked sprites, never a directory or text command.
      if (id > links->count || links->directory[id] != 3) return 0;
      int j = t->put_doc->np;
      while (j && t->put_doc->images[j-1].linked != id) j--;
      if (!j) return 0;
      Fs = t;
      char action[DD_PATH+4];
      return docMacroLine(action, links->slot[id]) && launchMenuAction(action, TRUE);
    }
    if (id && docViewing(t)) {
      DdView *v = docViewer(t);
      DdChoice *active = ddSelection(v);
      if (active && id != active->id)
        v->selected[v->depth-1] = 0;
    }
    return docActivate(t, id);
  }
  return 0;
}
static int docActivate(CTask *t, unsigned id) {
  if (id) {
    DdLinks *links = linksFor(t->display_doc);
    if (id > links->count)
      return 0;
    if (t != popup) {
      Fs = WinFocus(t);
    }
    if (links->directory[id] == DD_TREE_SLOT && docViewing(t)) {
      DdView *v = docViewer(t);
      U32 index = links->entry[id];
      if (index >= DD_ENTRIES || v->depth <= 0) return 1;
      U8 *bits = v->toggled[v->depth-1] + index/8;
      *bits ^= 1 << (index&7);
      if (!ddLoad(v, v->history[v->depth-1], 1))
        *bits ^= 1 << (index&7);
      return 1;
    }
    if (links->directory[id]==4) {
      if (!anim && t!=popup && launchMenuAction(links->slot[id],TRUE))
        deliverMessages();
      return 1;
    }
    if (links->directory[id]==3) {
      if (anim || t == popup) return 1;
      char action[DD_PATH+4],input[sizeof Fs->line];
      int n = docMacroLine(action, links->slot[id]);
      if (!n) return 1;
      action[n++]='\n';action[n]=0;
      StrCpy(input,Fs->line);
      int used=Fs->used,caret=Fs->caret;
      if (docViewing(t)) docKey(27);
      Fs->page=Fs->used=Fs->caret=0;
      XTalk(Fs,action);
      StrCpy(Fs->line,input);
      Fs->used=used;Fs->caret=caret;
      // A left macro may have posted InFile to this task. Flush its
      // command queue at the same boundary as the keyboard Enter path.
      deliverMessages();
      return 1;
    }
    if (links->directory[id] == 2) {
      if (links->generation[id] == ddGeneration)
        clickCallback(links->entry[id]);
      return 1;
    }
    if (links->directory[id]) {
      if (anim)
        return 1;
      char *path = links->slot[id] + 3;
      for (char *p = path; *p; p++)
        if (*p == '\\' || *p == '"' || *p == '$' || (unsigned char)*p < 32)
          return 1;
      char cmd[DD_PATH + 32] = "Cd(\"", input[512];
      StrCpy(cmd + 4, path);
      StrCpy(cmd + StrLen(cmd), "\");Dir;\n");
      StrCpy(input, Fs->line);
      Fs->page = 0;
      XTalk(Fs, cmd);
      StrCpy(Fs->line, input);
      return 1;
    }
    // BF targets need DocFileEd's book index into the full Bible.
    // The bounded text viewer intentionally cannot hold that source.
    char *link = links->slot[id];
    if (!docViewing(Fs) && Fs != popup && match(link, "BF:")) {
      if (Fs->used || anim) return 1;
      for (char *p = link + 3; *p; ++p)
        if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
              (*p >= '0' && *p <= '9') || *p == ' ' || *p == ',' || *p == ':'))
          return 1;
      char cmd[DD_PATH + 16] = "Ed(\"";
      StrCpy(cmd + 4, link);
      StrCpy(cmd + StrLen(cmd), "\");\n");
      XTalk(Fs, cmd);
      return 1;
    }
    ddLoad(docViewer(Fs), link, 0);
    return 1;
  }
  return 0;
}
