#define ON 1
#define OFF 0
#define DISPLAYf_SHOW 0
#define DISPLAYf_NO_BORDER 3
#define DISPLAYf_WIN_ON_TOP 4
#define DISPLAYf_CHILDREN_NOT_ON_TOP 5
#define WIf_SELF_FOCUS 0
#define WIF_SELF_BORDER 0x100
#define WIF_SELF_GRAB_SCROLL 0x200
#define WIF_SELF_CTRLS 4
#define WIF_SELF_DOC 0x400
#define WIG_TASK_DFT 0xffff
#define WIG_USER_TASK_DFT 0x1000
#define TTS_TASK_NAME 0
#define BDS_CUR_DRV 0
#define RT_I0 0
#define LBts(p, b) setbit(p, 1 << (b))
#undef Bt
#define Bt(p, b) ((*(p) >> (b)) & 1)
static int setbit(int *p, int mask) {
  int old = *p & mask;
  *p |= mask;
  return !!old;
}
static void MemSetU32(U8 *p, U32 v, I64 n) {
  for (int i = 0; i < n; i++)
    ((U32 *)p)[i] = v;
}
static int TaskValidate(CTask *t) { return t && t->next_task && t->last_task; }
static void TaskDerivedValsUpdate(CTask *t) { WinDerivedValsUpdate(t); }
static CTask *popup = &tasks[TASK_SLOTS - 1];
static U16 windowOwners[sizeof(cells) / sizeof(*cells)], windowRank[TASK_SLOTS];
static U64 windowUncovered;
_Static_assert(TASK_SLOTS < 64, "window rank bitset");
static void fillOwner(U8 *dst, U16 z, I64 n) {
  for (I64 i = 0; i < n; i++)
    ((U16 *)dst)[i] = z;
}
static void WinUpdateOwners(void);
static void WinZBufUpdate() {
  if (sys_winmgr_task && text.cols > 0 && text.rows > 0)
    WinUpdateOwners();
  for (int j = 0; j < TASK_SLOTS; j++) {
    CTask *t = &tasks[j];
    t->visible = !t->closed && t->win_left < text.cols && t->win_top < text.rows &&
                 t->win_right >= 0 && t->win_bottom >= 0;
  }
}
static int isDrawingChild(CTask *t);
static void drawingGlyph(int x, int y, U32 value);
// GrTextBase.HC _TEXT_CHAR. Clip a task-relative, scrolled cell against
// both its window (with optional border) and the resized desktop.
static int textCellIndex(I64 x,I64 y,I64 scrollX,I64 scrollY,I64 left,I64 top,
                         I64 right,I64 bottom,int border,int cols,int rows) {
  x=(U64)x+(scrollX>>3);
  y=(U64)y+(scrollY>>3);
  if(x < -border || y < -border)return -1;
  x=(U64)x+left;
  y=(U64)y+top;
  if((U64)x>=cols || (U64)y>=rows || x>(I64)((U64)right+border) ||
     y>(I64)((U64)bottom+border))return -1;
  return y*cols+x;
}
static Bool TextChar(CTask *t, int border, int x, int y, int d) {
  if (isDrawingChild(t)) {
    drawingGlyph(x, y, d);
    return 1;
  }
  // The desktop is already positioned at its scrolled document origin.
  int at=textCellIndex(x,y,0,0,t->win_left,t->win_top,t->win_right,t->win_bottom,
                       !!(U8)border,text.cols,text.rows);
  if(at<0)return 0;
  cells[at]=d;
  return 1;
}
static void txt(int x, int y, int attr, const char *s) {
  while (*s)
    TextChar(sys_winmgr_task, 0, x++, y, ((U8)*s++) | (attr << 8));
}
static void DocUpdateTaskDocs(CTask *);
#include "windows.inc"
#include "appwindow.h"
static int windowHit(CTask *t, int col, int row) {
  return (unsigned)col < text.cols && (unsigned)row < text.rows && !t->closed &&
         t != adam_task && windowOwners[row * text.cols + col] == windowRank[t - tasks] &&
         WinInside(col * FONT_WIDTH, row * FONT_HEIGHT, t, FONT_WIDTH);
}
static void digits(char *dst, U64 n, int width, int base) {
  for (int i = width - 1; i >= 0; i--) {
    dst[i] = "0123456789ABCDEF"[n % base];
    n /= base;
  }
}
static void printAnswer(char *fmt) {
  char buf[40] = "0.000000s";
  U64 us = Fs->answer_time * 1000000;
  number(us / 1000000);
  digits(buf + 2, us, 6, 10);
  puts1(buf + 1);
  if (Fs->answer_type == RT_F64) {
    printFloatAnswer(Fs->answer);
  } else if (Fs->answer_type) {
    puts1(" ans=0x");
    int n = (U64)Fs->answer > 0xffffffff ? 16 : 8;
    digits(buf, Fs->answer, n, 16);
    buf[n] = 0;
    puts1(buf);
    RawPutChar('=');
    number(Fs->answer);
  }
  RawPutChar(10);
}
#include "prompt.inc"
static int FileFind(char *p) { return directory(p) != 0; }
#include "once.inc"
static int at(const char *s, const char *needle) {
  for (; *s; s++)
    if (match((char *)s, needle))
      return 1;
  return 0;
}
static int decimal(char *s) {
  int i = 0;
  while (*s >= '0' && *s <= '9') {
    if (i > 214748363)
      return 2147483647;
    i = i * 10 + *s++ - '0';
  }
  return i;
}
// GrUpdateTaskWin chooses the documents to draw. Keep that choice through
// the text pass and until the next screen update for image hit testing.
typedef struct { CTask *task; CDoc *doc; } ScreenPictures;
static ScreenPictures pictureQueue[TASK_SLOTS];
static int pictureCount;
static int queuedPictures(CTask *t) {
  for (int i=0; i<pictureCount; ++i)
    if (pictureQueue[i].task==t && pictureQueue[i].doc==t->display_doc)
      return 1;
  return 0;
}
#include "docs.h"
static void Type(char *file) {
  char *s = (char *)fileIO(file, NULL);
  if (!s)
    message("File not found");
  else if (at(file, ".DD"))
    dol(s);
  else
    puts1(s);
}
#include "dates.h"
#include "wild.inc"
static U8 *dirMask;
static int dirFull;
static int ddWild(char *test, char *mask) {
  if (WildMatch((U8 *)test, (U8 *)mask))
    return 1;
  int len = StrLen(test);
  if (len > 2 && equal(test + len - 2, ".Z")) {
    char plain[512];
    if (len >= sizeof plain)
      return 0;
    memcpy(plain, test, len - 2);
    plain[len - 2] = 0;
    if (WildMatch((U8 *)plain, (U8 *)mask))
      return 1;
  }
  int n = StrLen(mask);
  if (n > 2 && equal(mask + n - 2, ".Z")) {
    mask[n - 2] = 0;
    int r = WildMatch((U8 *)test, (U8 *)mask);
    mask[n - 2] = '.';
    return r;
  }
  return 0;
}
static void ddDirectoryHead(char *st, int full, int csize, int c) {
  RawPutChar(10);
  printColor(1 | UNDERLINE, "Directory");
  puts1(" of ");
  puts1(st);
  puts1(full ? "\n___DATE___ __TIME__ " : "\nDATE_ TIME_ ");
  for (int i = 4; i < csize; i++)
    RawPutChar(32);
  puts1("SIZE");
  if (full) {
    for (int i = 3; i < c; i++)
      RawPutChar(32);
    puts1(" BLK");
  }
  RawPutChar(10);
}
static void ddDirectoryRow(U64 date, U64 size, U64 clus, int full, int csize, int c) {
  char buf[32] = "00/00/0000 00:00:00";
  if (!full)
    dirDate(date);
  else {
    CDateStruct ds;
    Date2Struct(&ds, (CDate){.raw = date});
    digits(buf, ds.mon, 2, 10);
    digits(buf + 3, ds.day_of_mon, 2, 10);
    digits(buf + 6, ds.year, 4, 10);
    digits(buf + 11, ds.hour, 2, 10);
    digits(buf + 14, ds.min, 2, 10);
    digits(buf + 17, ds.sec, 2, 10);
    puts1(buf);
  }
  RawPutChar(32);
  digits(buf, size, csize, 16);
  buf[csize] = 0;
  puts1(buf);
  RawPutChar(32);
  if (full) {
    digits(buf, clus, c, 16);
    buf[c] = 0;
    puts1(buf);
    RawPutChar(32);
  }
}
static void ddDirectoryLink(char *label, char *absolute, int is_dir) {
  CDoc *d = Fs->put_doc;
  char target[DD_PATH];
  if (StrLen(absolute) + 3 >= sizeof target) {
    puts1(label);
    return;
  }
  StrCpy(target, "FI:");
  StrCpy(target + 3, absolute);
  U32 flag = appendLink(d, target, is_dir);
  for (char *p = label; *p; p++)
    ddCell(d, (U8)*p, flag | (is_dir ? 0xf100 : 0xf400), 0);
}
#include "docsdir.inc"
static I64 Dir() { return DirList(dirMask ? (char *)dirMask : "*", dirFull); }
static char lastKey[19];
typedef struct {
  int x, title, right;
  char text[145];
} BorderTag;
static struct {
  CDoc *term;
  int count, width;
  BorderTag tags[12];
} editorBorder;
static void renderBorder(CTask *t) {
  int l = t->win_left, r = t->win_right, y = t->win_top - 1, b = t->win_bottom + 1;
  int attr = t->border_attr;
  txt(l, y, attr, "MENU");
  txt(r - 2, y, attr, "[X]");
  if (editorBorder.term && editorBorder.term == t->display_doc) {
    for (int i = 0; i < editorBorder.count; i++) {
      const BorderTag *tag = editorBorder.tags + i;
      int n = StrLen(tag->text);
      int x = tag->x, row = b, end = r;
      if (tag->title) {
        if (n > t->win_width - 10) n = t->win_width - 10;
        x = (t->win_width - n) / 2;
        row = y;
      } else if (tag->right) {
        x += t->win_width - editorBorder.width;
      } else if (t->win_width < 42) continue;
      for (int j = 0; j < n && l + x + j <= end; j++)
        if (x + j >= 0)
          TextChar(sys_winmgr_task, 0, l + x + j, row, (attr << 8) | (U8)tag->text[j]);
    }
    return;
  }
  char title[112];
  char *name = docViewing(t) ? docViewer(t)->title : t->task_title;
  int n = StrLen(name);
  if (n > t->win_width - 19)
    n = t->win_width - 19;
  if (n > 0) {
    memcpy(title, name, n);
    title[n++] = ' ';
    digits(title + n, (U32)t, 8, 16);
    n += 8;
    title[n] = 0;
    txt(l + (t->win_width - n) / 2, y, attr, title);
  }
  if (viewerSource(t))
    txt(l + 1, b, attr, t->win_width >= 44 ?
        " F5 run   Esc exit   Backspace back   PgDn " : " F5 run   Esc exit ");
  else if (docViewing(t) && docViewer(t)->choices && t->win_width >= 30)
    txt(l + 1, b, attr, t->win_width >= 64 ?
        " Tab next   Shift-Tab prev   Space open   Backspace back   Esc" :
        " Tab next  Space open  Esc ");
  else if (docViewing(t))
    txt(l + 1, b, attr,
        t->win_width >= 36 ? " Esc exit   Backspace back   PgDn " : " Esc exit ");
  else
    txt(r - 12, b, attr, t->page ? "MORE" : "EOF");
  if (t != popup && !docViewing(t))
    for (int i = 0; i < 4; i++)
      TextChar(sys_winmgr_task, 0, l - 1, y + 1 + i, (attr << 8) | "Term"[i]);
}
// The current DocEd page uses the terminal tail. Measure its origin
// and insertion point in the normal layout pass, after word wrapping,
// even if the user resized the desktop during a suspended GetKey.
static struct {
  CDoc *term;
  int origin, caret, end, topRow, caretRow;
} editorView;
static int layout(CDoc *d, int width, int first, CTask *t) {
  int x = 0, y = 0, p = 0;
  Bool measure = !t && d == editorView.term && d->n == editorView.end;
  DdView *view = t && docViewing(t) ? docViewer(t) : NULL;
  int seek = view ? view->seek : -1;
  DdChoice *active = ddSelection(view);
  // Kernel/KMisc.HC defaults Blink to 2.5 Hz, or 200 ms per phase.
  int blink = t && (((U64)clockms() / 200) & 1);
  while (p < d->np && d->images[p].offset < 0)
    p++;
  for (int i = 0; i <= d->n; i++) {
    U32 c = i < d->n ? d->data[i] : 0;
    if ((c & 255) == DD_CM_X || (c & 255) == DD_CM_Y) {
      int offset = (I32)(c << 7) >> 15;
      if ((c & 255) == DD_CM_X) {
        x = ddCursorX(x, width, (c >> 25) << DOCEf_LEFT_X) + offset;
        // A relative move may cross a line wrapped by the terminal.
        if (x < 0 && x >= -width && y && i && (d->data[i-1] & 255) >= 32) {
          x += width;
          y--;
        }
        x = ClampI64(x, 0, width - 1);
      } else
        y = ClampI64(y + offset, 0, DOC_SIZE);
      continue;
    }
    if (i < d->n && ddWrapAt(d, i) && x && (c & 255) > 32 && i && (d->data[i - 1] & 255) <= 32) {
      int len = 1;
      while (len <= width && i + len < d->n && (d->data[i + len] & 255) > 32)
        len++;
      if (len <= width && x + len > width) {
        x = 0;
        y++;
      }
    }
    if (!x && (c & CENTER)) {
      int j = i;
      while (j < d->n && (d->data[j] & CENTER))
        j++;
      if (j - i < width)
        x = (width - j + i) / 2;
    }
    if (measure) {
      if (i == editorView.origin) editorView.topRow = y;
      if (i == editorView.caret) editorView.caretRow = y;
    }
    // The sprite and its caption share an entry. Place both after the
    // line wrap and centering decisions, including on a resized desktop.
    while (t && p < d->np && i == d->images[p].offset) {
      d->images[p].x = x;
      d->images[p++].y = y - first;
    }
    if (i == d->n)
      break;
    if ((c & 255) == 10) {
      x = 0;
      y++;
      continue;
    }
    if ((c & 255) == DD_DATA) {
      // A tag changes width when its bound value changes. Measure and
      // draw the current text from the same retained cell after resize.
      DdLinks *links = linksFor(d);
      U32 id = (c >> DD_LINK) & (DD_LIMIT - 1);
      if (id && id <= links->count && links->directory[id] == DD_FIELD_SLOT) {
        U32 attr = c & ~(255U | ((DD_LIMIT - 1) << DD_LINK));
        for (U8 *s = (U8 *)links->slot[id]; *s; s++) {
          if (t && y >= first)
            TextChar(t, 0, x, y - first, attr | (*s < 32 ? ' ' : *s));
          if (++x == width) { x = 0; y++; }
        }
      }
      continue;
    }
    if ((c & 255) == 9) {
      // DocRecalc paints each space to the next eight-column tab
      // stop with the entry's own background and text attributes.
      int stop = (x + 8) & ~7;
      if (t && y >= first) {
        for (int k = x; k < stop && k < width; k++)
          TextChar(t, 0, k, y - first, (c & ~255U) | ' ');
      }
      x = stop;
      if (x >= width) {
        x = 0;
        y++;
      }
      continue;
    }
    if (i == seek) {
      int *pos = &view->scroll[view->depth-1];
      if (!active || y < *pos || y >= *pos + t->win_height)
        *pos = y - t->win_height / 2;
      view->seek = -1;
    }
    if (t && y >= first) {
      if (active && i >= active->first && i < active->end)
        c = (c & ~0xff00U) | ((U32)gxTextAttr((c & 0xff00) | DOCF_INVERT, FALSE) << 8);
      if (blink && (c & DOCF_BLINK))
        c = (c & ~0xff00U) | ((U32)gxTextAttr(c & (DOCF_BLINK | 0xff00), TRUE) << 8);
      if (ddShift(c)) ddShiftPresent = 1;
      TextChar(t, 0, x, y - first, c);
    }
    if (++x == width) {
      // A positioned run may finish with padding beyond the right
      // boundary. Clip that padding and let the following CM move from
      // the full logical length, instead of erasing the next row.
      int next = i + 1;
      while (next < d->n && (d->data[next] & 255) == ' ') next++;
      if (next < d->n && (d->data[next] & 255) == DD_CM_X) continue;
      x = 0;
      y++;
    }
  }
  if (t && !view && t != popup && t != adam_task) {
    int k = (y - first) * width + x + t->caret;
    for (int j = 0; j < t->used; j++) {
      TextChar(t, 0, x, y - first, (0xf2 << 8) | (U8)t->line[j]);
      if (++x == width) {
        x = 0;
        y++;
      }
    }
    if (!t->page) {
      // DocRecalc marks the character under the cursor. Apply the GrScrn
      // color swap before comparing retained cells, keeping the glyph.
      U8 attr = gxTextAttr(DOCF_BLINK | 0xe000, blink);
      TextChar(t, 0, k % width, k / width,
               (attr << 8) | (t->caret < t->used ? (U8)t->line[t->caret] : ' '));
    }
  }
  return y;
}
static void DocUpdateTaskDocs(CTask *t) {
  CDoc *d = t->display_doc;
  if (!d)
    return;
  if (!Bt(&t->display_flags, DISPLAYf_NO_BORDER))
    renderBorder(t);

  if (docViewing(t)) {
    DdView *v = docViewer(t);
    int last = layout(d, t->win_width, 0, NULL) + 1 - t->win_height;
    v->last = last < 0 ? 0 : last;
    DdChoice *active = ddSelection(v);
    if (active && (v->focusWidth != t->win_width || v->focusHeight != t->win_height))
      v->seek = active->first;
    v->focusWidth = t->win_width;
    v->focusHeight = t->win_height;
    if (v->seek >= 0) {
      layout(d, t->win_width, DOC_SIZE, t);
      v->seek = -1;
    }
    int *scroll = &v->scroll[v->depth - 1];
    *scroll = ClampI64(*scroll, 0, v->last);
    layout(d, t->win_width, *scroll, t);
    return;
  }
  int last = layout(d, t->win_width, 0, NULL) + t->used / t->win_width;
  int skip = last - t->win_height + 1;
  if (skip < 0)
    skip = 0;
  // Prefer the start of this editor page. If it spans more rows
  // than the window, leave a row below the caret where possible.
  if (d == editorView.term && d->n == editorView.end && t->win_height >= 2) {
    int top = editorView.topRow;
    if (editorView.caretRow - top >= t->win_height - 1)
      top = editorView.caretRow - t->win_height + 2;
    if (top < skip) skip = top;
  }
  if (t->page > skip)
    t->page = skip;
  layout(d, t->win_width, skip - t->page, t);
  for (int i = 0; i < outputTagCount; i++) {
    LiveDocTag *tag = outputTags + i;
    if (tag->owner != t || !tag->border || !tag->entry) continue;
    for (int j = 0; tag->value[j]; j++)
      TextChar(t, 0, tag->x + j, tag->y, ((U32)tag->attr << 8) | (U8)tag->value[j]);
  }
}
