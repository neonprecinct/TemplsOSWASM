enum {
  SC_CURSOR_UP = 294,
  SC_CURSOR_DOWN = 296,
  SC_CURSOR_RIGHT = 295,
  SC_CURSOR_LEFT = 293,
  SC_PAGE_UP = 297,
  SC_PAGE_DOWN = 298
};
typedef struct line {
  struct line *next, *last;
  U8 line[1024];
} CLine;
static CLine lines[4096], edHead, *cur_line;
static int cur_col, edX, edY, nlines, editing;
static char edFilename[512], editorBuf[2 << 20];
static void edPrint(int c) { TextChar(Fs, 0, edX++, edY, 0xf100 | c); }
#include "editor.inc"
static CLine *newLine(CLine *prev, char *content) {
  if (nlines >= 4096 || StrLen(content) >= 1024)
    return NULL;
  CLine *item = &lines[nlines++];
  item->next = prev->next;
  item->last = prev;
  prev->next->last = item;
  prev->next = item;
  StrCpy((char *)item->line, content);
  return item;
}
static void EdLite(char *path, int line) {
  char *src = (char *)fileIO(path, NULL);
  if (src && StrLen(src) != readSize) {
    message("Binary document, text changes disabled");
    return;
  }
  edHead.next = edHead.last = &edHead;
  nlines = 0;
  cur_col = 0;
  StrCpy(edFilename, path);
  if (!src)
    src = "";
  do {
    char *s = src;
    while (*src && *src != 10)
      src++;
    if (*src)
      *src++ = 0;
    if (!newLine(edHead.last, s)) {
      message("EdLite line limit exceeded");
      return;
    }
  } while (*src);
  cur_line = edHead.next;
  while (line-- > 1 && cur_line->next != &edHead)
    cur_line = cur_line->next;
  editing = 1;
}
static void editorDraw() {
  int first = 0, x = 0;
  for (int j = 0; j < cur_col; j++)
    x = cur_line->line[j] == 9 ? (x + 8) & ~7 : x + 1;
  while (x - first >= Fs->win_width)
    first += 8;
  TextRect(Fs->win_left, Fs->win_right, Fs->win_top, Fs->win_bottom, 0xf100);
  EdLiteUpdate(&edHead, cur_line, cur_col, first);
  txt(Fs->win_left, Fs->win_top - 1, 0x1f, "EdLite   Esc Save   Shift-Esc Abort");
}
static void finish(void);
static void editKey(int ch) {
  if (ch == 27 || ch == 28) {
    if (ch == 27) {
      int n = 0;
      for (CLine *q = edHead.next; q != &edHead; q = q->next) {
        int k = StrLen(q->line);
        if (n + k + 2 >= sizeof editorBuf)
          return;
        memcpy(editorBuf + n, q->line, k);
        n += k;
        editorBuf[n++] = 10;
      }
      editorBuf[n] = 0;
      if (!fileIO(edFilename, editorBuf))
        message("Save failed");
      else
        puts1("Saved\n");
    }
    editing = 0;
    finish();
    return;
  }
  if (editMove(ch))
    return;
  if (cur_line == &edHead) {
    if (ch == 8) {
      cur_line = edHead.last;
      cur_col = StrLen(cur_line->line);
      return;
    }
    if (nlines >= 4096)
      return;
    cur_line = newLine(edHead.last, "");
    cur_col = 0;
  }
  U8 *p = cur_line->line;
  int n = StrLen(p);
  if (ch == 291)
    cur_col = n;
  else if (ch == 292)
    cur_col = 0;
  else if (ch == 13) {
    CLine *next = newLine(cur_line, (char *)(p + cur_col));
    if (next) {
      p[cur_col] = 0;
      cur_line = next;
      cur_col = 0;
    }
  } else if (ch == 8 || ch == 127) {
    if (ch == 8 && cur_col > 0)
      cur_col--, ch = 127;
    if (ch == 127 && cur_col < n) {
      for (int i = cur_col; i < n; i++)
        p[i] = p[i + 1];
      return;
    }
    CLine *a = ch == 8 ? cur_line->last : cur_line, *b = a->next;
    if (a == &edHead || b == &edHead || StrLen(a->line) + StrLen(b->line) >= 1024)
      return;
    cur_col = StrLen(a->line);
    StrCpy((char *)a->line + cur_col, (char *)b->line);
    a->next = b->next;
    b->next->last = a;
    cur_line = a;
  } else if ((ch == 9 || (ch >= 32 && ch <= 126)) && n < 1023) {
    for (int j = n; j >= cur_col; j--)
      p[j + 1] = p[j];
    p[cur_col++] = ch;
  }
}
