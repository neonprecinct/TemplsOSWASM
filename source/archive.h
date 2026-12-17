// Private working structures for Kernel/Compress. The packed public header
// matches the 17-byte V5.03 CArcCompress contained in the source ISO.
#define CT_NONE 1
#define CT_7_BIT 2
#define CT_8_BIT 3
#define ARC_BITS_MAX 12
typedef struct CArcEntry {
  struct CArcEntry *next;
  U16 basecode;
  U8 ch, used;
} CArcEntry;
typedef struct {
  I64 src_pos, src_size, dst_pos, dst_size;
  U8 *src_buf, *dst_buf;
  I64 min_bits, min_table_entry;
  CArcEntry *cur_entry, *next_entry;
  I64 cur_bits_in_use, next_bits_in_use;
  U8 *stk_ptr, *stk_base;
  I64 free_idx, free_limit, saved_basecode, entry_used, last_ch;
  CArcEntry compress[1 << ARC_BITS_MAX], *hash[1 << ARC_BITS_MAX];
} CArcCtrl;
typedef struct __attribute__((packed)) {
  I64 compressed_size, expanded_size;
  U8 compression_type, body[];
} CArcCompress;
_Static_assert(sizeof(CArcCompress) == 17, "archive header");

static void arcBitsPut(CArcCtrl *c, U32 code) {
  // Emit the little-endian bits without word accesses past the buffer.
  I64 off = c->dst_pos >> 3;
  code <<= c->dst_pos & 7;
  while (code && off < (c->dst_size >> 3)) {
    c->dst_buf[off++] |= code;
    code >>= 8;
  }
}
static U32 arcBitsGet(CArcCtrl *c) {
  I64 off = c->src_pos >> 3;
  U32 bits = 0;
  for (int i = 0; i < 3 && off + i < (c->src_size >> 3); i++)
    bits |= (U32)c->src_buf[off + i] << (8 * i);
  return (bits >> (c->src_pos & 7)) & ((1u << c->next_bits_in_use) - 1);
}
static void arcHex(U64 n, int digits) {
  while (digits--)
    RawPutChar("0123456789ABCDEF"[(n >> (digits * 4)) & 15]);
  RawPutChar(' ');
}
// A read-only view avoids importing binary attachments just to count
// lines. Only hard line breaks contribute, irrespective of window size.
#define GE(a) ((GDocEntry *)(U32)(a))
static GDoc *arcTextDoc(U8 *path) {
  if (!path)
    return NULL;
  char *name = literal((U32)path);
  if (memoryFault || !name)
    return NULL;
  U8 *raw = fileIO(name, NULL);
  if (!raw || StrLen((char *)raw) >= sizeof ddBuffer)
    return NULL;
  GDoc *doc = GDocNew(NULL, 0);
  if (!doc)
    return NULL;
  GDocLoad(doc, raw, readSize);
  I64 row = 0;
  for (GDocEntry *e = GE(doc->head.next); e != GE(doc); e = GE(e->next)) {
    e->y = row;
    if (e->type_u8 == DOCT_NEW_LINE)
      row++;
  }
  return doc;
}
// A last code at a width transition can have one extra zero byte
// (Load.HC.Z and F64FileGen.HC.Z in the ISO).
static Bool arcAtEnd(CArcCtrl *c) {
  if (c->stk_ptr != c->stk_base || c->src_pos > c->src_size)
    return FALSE;
  I64 tail = c->src_size - c->src_pos;
  return tail < 8 || (tail == 8 && c->cur_bits_in_use != c->next_bits_in_use &&
                     !c->src_buf[c->src_pos >> 3]);
}
#include "archivecode.inc"
#undef GE
static U32 arcEncode(I64 p, I64 size, I64 target) {
  if (size < 0 || size > sizeof readbuf || (size && !checked(p, size, 0)))
    return 0;
  CTask *owner = guestOwner(target);
  if (target && !owner)
    return 0;
  return (U32)CompressBuf((U8 *)(U32)p, size, owner);
}
static Bool validArchive(CArcCompress *arc, I64 len) {
  const I64 header = sizeof(CArcCompress);
  if (len < header)
    return FALSE;
  if (arc->compressed_size < header || arc->compressed_size > len || arc->expanded_size < 0 ||
      arc->expanded_size > sizeof readbuf || arc->compression_type < CT_NONE ||
      arc->compression_type > CT_8_BIT)
    return 0;
  if (arc->compression_type == CT_NONE) {
    if (arc->expanded_size != arc->compressed_size - header)
      return 0;
  } else if (!arc->expanded_size || arc->compressed_size == header)
    return 0;
  return TRUE;
}
// Validate a disk record with the original streaming HolyC decoder.
// The dictionary and partially emitted codes survive each short output
// window. Neither guest heap allocations nor a whole expanded file are
// needed for a raw directory commit or for preflight of a backup.
static Bool packedRecord(U8 *raw, I64 len) {
  CArcCompress *arc = (CArcCompress *)raw;
  if (!validArchive(arc, len) || arc->compressed_size != len ||
      arc->expanded_size >= sizeof readbuf)
    return FALSE;
  if (arc->compression_type == CT_NONE)
    return TRUE;
  CArcCtrl c = {0};
  U8 stack[1 << ARC_BITS_MAX], window[8192];
  c.stk_base = c.stk_ptr = stack;
  arcInit(&c, arc->compression_type);
  c.src_buf = raw;
  c.src_size = len << 3;
  c.src_pos = sizeof *arc << 3;
  c.dst_buf = window;
  for (I64 left = arc->expanded_size; left; left -= c.dst_size) {
    c.dst_size = left <= sizeof window ? left : sizeof window;
    c.dst_pos = 0;
    ArcExpandBuf(&c);
    if (c.dst_pos != c.dst_size)
      return FALSE;
  }
  return arcAtEnd(&c);
}
// The drive menu borrows the synchronous read scratch buffer, preserving
// its bytes. A candidate backup is never mounted for verification.
API U8 *archiveBuffer(int length) {
  return length >= (int)sizeof(CArcCompress) && length < sizeof readbuf ? readbuf : NULL;
}
API Bool archiveCheck(int length) {
  return archiveBuffer(length) && packedRecord(readbuf, length);
}
static U32 arcDecode(I64 p, I64 target) {
  CArcCompress *arc = (CArcCompress *)(U32)p;
  if (!validArchive(arc, available(p, 0)))
    return 0;
  CTask *owner = guestOwner(target);
  if (target && !owner)
    return 0;
  return (U32)ExpandBuf(arc, owner);
}

