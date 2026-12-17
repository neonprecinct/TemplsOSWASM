// Single-threaded Wasm replacements for Kernel/StrA's assembly routines,
// Kernel/KUtils and KernelB.HH intrinsics. The generated HolyC bodies below
// use native pointers. Only these adapters accept i64 addresses from guest code.
#include "stringlibmaps.inc"
// Kernel/StrA declares separate 16-word arrays. A scalar read or
// subscript must stop at the end of its table, just like a bit test.
static int bitmapRemaining(U32 addr) {
  U32 off=addr-(U32)strMaps;
  return off<sizeof strMaps ? sizeof strMaps[0]-off%sizeof strMaps[0] : 0;
}
static int bitmapDefault(char *name,I64 *value) {
  static const char *names[]={
#include "stringmapnames.inc"
  };
  _Static_assert(ITEMS(names)==ITEMS(strMaps),"Kernel character tables");
  for(int i=0;i<ITEMS(names);i++)
    if(equal(name,names[i])) {
      *value=(U32)strMaps[i];
      return 1;
    }
  return 0;
}
static I64 strFail(void) {
  memoryFault = 1;
  return 0;
}
static F64 strReal(I64 v) {
  F64 d;
  memcpy(&d, &v, 8);
  return d;
}
static Bool bitmapBit(const U32 *p, U32 n) { return (p[n >> 5] >> (n & 31)) & 1; }
static U8 *bitSpan(I64 a, I64 bit, I64 count, Bool write) {
  I64 n = available(a, write);
  if (bit < 0 || count < 0 || count > 32 || bit > n * 8 - count) {
    strFail();
    return NULL;
  }
  return (U8 *)(U32)a + (bit >> 3);
}
static I64 bitChange(I64 a, I64 bit, int operation) {
  U8 *p = bitSpan(a, bit, 1, operation != 0);
  if (!p)
    return 0;
  U8 mask = 1 << (bit & 7);
  Bool was = !!(*p & mask);
  if (operation == 1)
    *p |= mask;
  else if (operation == 2)
    *p &= ~mask;
  else if (operation == 3)
    *p ^= mask;
  return was;
}
static I64 bitField(I64 a, I64 bit, I64 size, U32 pattern, Bool write) {
  U8 *p = bitSpan(a, bit, size, write);
  if (!p || !size)
    return 0;
  U64 v = 0;
  int bytes = ((bit & 7) + size + 7) >> 3;
  memcpy(&v, p, bytes);
  if (write) {
    v |= (U64)pattern << (bit & 7);
    memcpy(p, &v, bytes);
  }
  return (v >> (bit & 7)) & ((1ULL << size) - 1);
}
static I64 typedFill(I64 a, I64 v, I64 n, int width) {
  if (n < 0 || n > 0x7fffffff / width)
    return strFail();
  U8 *p = checked(a, n * width, 1);
  if (!p)
    return 0;
  if (width == 1)
    memset(p, v, n);
  else
    for (I64 i = 0; i < n; i++)
      memcpy(p + width * i, &v, width);
  // Just like _MEMSET, the typed routines return the next element.
  return a + n * width;
}
static I64 typedExchange(I64 a, I64 b, int width, Bool swap) {
  U8 *p = checked(a, width, 1);
  U8 *q = swap ? checked(b, width, 1) : (U8 *)&b;
  if (!p || !q)
    return 0;
  U64 old = 0;
  memcpy(&old, p, width);
  memcpy(p, q, width);
  if (swap)
    memcpy(q, &old, width);
  return old;
}

static I64 strCompare(const U8 *a, const U8 *b, I64 n, Bool fold) {
  while (n-- > 0) {
    int av = *a++, bv = *b++;
    if (fold) {
      av = ToUpper(av);
      bv = ToUpper(bv);
    }
    if (av != bv)
      return av > bv ? 1 : -1;
    if (!av)
      break;
  }
  return 0;
}
static I64 StrNCmp(const U8 *a, const U8 *b, I64 n) { return strCompare(a, b, n, FALSE); }
static I64 StrNICmp(const U8 *a, const U8 *b, I64 n) { return strCompare(a, b, n, TRUE); }
static I64 StrICmp(const U8 *a, const U8 *b) { return StrNICmp(a, b, 0x7fffffff); }
static I64 strCounted(I64 a, I64 b, I64 n, Bool fold) {
  if (n < 0)
    return strFail();
  if (!n)
    return 0;
  if (available(a, 0) < n)
    literal(a);
  if (available(b, 0) < n)
    literal(b);
  if (memoryFault || !a || !b || a == -1 || b == -1)
    return strFail();
  return strCompare((U8 *)(U32)a, (U8 *)(U32)b, n, fold);
}
static U8 *matchString(U8 *needle, U8 *p, Bool fold) {
  if (!needle || !p)
    return NULL;
  int n = StrLen(needle);
  if (!n)
    return p;
  while (*p) {
    if (!strCompare(p, needle, n, fold))
      return p;
    ++p;
  }
  return NULL;
}
static U8 *StrMatch(U8 *needle, U8 *p) { return matchString(needle, p, FALSE); }
static U8 *StrIMatch(U8 *needle, U8 *p) { return matchString(needle, p, TRUE); }

