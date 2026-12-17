// The two Adam/ABlkDev/ADskA.HC functions execute from the Wasm table.
// Check both trees before CopyTree enters its first directory context.
// The browser's contiguous RedSea directories have a fixed slot count.
typedef struct {
  I64 records, sectors;
  char *mask;
} TreePlan;

// DirContextNew trims control characters and outer spaces. Reject paths
// that would change between preflight and execution. In particular an
// invalid destination mask would leave its parent as the current directory.
static Bool treePathText(char *path) {
  I64 n = StrLen(path);
  if (!n || n > 510 || *path == ' ' || path[n - 1] == ' ')
    return FALSE;
  for (int i = 0; i < n; i++)
    if ((U8)path[i] < 32 || path[i] == 127)
      return FALSE;
  return TRUE;
}
static Bool treeName(char *name) {
  return treePathText(name) && *name != '.' && !equal(name, "~") && FileNameChk((U8 *)name) &&
         !StrFirstOcc(name, ":*?;");
}

static Bool treeWithin(char *parent, char *path) {
  I64 n = StrLen(parent);
  return match(path, parent) && (n == 3 || !path[n] || path[n] == '/');
}

static I64 treeBlocks(I64 count) { return count <= 61 ? 8 : (count + 3 + 7) / 8; }

static int treeSlots(CDrv *dv, int block) {
  CDirEntry *dir = (CDirEntry *)(driveBytes(dv) + block * 512);
  int slots = dir->size / sizeof(*dir) - 3, free = slots;
  for (int i = 2; i < slots + 2 && dir[i].name[0]; i++)
    if (!(dir[i].attr & RS_ATTR_DELETED))
      free--;
  return free;
}

// Count the names that will be selected by FilesFind(mask,FUF_RECURSE).
// Directories are always selected, including empty ones. Check the same
// wildcard matcher used by FilesFind and both spellings of archives.
static int treePlanDir(TreePlan *plan, char *src, int srcBlock, char *dst, int dstBlock,
                       int depth) {
  if (depth > 128 || StrLen(dst) > 254 || StrLen(src) > 254)
    return -1;
  CDirEntry *dir = (CDirEntry *)(driveBytes(pathDrive(src)) + srcBlock * 512);
  int count = 0, needed = 0;
  plan->records++;
  for (int i = 2; i < dir->size / 64 && dir[i].name[0]; i++) {
    CDirEntry *entry = dir + i, old;
    if (entry->attr & RS_ATTR_DELETED)
      continue;
    char *name = (char *)entry->name, in[512], out[512];
    if (!copyChild(in, src, name) || !copyChild(out, dst, name))
      return -1;
    Bool folder = !!(entry->attr & RS_ATTR_DIR);
    if (!folder && !FilesFindMatch(in, plan->mask, 0))
      continue;
    if (!treeName(name))
      return -1;
    if (++count > 8192)
      return -1;
    Bool exists = dstBlock && diskLookup(pathDrive(dst),dstBlock, name, &old, 0);
    if (exists && !!(old.attr & RS_ATTR_DIR) != folder)
      return -1;
    if (!exists)
      needed++;
    if (folder) {
      if (treePlanDir(plan, in, entry->clus, out, exists ? old.clus : 0, depth + 1) < 0)
        return -1;
    } else {
      // Reserve space for a replacement before releasing its previous extent.
      plan->sectors += (entry->size + 511) / 512;
      plan->records++;
    }
  }
  if (dstBlock) {
    if (needed > treeSlots(pathDrive(dst),dstBlock))
      return -1;
  } else
    plan->sectors += treeBlocks(count);
  return count;
}

// Validate missing ancestors and their first parent without creating
// anything. New intermediate directories have the normal 8-sector size.
static Bool treeParents(TreePlan *plan, char *dst) {
  CDrv *dv = pathDrive(dst);
  int parent = dv->root_clus;
  char parts[512], name[512];
  StrCpy(parts, dst + 3);
  while (*parts) {
    StrFirstRem(parts, "/", name);
    if (!treeName(name))
      return FALSE;
    CDirEntry child;
    if (parent && diskLookup(dv,parent, name, &child, 0)) {
      if (!(child.attr & RS_ATTR_DIR))
        return FALSE;
      parent = child.clus;
    } else {
      if (parent && !treeSlots(dv,parent))
        return FALSE;
      if (*parts)
        plan->sectors += 8;
      parent = 0;
    }
  }
  return TRUE;
}

static I64 guardCopyTree(StaticCall body, I64 a, I64 b, I64 noMask, U32 sourceId) {
  char src[512], dst[512], mask[512], absolute[512];
  char *from = literal(a), *to = literal(b);
  if (memoryFault || !treePathText(from) || !treePathText(to) || !dirNameAbs(to, dst) ||
      *dst == 'M' || StrLen(dst) > 254)
    return 0;
  if (noMask) {
    if (!dirNameAbs(from, src))
      return 0;
    StrCpy(mask, "*");
  } else {
    char dir[512];
    if (!gfContext(from, dir, mask, TRUE) || StrLen(dir) > 252)
      return 0;
    StrCpy(src, pathDrive(dir)==&drive?"T:":"");
    StrCpy(src + StrLen(src), dir);
  }
  if (*src=='F' || *dst=='F' || !treePathText(src) || !treePathText(mask))
    return 0;
  int srcBlock = readDirectory(src);
  if (!srcBlock || StrLen(src) > 254 || treeWithin(src, dst) || treeWithin(dst, src))
    return 0;
  int dstBlock = readDirectory(dst);
  TreePlan plan = {.mask = mask};
  if (!treeParents(&plan, dst))
    return 0;
  int count = treePlanDir(&plan, src, srcBlock, dst, dstBlock, 0);
  if (count < 0 || plan.sectors > (RedSeaUnusedDrvSpace(*dst) >> 9))
    return 0;
  if (noMask)
    StrCpy(absolute, src);
  else if (!copyChild(absolute, src, mask))
    return 0;
  U8 *source = StrNew((U8 *)absolute, NULL);
  U8 *target = StrNew((U8 *)dst, NULL);
  I64 copied = 0;
  if (!source || !target)
    goto done;
  // The ISO requests LinkedLstCnt(sub) slots on every recursive DirMk.
  // Preallocate the root as well if it exceeds the implicit Cd limit.
  if (!dstBlock && count > 61) {
    char parent[512], dir[512];
    StrCpy(parent, dst);
    StrLastRem(parent, "/", NULL);
    if (parent[2] && !resolveDrivePath(pathDrive(dst),dir,parent+2,TRUE))
      goto done;
    if (!accessSized(dst, NULL, 2, count))
      goto done;
  }
  copied = body((U32)source, (U32)target, noMask, 0, 0, 0, 0);
  linkedReturns[sourceId] = 1;
done:
  Free(source);
  Free(target);
  // CopyTree2 initializes res=1 per directory in V5.03.
  return copied == plan.records ? copied : 0;
}
#include "ramcopy.h"
#include "installstage.h"
