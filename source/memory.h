// HolyC pointers are i64 values holding Wasm32 offsets. Never silently truncate
// an out-of-range integer. Objects must be in a live allocation, a scalar
// variable, or the current read-only literal pool.
static int memoryFault;
// Small, checked stack slots for synchronous HolyC calls. Each activation
// has a private base and addresses one slot per declared scalar or vector.
// Re-entering a declaration in a loop therefore reuses its own storage.
static U64 automaticSlots[8192][3];
static U8 automaticSizes[ITEMS(automaticSlots)];
static U32 automaticTop;
static I64 automaticObject(I64 size, U64 mark, I64 index) {
  U32 base = mark ? (mark >> 32) - 1 : automaticTop;
  if (base > automaticTop || (U64)index >= ITEMS(automaticSlots) - base ||
      (U64)size > sizeof automaticSlots[0]) {
    memoryFault = 1;
    return 0;
  }
  if (!size) {
    automaticTop = base;
    return 0;
  }
  U32 slot = base + index;
  if (slot >= automaticTop) {
    memset(automaticSizes + automaticTop, 0, slot - automaticTop);
    automaticTop = slot + 1;
  }
  memset(automaticSlots[slot], 0, size);
  automaticSizes[slot] = size;
  return ((U64)(base + 1) << 32) | (U32)automaticSlots[slot];
}
#include "packedstorage.h"
#include "packedstrings.h"
// The task text layer is separate from the desktop's retained cells. Only
// its visible rows and columns, and the 256 ISO glyphs, are addressable.
static U32 gxTextBase[ITEMS(cells)];
static int gxTextActive;
static U8 gxTextDirty[ITEMS(cells)];
static int gxCols(void) { return J.layerCols ? J.layerCols : TEXT_COLS; }
static int gxRows(void) { return J.layerRows ? J.layerRows : TEXT_ROWS; }
static I64 gxLightRemaining(U32 address);
#include "mem32.h"
static I64 mem64Inspect(U32 addr);
// The three optional retained volume headers are read-only guest data.
static U8 mediaHeaders[3][BLK_SIZE];
static I64 gdHeaderRemaining(U32 offset);
static int bitmapRemaining(U32 addr);
// Stable, immutable access descriptions. Presence and writability are
// snapshots. All actual reads and writes check the live span again.
static const I64 spanRights[3]={0,1,3};
static I64 available(I64 p, int write) {
  if ((U64)p > 0xffffffffU)
    return -1;
  U32 addr = p;
  U32 metadata=addr-(U32)mediaHeaders;
  if(metadata<sizeof mediaHeaders)return write ? -1 : gdHeaderRemaining(metadata);
  // The allocator owns the whole arena. A pointer inside it cannot
  // designate a mapped guest global, device field, stack or text cell.
  if (addr - (U32)region.arena < sizeof region.arena)
    return heapRemaining((U8 *)addr);
  int map=bitmapRemaining(addr);
  if (map) return write ? -1 : map;
  if (addr-(U32)devMemory.lower<sizeof devMemory.lower)
    return mem64Inspect(addr);
  if (addr-(U32)mem32Pool<=MEM32_SIZE)
    return mem32Inspect(addr,0);
  U32 frameOffset = addr - (U32)J.traceFrames;
  if (frameOffset < sizeof J.traceFrames)
    return !write && frameOffset < J.frameCount * 16
               ? (I64)(J.frameCount * 16 - frameOffset)
               : -1;
  if (addr-(U32)packedBytes<sizeof packedBytes)
    return packedRemaining(addr-(U32)packedBytes);
  U32 offset = addr - (U32)automaticSlots;
  if (offset < sizeof automaticSlots) {
    U32 slot = offset / sizeof automaticSlots[0];
    U32 pos = offset % sizeof automaticSlots[0];
    if (slot >= automaticTop || !automaticSizes[slot] || pos > automaticSizes[slot])
      return -1;
    return automaticSizes[slot] - pos;
  }
  if (addr-(U32)literalBytes < sizeof literalBytes)
    return write ? -1 : literalAvailable(addr-(U32)literalBytes);
  U32 fv=addr-(U32)fileViews;
  if(fv<sizeof fileViews){
    U32 offset=fv%sizeof fileViews[0];
    return fileSlot(addr-offset)?(I64)(sizeof fileViews[0]-offset):-1;
  }
  U32 block=addr-(U32)fileBlocks;
  if(block<sizeof fileBlocks)
    return openFiles[block/512].token?512-(I64)(block%512):-1;
  U32 path=addr-(U32)fileNames;
  if(path<sizeof fileNames)
    return !write && openFiles[path/512].token?512-(I64)(path%512):-1;
  U32 cell = addr - (U32)gxTextBase;
  U32 span = gxCols() * gxRows() * sizeof(U32);
  if (span<=sizeof gxTextBase && cell<span) return span-cell;
  U32 glyph = addr-(U32)sys_font_std;
  if (!write && glyph<sizeof sys_font_std) return sizeof sys_font_std-glyph;
  // Packed $IB$ data is immutable during a compilation. A subpointer
  // may address the rest of its own record, never the neighboring image.
  if (!write && addr - (U32)attachments < sizeof attachments) {
    for (int j = jitDepth; j >= 0; --j) {
      U32 offset = addr - (U32)attachments[j].data;
      if (offset >= attachments[j].used) continue;
      for (int k = 0; k < attachments[j].count; ++k) {
        GraphicObject *obj = &attachments[j].objects[k];
        if (offset - obj->pos < obj->len) return obj->len - (offset - obj->pos);
      }
    }
    return -1;
  }
  U32 rights=addr-(U32)spanRights;
  if (rights<sizeof spanRights)
    return write ? -1 : (I64)(8-(rights&7));
  U32 mapping = addr - (U32)&guestMap;
  if (mapping < sizeof guestMap)
    return write ? -1 : (I64)(sizeof guestMap - mapping);
  if (addr - (U32)&world < sizeof world)
    return (U32)&world + sizeof world - addr;
  // The display stack owns the live cell ranks. Guest code may view the
  // current text grid without gaining access to unused cells or task IDs.
  U32 bits = addr - (U32)&windowUncovered;
  if (!write && bits < sizeof windowUncovered) return sizeof windowUncovered - bits;
  U32 ranks = (U32)addr - (U32)windowOwners;
  U32 bytes = text.cols * text.rows * sizeof(U16);
  if (!write && bytes <= sizeof windowOwners && ranks < bytes)
    return bytes - ranks;
  if (!write && addr - ((U32)nativeData + LITERAL_START) < sizeof nativeData - LITERAL_START)
    return (U32)nativeData + sizeof nativeData - addr;
  if (!write)
    for (int j = jitDepth; j >= 0; j--) {
      U32 offset = addr - (U32)jitFrames[j].str;
      if (offset < (U32)jitFrames[j].sl)
        return jitFrames[j].sl - offset;
    }
  if (addr - (U32)env->v < 8 * env->count)
    return 8 - ((addr - (U32)env->v) % 8);
  I64 light = gxLightRemaining(addr);
  return light < 0 ? heapRemaining((U8 *)addr) : light;
}
#include "mem64.h"
// Check the unscaled subscript before multiplication. The sum must
// remain within the original object's span, including for backwards
// movement from an interior pointer. A non-dereferenced pointer may
// equal one-past, but a subscript must fit one full element.
static I64 packedOffset(I64 base,I64 index,I64 step,I64 subtract,I64 subscript) {
  if (step<1 || step>0x1000000 || index>0xffffffffLL || index< -0xffffffffLL)
    goto fault;
  I64 delta=(subtract ? -index : index)*step;
  // COCFloatConstFind returns byte offsets relative to INVALID_PTR until
  // the layout pass assigns CCodeMisc.addr. Preserve the 64-bit sum for
  // this sentinel only. The checks above bound |delta| below 2^56, so
  // the result cannot name a Wasm32 byte. A subscript still needs storage.
  if (base==0x7fffffffffffffffLL && !subscript)
    return (I64)((U64)base+(U64)delta);
  if ((U64)base>0xffffffffU || !base) goto fault;
  I64 left=available(base,0);
  if (left<0 && index && available(base-1,0)==1) left=0;
  if (left<0) goto fault;
  if (delta< -base || delta>left || (subscript && left-delta<step)) goto fault;
  if (delta<0 && available(base+delta,0)!=left-delta) goto fault;
  return base+delta;
fault:
  memoryFault=1;
  return 0;
}
static U8 *checked(I64 p, I64 len, int write) {
  if (len < 0 || available(p, write) < len) {
    memoryFault = 1;
    return NULL;
  }
  if (write && len && (U32)p - (U32)gxTextBase < sizeof gxTextBase) {
    gxTextActive=1;
    U32 first=(U32)p-(U32)gxTextBase;
    memset(gxTextDirty+(first>>2),1,((first+len+3)>>2)-(first>>2));
  }
  return (U8 *)(U32)p;
}
static char *literal(I64 p) {
  if (!p || p == -1)
    return "";
  I64 n = available(p, 0);
  char *s = (char *)(U32)p;
  for (I64 i = 0; i < n; i++)
    if (!s[i])
      return s;
  memoryFault = 1;
  return "";
}
// Published global pointers must outlive this compilation. A string token
// can contain embedded zero bytes (TempleOS lists, image and lookup data).
// Use the lexical byte count, including the terminator, for the whole token
// or the suffix a pointer expression selected.
static U32 persistLiteral(U32 address) {
  for (int i = 0; i < J.nt; ++i) {
    Token *t = &J.t[i];
    if (t->k != TK_STR || address < t->v || address >= t->v + t->literalLen)
      continue;
    int size = t->v + t->literalLen - address;
    U8 *p = MAlloc(size, NULL);
    if (!p) {
      memoryFault = 1;
      return 0;
    }
    memcpy(p, (U8 *)address, size);
    return (U32)p;
  }
  return (U32)StrNew((U8 *)literal(address), NULL);
}
static I64 extend(U64 x, int w) {
  switch (w) {
  case 1:
    return (U8)x;
  case 2:
    return (U16)x;
  case 4:
    return (U32)x;
  case -1:
    return (I8)x;
  case -2:
    return (I16)x;
  case -4:
    return (I32)x;
  default:
    return x;
  }
}
#include "heapview.h"
static I64 memoryAccess(I64 op, I64 address, I64 width, I64 arg, I64 mode, I64 post) {
  if (op==MEM_READ) updateHeapView(address);
  int n = width < 0 ? -width : width;
  if (n != 1 && n != 2 && n != 4 && n != 8) {
    memoryFault = 1;
    return 0;
  }
  U8 *p = checked(address, n, op == MEM_UPDATE);
  if (!p)
    return 0;
  U64 v = 0;
  memcpy(&v, p, n);
  if (op == MEM_READ)
    return extend(v, width);
  U64 value = arg;
  if (mode >= 1024) {
    F64 a = realValue(v), b = realValue(arg);
    switch (mode - 1024) {
    case '=':
      break;
    case TK_PLUS:
      value = realBits(a + b);
      break;
    case TK_MINUS:
      value = realBits(a - b);
      break;
    case TK_TIMES:
      value = realBits(a * b);
      break;
    case TK_DIVIDE:
      value = realBits(a / b);
      break;
    case TK_MODULO:
      value = realBits(realMod(a, b));
      break;
    default:
      memoryFault = 1;
      return 0;
    }
  } else
    switch (mode) {
    case TK_DIVIDE:
    case TK_MODULO: {
      I64 i = extend(v, width);
      if (!arg || (i == (I64)(1ULL << 63) && arg == -1)) {
        memoryFault = 1;
        return 0;
      }
      value = mode == TK_DIVIDE ? i / arg : i % arg;
      break;
    }
    case TK_BITAND:
      value = v & arg;
      break;
    case TK_BITOR:
      value = v | arg;
      break;
    case TK_BITXOR:
      value = v ^ arg;
      break;
    case TK_LSHIFT:
      value = v << (arg & 63);
      break;
    case TK_RSHIFT:
      value = extend(v, width) >> (arg & 63);
      break;
    case TK_PLUS:
      value = v + arg;
      break;
    case TK_MINUS:
      value = v - arg;
      break;
    case TK_TIMES:
      value = v * arg;
      break;
    }
  memcpy(p, &value, n);
  // A prompt module owns its private funcref table only until the next
  // compilation. Respect draw_it writes through pointers to the task too.
  // SettingsPop also writes a NULL draw_it when returning from
  // a text-only editor. That write must not acquire a graphics
  // surface or hide the document underneath an empty overlay.
  if (n == 8 && value && (J.included || J.libraryUnits) && (U32)p - (U32)world.tasks < sizeof world.tasks) {
    CTask *owner = Fs == &program ? sys_focus_task : Fs;
    if (owner >= tasks && owner < tasks + TASK_SLOTS &&
        p == world.tasks[owner - tasks] + OFF_tasks_draw_it)
      J.drawOwner = (U32)world.tasks[owner - tasks];
  }
  return extend(post ? v : value, width);
}
static CTask *guestOwner(I64 ptr) {
  if (!ptr)
    return NULL;
  for (int i = 0; i < TASK_SLOTS; i++) {
    if (ptr == (U32)world.tasks[i] && TaskValidate(tasks + i))
      return tasks + i;
  }
  memoryFault = 1;
  return NULL;
}
static I64 memoryIndex(I64 base, I64 index, I64 stride, I64 count) {
  if (stride == 8 && (U64)base - (U32)region.arena < sizeof region.arena &&
      index >= 0) {
    I64 span = heapRemaining((U8 *)(U32)base);
    if (index < span / 8 && (!count || index < count))
      return base + index * 8;
    memoryFault = 1;
    return 0;
  }
  I64 left = available(base, 0);
  // Interior heap pointers may index backwards, as in the alignment
  // prefix written by MAllocAligned. Keep declared array bounds strict
  // and require both addresses to belong to the same live allocation.
  if (!count && index < 0 && stride > 0 && left >= 0 && index >= -(base / stride)) {
    CMemUsed *obj = heapLookup((U8 *)(U32)base);
    I64 target = base + index * stride;
    if (obj && heapLookup((U8 *)(U32)target) == obj &&
        heapRemaining((U8 *)(U32)target) >= stride)
      return target;
  }
  if (stride < 1 || index < 0 || (count && index >= count) || left < stride || index > (left - stride) / stride) {
    memoryFault = 1;
    return 0;
  }
  return base + index * stride;
}
// ICModr2 supplies a byte displacement and an unscaled local index.
// Check them separately before multiplication to prevent Wasm i64
// wraparound. An LEA also checks the complete enclosing record.
static I64 memoryOffset(I64 base,I64 index,I64 scale,I64 disp,I64 extent,I64 width) {
  if ((U64)base>0xffffffffU || !base || index< -4294967295LL || index>4294967295LL ||
      disp!=(I32)disp || (U64)extent>0x7fffffffU ||
      (scale!=1 && scale!=2 && scale!=4 && scale!=8) ||
      (width!=1 && width!=2 && width!=4 && width!=8)) {
    memoryFault=1;
    return 0;
  }
  I64 offset=index*scale+disp, left=available(base,0);
  if (left<0 || left<extent || offset>left-width ||
      (extent && (offset<0 || offset>extent-width))) {
    memoryFault=1;
    return 0;
  }
  // The allocation and (when supplied) record both cover this span.
  if (offset>=0) return base+offset;
  // The ordinary negative-index path verifies both ends belong to the
  // same live allocation. Recheck the final typed span, including the
  // case where the base is an interior pointer near the end.
  I64 address=memoryIndex(base,offset,1,extent);
  if (!address || available(address,0)<width) {
    memoryFault=1;
    return 0;
  }
  return address;
}
static void discardExpression(U8 *p);
static void releaseProject(U8 *p);
static I64 memService(I64 op, I64 a, I64 b, I64 c, I64 d, I64 e) {
  U8 *p = (U64)a > 0xffffffffU ? NULL : (U8 *)(U32)a;
  CTask *owner = NULL;
  I64 ownerArg = op == ALIGNED || op == C_ALIGNED ? c :
                 op == ALLOC || op == CALLOC || op == STRNEW || op == COPY_ALLOC ? b : 0;
  if (ownerArg) {
    CHeapCtrl *heap=guestHeap(ownerArg);
    owner = heap ? heap->mem_task : guestOwner(ownerArg);
    if (!owner)
      return 0;
  }
  switch (op) {
  case NEW_OBJECT: {
    if (b == AUTOMATIC) return automaticObject(a,c,d);
    U8 *obj = CAlloc(a, b ? &program : NULL);
    if (!obj)
      memoryFault = 1;
    return (U32)obj;
  }
  case ALLOC:
    return (U32)MAlloc(a, owner);
  case CALLOC:
    return (U32)CAlloc(a, owner);
  case A_ALLOC:
    return (U32)AMAlloc(a);
  case A_CALLOC:
    return (U32)ACAlloc(a);
  case ALIGNED:
    return (U32)MAllocAligned(a, b, owner, d);
  case C_ALIGNED:
    return (U32)CAllocAligned(a, b, owner, d);
  case STRNEW:
    return (U32)StrNew((U8 *)literal(a), owner);
  case A_STRNEW:
    return (U32)AStrNew((U8 *)literal(a));
  case COPY_ALLOC:
    return (U32)MAllocIdent(p, owner);
  case ACOPY_ALLOC:
    return (U32)AMAllocIdent(p);
  case DEALLOC:
    releaseProject(p);
    discardExpression(p);
    Free(p);
    return 0;
  case MSIZE:
    return MSize(p);
  case MSIZE2:
    return MSize2(p);
  case MEMCOPY:
  case MEMCOMPARE: {
    U8 *dst = checked(a, c, op == MEMCOPY), *src = checked(b, c, 0);
    if (!dst || !src)
      return 0;
    if (op == MEMCOPY) {
      // KUtils _MEMCPY always moves forward and returns the advanced
      // destination. Overlapping copies can repeat a shorter pattern.
      // A C library memcpy would be undefined for overlapping ranges.
      if (a < b + c && b < a + c)
        for (I64 i = 0; i < c; i++)
          dst[i] = src[i];
      else if (a != b)
        memcpy(dst, src, c);
      return a + c;
    }
    for (int i = 0; i < c; i++)
      if (dst[i] != src[i])
        return dst[i] < src[i] ? -1 : 1;
    return 0;
  }
  case STRCOPY:
  case STRCAT: {
    char *src = literal(b);
    int off = op == STRCAT ? StrLen(literal(a)) : 0;
    U8 *dest = checked(a, off + StrLen(src) + 1, 1);
    if (dest && !memoryFault)
      StrCpy((char *)dest + off, src);
    return a;
  }
  case BSF:
    return a ? __builtin_ctzll(a) : -1;
  case BSR:
    return a ? Bsr(a) : -1;
  }
  return 0;
}
