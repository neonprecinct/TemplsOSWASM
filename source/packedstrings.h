// Read-only literals are reconstructed from Wasm constants. A saved
// CmpBuf module must not embed offsets into the compiler's temporary
// heap. Equal byte strings share one bounded, immutable session record.
enum { PACKED_SHARED = 3775, PACKED_STRING = 3779 };
static struct { int offset, length; } literalRecords[1024];
// Like packed locals, reserve an inaccessible byte after every literal.
// LexGetChar advances past the terminator, then restores src-1 at EOF.
// The one-past pointer must not alias the next record in packedOffset.
static U8 literalBytes[131072 + ITEMS(literalRecords)];
static int literalUsed, literalCount;
static int literalAvailable(U32 off) {
  int low = 0, high = literalCount;
  while (low < high) {
    int i = (low+high)/2;
    if (off < literalRecords[i].offset) high = i;
    else if (off >= literalRecords[i].offset + literalRecords[i].length) low = i+1;
    else return literalRecords[i].offset + literalRecords[i].length - off;
  }
  return -1;
}
static U32 packedString(I64 n, I64 offset, I64 c, I64 d, I64 e, I64 f) {
  static U8 bytes[8192];
  static int used;
  I64 chunk[4] = {c,d,e,f};
  if (!offset) used = 0;
  if (n < 1 || n > sizeof bytes || used != offset || used >= n) goto fail;
  int next = n-used > sizeof chunk ? sizeof chunk : n-used;
  memcpy(bytes+used,chunk,next);
  used += next;
  if (used != n) return 0;
  used = 0;
  if (bytes[n-1]) goto fail;
  for (int i=0; i<literalCount; i++) {
    if (literalRecords[i].length != n) continue;
    U8 *text = literalBytes + literalRecords[i].offset;
    int j=0;
    while (j<n && bytes[j]==text[j]) j++;
    if (j==n) return (U32)text;
  }
  if (literalCount >= ITEMS(literalRecords) || n > 131072-(literalUsed-literalCount)) goto fail;
  U8 *dest = literalBytes+literalUsed;
  memcpy(dest,bytes,n);
  literalRecords[literalCount].offset=literalUsed;
  literalRecords[literalCount++].length=n;
  literalUsed+=n+1;
  return (U32)dest;
fail:
  memoryFault = 1;
  return 0;
}
