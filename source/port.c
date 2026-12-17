typedef unsigned char U8;
typedef unsigned int U32;
typedef int I32;
typedef long long I64;
typedef unsigned long long U64;
typedef int Bool;
#define U0 void
#define NULL 0
#define TRUE 1
#define FALSE 0
#define API __attribute__((visibility("default")))
#define HOST(name) __attribute__((import_module("browser"), import_name(name)))
HOST("execute") I64 execute(U8 *, int);

HOST("clock") double clockms(void);
static double now() { return clockms() / 1000; }
#include "constants.inc"
// Differentiate the bootstrap compiler and prompt from shared target
// services. These counters let a verifier observe the entire guest pass.
static U32 compilerBegins, compilerFinishes, compilerAot, compilerLex, compilerPacked;
// The cycle test dedicates this instance to guest compilation. Once
// sealed it cannot use the initial Wasm builder or prompt compiler.
static int compilerSealed;
API int sealCompiler(void) { return compilerSealed=1; }
API U32 compilerCounter(int k) {
  switch(k) {
    case 0: return compilerBegins;
    case 1: return compilerFinishes;
    case 2: return compilerAot;
    case 3: return compilerLex;
    case 4: return compilerPacked;
    default: return 0;
  }
}
void *memset(void *p, int n, unsigned len) {
  for (unsigned i = 0; i < len; i++)
    ((U8 *)p)[i] = n;
  return p;
}
void *memcpy(void *p, const void *q, unsigned n) {
  for (unsigned i = 0; i < n; i++)
    ((U8 *)p)[i] = ((U8 *)q)[i];
  return p;
}
#define MemSet memset
#define MEM_PAG_BITS 9
#define MEM_PAG_SIZE 512
#define MEM_FREE_PAG_HASH_SIZE 256
#define MEM_EXTRA_HASH2_PAGS 2
#define MBS_UNUSED_SIGNATURE_VAL 0x6e55424d
#define sys_mem_init_flag 0
#define sys_mem_init_val 0
#define Bsr(x) (63 - __builtin_clzll(x))
// The linked V5.03 initializer and the task allocator share these
// records. A HolyC pointer is a zero-extended Wasm32 offset in 8 bytes.
typedef struct block {
  struct block *next;
  U32 next_pad;
  struct block *last;
  U32 last_pad, mb_signature, pags;
} CMemBlk;
typedef struct { CMemBlk *ptr; U32 pad; } PageLink;
typedef struct {
  I64 locked_flags, alloced_u8s, used_u8s;
  CMemBlk *mem_free_lst;
  U32 list_pad;
  PageLink mem_free_2meg_lst, free_pag_hash[256], free_pag_hash2[64-MEM_PAG_BITS];
} CBlkPool;
// One page-aligned Wasm allocation replaces the physical memory map.
// As in BlkPoolInit the pool descriptor occupies the first few pages.
static union { CBlkPool bp; U8 arena[128 << 20]; } region __attribute__((aligned(512)));
#define pool region.bp
static CBlkPool *sys_code_bp=&pool;
#define MemPagAlloc guestPageAlloc
#include "pool.inc"
#undef MemPagAlloc
#include "pagecoalesce.h"