// A TempleOS Lst terminates with an empty member. Check the full list,
// not only the first string. @-aliases share the preceding member's index.
static U8 *checkedList(I64 a) {
  I64 n = available(a, 0);
  U8 *p = (U8 *)(U32)a;
  if (!a)
    return NULL;
  for (I64 i = 0; i < n; i++)
    if (!p[i] && (!i || !p[i - 1]))
      return p;
  strFail();
  return NULL;
}
static Bool overlaps(I64 a, I64 n, I64 b, I64 m) { return a < b + m && b < a + n; }
static I64 removeToken(I64 a, I64 b, I64 dst, int mode) {
  char *src = literal(a), *marker = literal(b);
  I64 n = StrLen(src) + 1;
  if (memoryFault || !checked(a, n, 1))
    return 0;
  char *out = NULL;
  if (dst) {
    char *at = mode == 2 ? FileExtDot(src)
               : mode    ? StrLastOcc(src, marker)
                         : StrFirstOcc(src, marker);
    I64 cap = mode == 2 && !at ? 1 : !at ? n : mode ? StrLen(at + 1) + 1 : at - src + 1;
    out = (char *)checked(dst, cap, 1);
    if (!out || overlaps(a, n, dst, cap) || (b && overlaps(b, StrLen(marker) + 1, dst, cap)))
      return strFail();
  }
  if (mode == 2)
    return (U32)FileExtRem(src, out);
  if (mode)
    return (U32)StrLastRem(src, marker, out);
  return (U32)StrFirstRem(src, marker, out);
}
static U8 *modifiedString(I64 a) {
  char *s = literal(a);
  return memoryFault ? NULL : checked(a, StrLen(s) + 1, 1);
}
static Bool strFlagAppend(U8 *dst, U8 *s) {
  I64 len = StrLen(dst), n = s ? StrLen(s) : 0;
  if (!checked((U32)dst, len + n + 2, 1))
    return FALSE;
  dst[len++] = '+';
  if (n)
    memcpy(dst + len, s, n);
  dst[len + n] = 0;
  return TRUE;
}
static Bool scanPutString(I64 pp, U8 *s, I64 n) {
  I64 p = memoryAccess(MEM_READ, pp, 8, 0, 0, 0);
  if (memoryFault)
    return FALSE;
  U8 *dst = checked(p, n + 1, 1);
  if (!dst)
    return FALSE;
  memcpy(dst, s, n + 1);
  return TRUE;
}
static char *addSuffix(char *s, char *ext) {
  int n = StrLen(s);
  s[n++] = '.';
  StrCpy(s + n, ext);
  return s;
}
static I64 DefineMatch(U8 *, U8 *, I64);
#include "stringlib.inc"

static I64 scanCall(I64 a, I64 b, I64 *values) {
  // A destination may point into either argument. Parse private copies to
  // keep an earlier assignment from altering later format or input bytes.
  U8 *s = StrNew((U8 *)literal(a), NULL), *fmt = StrNew((U8 *)literal(b), NULL);
  I64 answer = 0;
  if (!memoryFault && s && fmt) {
    U8 *p = StrScan(s, fmt, 4, values);
    if (p)
      answer = a + (p - s);
  }
  Free(s);
  Free(fmt);
  return answer;
}
static I64 numberFromString(I64 a, I64 radix, I64 out, Bool real) {
  U8 *s = (U8 *)literal(a), *end = s;
  if (memoryFault)
    return 0;
  I64 v = real ? realBits(Str2F64(s, &end)) : Str2I64(s, radix, &end);
  if (out)
    memoryAccess(MEM_UPDATE, out, 8, a + (end - s), '=', 0);
  return v;
}
static I64 flagCall(I64 a, I64 b, I64 c, Bool scan) {
  U8 *lst = checkedList(b);
  if (!lst || !checked(a, 1, 1))
    return 0;
  I64 n = 0;
  while (lst[n])
    n += StrLen(lst + n) + 1;
  if (overlaps(a, available(a, 1), b, n + 1))
    return strFail();
  U8 *dst = (U8 *)(U32)a;
  if (scan) {
    U8 *s = StrNew((U8 *)literal(c), NULL);
    if (s && !memoryFault)
      ScanFlags(dst, lst, s);
    Free(s);
    return 0;
  }
  return (U32)StrPrintFlags(dst, lst, c);
}