// FileRead expands into a fresh allocation, then publishes the same
// NUL-terminated scratch buffer used by all other RedSea reads.
static U8 *expandDiskFile(U8 *raw) {
  CArcCompress *arc = (CArcCompress *)raw;
  if (!validArchive(arc, readSize) || arc->compressed_size != readSize ||
      arc->expanded_size >= sizeof readbuf)
    return NULL;
  U8 *expanded = ExpandBuf(arc, NULL);
  if (!expanded)
    return NULL;
  readSize = arc->expanded_size;
  memcpy(readbuf, expanded, readSize + 1);
  Free(expanded);
  return readbuf;
}

// A compressed write replacing an expanded ISO alias commits to its
// existing slot. RedSeaFileWrite reserves space before releasing old data.
// Edits through the short spelling keep an existing compressed format.
static I64 storeDiskFile(char *dir, char *part, U8 *data, I64 len, I64 date, I64 attr,
                         Bool recode) {
  if (attr & ~(RS_ATTR_COMPRESSED | RS_ATTR_CONTIGUOUS | 0x1227))
    return 0;
  CDirEntry old;
  char *dest = part, *existing = part;
  CDrv *dv=pathDrive(dir);
  if (diskLookup(dv,dv->dir,part,&old,0)) {
    if (old.attr & RS_ATTR_DIR)
      return 0;
    existing = (char *)old.name;
    if (!recode && !IsDotZ(part))
      dest = existing;
  }
  if (dest[0] == '.' || !*dest || StrLen(dest) > 37)
    return 0;
  // Avoid replacing a directory that happens to use the .Z alias.
  CDirEntry conflict;
  if (RedSeaFileFind(dv, dv->dir, (U8 *)dest, &conflict, FUF_JUST_DIRS))
    return 0;
  I64 cluster = writeRedSeaFile(dir, existing, dest, data, len, date, attr);
  if (cluster && !equal(dest, existing)) {
    memset(slot->name, 0, sizeof slot->name);
    StrCpy((char *)slot->name, dest);
  }
  return cluster;
}