#define DOC_SIZE 65536
#define PICTURES 16
#define VIEW_PICTURES 48
typedef struct {
  U8 *body;
  int offset, x, y, w, h, left, top;
  U8 *mesh;
  int meshLength, linked;
  int meshX, meshY;
  I64 meshStamp;
} Picture;
typedef struct {
  int max_entries, desc, n, np;
  Picture images[VIEW_PICTURES];
  U32 data[DOC_SIZE];
  // Word wrapping is a layout property, independent of the glyph's
  // color, flags and action. Keep it with the document's cell history.
  U8 word_wrap[DOC_SIZE / 8];
} CDoc;
static Bool ddWrapAt(CDoc *d, int i) {
  return (d->word_wrap[i >> 3] >> (i & 7)) & 1;
}
static void ddSetWrap(CDoc *d, int i, Bool wrap) {
  U8 mask = 1 << (i & 7);
  U8 *slot = &d->word_wrap[i >> 3];
  *slot = (*slot & ~mask) | (wrap ? mask : 0);
}
// Screen writes and entering a modal editor both retain the newest
// half of the terminal. The trim boundary need not be byte aligned.
static void ddRetainTail(CDoc *d) {
  int trim = d->n - DOC_SIZE / 2;
  for (int i = 0; i < DOC_SIZE / 2; i++) {
    d->data[i] = d->data[trim + i];
    ddSetWrap(d, i, ddWrapAt(d, trim + i));
  }
  d->n -= trim;
  for (int i = 0; i < d->np; i++)
    d->images[i].offset -= trim;
}
typedef struct task {
  struct task *next_task, *last_task;
  I64 win_left, win_right, win_top, win_bottom, win_width, win_height, pix_left, pix_right,
      pix_top, pix_bottom, pix_width, pix_height;
  int raw_mode, display_flags, win_inhibit, cpu, visible, text_attr, border_attr, border_src, title_src;
  CDoc *put_doc, *display_doc, *border_doc;
  char *cur_menu, task_name[48], task_title[100], dir[256], line[512], previous[512];
  int used, caret, waiting, page, new_answer, answer_type, closed, servant;
  U64 rand_seed, task_num;
  int task_flags;
  I64 answer;
  double answer_time, started;
} CTask;
#define MAX_USERS 4
#define BACKGROUND_TASKS 6
#define WORKER_BASE (MAX_USERS + 2)
#define TASK_SLOTS (WORKER_BASE + BACKGROUND_TASKS + 1)
static CTask tasks[TASK_SLOTS], program = {.win_right = 79, .win_bottom = 59}, *Fs = tasks,
                                *sys_winmgr_task, *sys_focus_task, *adam_task;
static CDoc docs[TASK_SLOTS];
static int StrLen(const void *str) {
  const char *p = str;
  int j = 0;
  while (p[j])
    j++;
  return j;
}
static void StrCpy(char *p, const char *s) {
  while ((*p++ = *s++))
    ;
}
typedef struct {
  U8 *body;
  int width_internal, height, color;
  I32 *depth_buf;
  int width, flags, color2;
  struct dc *unused;
  void *brush;
} CDC;
static CDC frame, demo;
static U32 cells[262144];
static struct {
  U32 *text_base;
  CDC *dc2;
  int fp_wall_paper;
} gr = {cells, &frame};
static struct {
  int cols, rows;
  U8 border_chars[14];
} text;
static int ink = 1;
#define TEXT_COLS text.cols
#define TEXT_ROWS text.rows
#define FONT_WIDTH 8
#define FONT_HEIGHT 8

