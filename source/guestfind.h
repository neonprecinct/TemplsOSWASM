// The guest stores eight-byte HolyC pointers in CDirEntry. The upper word
// is validated before native wasm32 code follows any guest-supplied link.
typedef struct GfEntry {
  struct GfEntry *next;
  U32 next_hi;
  struct GfEntry *parent;
  U32 parent_hi;
  struct GfEntry *sub;
  U32 sub_hi;
  U8 *full_name;
  U32 name_hi;
  U8 *user_data;
  U32 data_hi;
  U64 user_data2;
  union {
    CDirEntry record;
    struct {
      U16 attr;
      char name[38];
      I64 clus, size, date;
    };
  };
} GfEntry;
_Static_assert(sizeof(GfEntry) == 112 && __builtin_offsetof(GfEntry, record) == 48,
               "CDirEntry ABI");

static GfEntry *gfNode(U64 addr) {
  if (addr > 0xffffffffU || MSize((U8 *)(U32)addr) < sizeof(GfEntry))
    return NULL;
  GfEntry *n = (GfEntry *)(U32)addr;
  // Name comparison uses the fixed 38-byte fields in KernelA.
  for (int i = 0; i < 38; i++)
    if (!n->name[i])
      return n;
  return NULL;
}
static GfEntry *gfValidate(U64 addr, int kind) {
  GfEntry *n = gfNode(addr);
  if (!n || n->next_hi || n->sub_hi || n->name_hi || (kind == 2 && n->data_hi))
    return NULL;
  if (n->full_name && !MSize(n->full_name))
    return NULL;
  if (kind == 2 && n->user_data && !MSize(n->user_data))
    return NULL;
  return n;
}
// A malformed guest tree must fail before the first link is changed or
// node released. Track addresses once, including owned string allocations.
static U32 gfSeen[65536];
static Bool gfMark(U32 p) {
  if (!p)
    return TRUE;
  U32 slot = ((p >> 3) * 2654435761u) >> 16;
  for (int i = 0; i < 65536; i++, slot = (slot + 1) & 65535) {
    if (!gfSeen[slot]) {
      gfSeen[slot] = p;
      return TRUE;
    }
    if (gfSeen[slot] == p)
      return FALSE;
  }
  return FALSE;
}
static Bool gfTree(GfEntry *n, int kind, int depth) {
  if (depth > 128)
    return FALSE;
  while (n) {
    if (!gfValidate((U32)n, kind) || !gfMark((U32)n) || !gfMark((U32)n->full_name) ||
        (kind == 2 && !gfMark((U32)n->user_data)))
      return FALSE;
    if (n->sub && !gfTree(n->sub, kind, depth + 1))
      return FALSE;
    n = n->next;
  }
  return TRUE;
}
static GfEntry *gfSafeTree(U64 p, int kind) {
  memset(gfSeen, 0, sizeof gfSeen);
  return p <= 0xffffffffU && gfTree((GfEntry *)(U32)p, kind, 0) ? (GfEntry *)(U32)p : NULL;
}
static GfEntry *gfRedSeaFilesFind(char *, I64, char *, GfEntry *, int);
static Bool gfFileFind(char *, I64, I64);
#include "guestfind.inc"

static GfEntry *gfRedSeaFilesFind(char *files_find_mask, I64 fuf_flags, char *dir,
                                  GfEntry *parent, int depth) {
  if (depth > 128 || StrLen(dir) > 470)
    return NULL;
  // Reuse the same V5.03 RedSea walker as the live directory browser. It
  // materializes one directory. Transfer the selected path allocations.
  DdFile *list = RedSeaFilesFind("*", 0, dir);
  GfEntry *res = NULL;
  while (list) {
    DdFile *item = list;
    list = list->next;
    GfEntry *tmpde = (GfEntry *)CAlloc(sizeof(GfEntry), NULL);
    if (!tmpde) {
      DirTreeDel(item);
      gfDirTreeDel(res);
      return NULL;
    }
    tmpde->record = item->record;
    tmpde->full_name = (U8 *)item->full_name;
    tmpde->parent = parent;
    Free((U8 *)item);
    gfSelectEntry(&res, tmpde, files_find_mask, fuf_flags, depth);
  }
  return res;
}
static Bool gfWriteRecord(I64 dst, CDirEntry *de, char *dir) {
  if (!dst)
    return TRUE;
  U8 *out = checked(dst, sizeof(GfEntry), 1);
  if (!out)
    return FALSE;
  memset(out, 0, sizeof(GfEntry));
  if (!de)
    return FALSE;
  U8 *full_name = MAlloc(StrLen(dir) + StrLen((char *)de->name) + 5, NULL);
  if (!full_name)
    return FALSE;
  char *s = (char *)full_name;
  StrCpy(s, pathDrive(dir)==&drive?"T:":"");
  StrCpy(s + StrLen(s), dir);
  pathAppendSlash(s);
  StrCpy(s + StrLen(s), (char *)de->name);
  memcpy(out + __builtin_offsetof(GfEntry, record), de, sizeof(*de));
  putWorld(out + __builtin_offsetof(GfEntry, full_name), (U32)full_name, 8);
  return TRUE;
}
static Bool gfContext(char *input, char *dir, char *mask, int make_mask) {
  char absolute[512], buf[512], rest[512];
  if (!input || StrLen(input) > 510)
    return FALSE;
  StrCpy(buf, input);
  if (StrOcc(buf, ';')) {
    StrCpy(rest, input);
    StrFirstRem(rest, ";", buf);
  } else
    *rest = 0;
  if (*buf && buf[1] == ':' && *buf == 't')
    *buf = 'T';
  if (!fileNameAbs(buf, absolute) || readContext(absolute, dir, mask) < 0)
    return FALSE;
  if (*rest) {
    if (StrLen(mask) + StrLen(rest) > 509)
      return FALSE;
    StrCpy(mask + StrLen(mask), ";");
    StrCpy(mask + StrLen(mask), rest);
  }
  if (make_mask) {
    if (!*mask)
      StrCpy(mask, "*");
    else if (readDirectory(absolute)) {
      if (!dirNameAbs(buf, absolute))
        return FALSE;
      StrCpy(dir, absolute + (*absolute=='T'?2:0));
      StrCpy(mask, "*");
    }
  }
  return TRUE;
}
static void gfSortAt(I64 ref, I64 key) {
  U8 *p = checked(ref, 8, 1);
  if (!p || (key != 0 && key != 1))
    return;
  GfEntry *head = gfSafeTree(getWorld(p, 8), 1);
  if (head) {
    gfDirFilesSort(&head, key);
    putWorld(p, (U32)head, 8);
  }
}
static I64 gfFlattenAt(I64 addr, I64 ref, I64 flags) {
  U8 *p = checked(ref, 8, 1);
  GfEntry *head = gfSafeTree(addr, 1), *out = NULL;
  if (!p || !head)
    return 0;
  GfEntry **last = gfDirFilesFlatten(head, &out, flags);
  if (!checked(ref, 8, 1))
    return 0;
  putWorld(p, (U32)out, 8);
  return last == &out ? ref : (U32)last;
}
#include "guestfindlookup.inc"

#include "filepage.h"