static int muted;
#define UNDERLINE (1 << 16)
#define CENTER (1 << 17)
static void clear() {
  CDoc *d = Fs->put_doc;
  d->n = 0;
  d->np = 0;
  Fs->page = 0;
}
typedef struct {
  CTask *target;
  int length;
  U8 text[512];
  int macro;
} FilterOutput;
static void macroKey(int ch);
static FilterOutput *inputSink;
static int rawConsole(void);
static void rawOutput(int c);
static void RawPutChar(int c) {
  if (inputSink && inputSink->target == Fs) {
    if (inputSink->macro) {
      macroKey(c);
      return;
    }
    if (inputSink->length < 501)
      inputSink->text[inputSink->length++] = c;
    return;
  }
  if (muted || !Fs->put_doc)
    return;
  if (rawConsole()) {
    rawOutput(c);
    return;
  }
  CDoc *d = Fs->put_doc;
  if (c == 9) {
    for (int j = 0; j < 4; j++)
      RawPutChar(32);
    return;
  }
  if (c == 31)
    c = 32;
  if (c < 32 && c != 10)
    return;
  if (d->n >= DOC_SIZE) ddRetainTail(d);
  ddSetWrap(d, d->n, FALSE);
  d->data[d->n++] = (c & 255) | ((ink & 15) << 8) | (Fs->text_attr & 240) << 8 | (ink & ~15);
}
static void screenForeground(int ch, U8 *p, int w);
static U64 screenGlyph(int ch);
#include "display.h"
#include "screen.inc"
#include "tasks.inc"
// GrAsm.HC GrRopEquU8NoClipping. The ISO expansion table turns one
// glyph row into a byte mask, preserving the background under zero bits.
static void rasterForeground(U64 bits,U64 color,const U8 *masks,U8 *p,int w) {
  if (!bits) return;
  for (int y = 0; y < FONT_HEIGHT; ++y, bits >>= 8) {
    U64 old, mask;
    __builtin_memcpy(&mask, masks + 8*(bits & 255), 8);
    __builtin_memcpy(&old, p + y * w, 8);
    U64 value = (old & ~mask) | (color & mask);
    __builtin_memcpy(p + y * w, &value, 8);
  }
}
static void screenForeground(int ch, U8 *p, int w) {
  U64 bits = screenGlyph(ch & 255);
  if (ch & UNDERLINE) bits |= 0xff00000000000000ULL;
  rasterForeground(bits,screenColors[(ch >> 8) & 15],(U8 *)screenBits,p,w);
}
static void screenCell(int ch, U8 *p, int w) {
  screenBackground(ch, p, w);
  screenForeground(ch, p, w);
}
static void puts1(const char *s) {
  while (*s)
    RawPutChar((U8)*s++);
}
static void number(I64 v) {
  U64 n = v;
  if (v < 0) {
    RawPutChar('-');
    n = 0 - n;
  }
  char b[24];
  int j = 0;
  do {
    b[j++] = '0' + n % 10;
    n /= 10;
  } while (n);
  while (j)
    RawPutChar(b[--j]);
}
#define AbsI64(a) ((a) < 0 ? -(a) : (a))
static int ClampI64(int a, int l, int h) { return a < l ? l : a > h ? h : a; }
static int SignI64(int a) { return (a > 0) - (a < 0); }
typedef short I16;
typedef unsigned short U16;
// The mounted and prelinked random functions use the same packed CTask.
static U64 taskRandomRead(CTask *task);
static U64 taskRandomWrite(CTask *task,U64 value);
static Bool taskRandomMode(CTask *task,int bit,int change);
#define GetTSC ((U64)(clockms() * 1000000))
#define ToF64(v) ((double)(v))
#define F64 double
#undef Bt
#define Bt(p, n) ((*(p) >> (n)) & 1)
#define LBts(p, n) (*(p) |= (1 << (n)))
#define LBtr(p, n) (*(p) &= ~(1 << (n)))
#include "rand.inc"
#undef LBts
#undef F64
static Bool gxLinePlot(U8 *, I64, I64, I64);
#define GrLinePlot gxLinePlot
#include "primitives.h"
#define GREEN 2
#pragma pack(push, 1)
typedef struct {
  U8 type;
  I32 x1, y1, x2, y2;
} CSprite;
#pragma pack(pop)
#include "graphics.inc"
static int anim, scanned;
HOST("resume") I64 resume(void);
#define SPG_TYPE_MASK 127
#include "element.inc"
#include "compiler.h"

#include "sprite.h"
#define COMPILER_LEVELS 5
static int jitDepth;
static int started, trap;
API void failed() { trap = 1; }
static int match(char *a, const char *b) {
  while (*b && *a == *b)
    a++, b++;
  return !*b;
}
static int equal(const char *a, const char *b) {
  while (*a && *a == *b)
    a++, b++;
  return *a == *b;
}
#include "disk.h"
static void message(char *s) {
  ink = 4;
  puts1(s);
  RawPutChar(10);
  ink = 1;
}

static void printColor(int c, const char *s) {
  int old = ink;
  ink = c;
  puts1(s);
  ink = old;
}
#include "floatprint.h"
#include "desktop.h"
typedef signed char I8;
#include "math.inc"
#include "mathmore.inc"
#include "editor.h"
#include "heap.h"
#include "real.h"
#include "filehandles.h"
#include "fileutils.h"
#include "services.h"
#include "commands.h"
#include "session.h"
#include "aot.h"
#ifdef CHECK_SOURCES
API int checkFile() {
  Fs = tasks + 2;
  if (!drive.root_clus && !RedSeaInit(&drive))
    return -2;
  return fileIO((char *)readbuf, NULL) ? (int)readSize : -1;
}
API int checkSource() {
  Fs = tasks + 2;
  env = &trial;
  memset(env, 0, sizeof *env);
  init_ops();
  int size = programCompile((char *)readbuf);
  if (!size)
    return -1 - J.t[J.err - 1].start;
  return size;
}
API U8 *checkedBytes() { return code; }
API U8 *sourceBuffer() { return readbuf; }
#endif

#ifdef CHECK_HEAP
#include "heapcheck.h"
#endif
