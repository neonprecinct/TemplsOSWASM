// Compress a filtered copy of the live tree before computing the ISO
// geometry. A prepared GfEntry owns its optional CArcCompress via user_data.
// No working T: directory is created, changed or removed by this pass.
static Bool distroCopyNode(GfEntry *entry, CDirEntry *dst) {
  if (!entry->user_data)
    return stageCopySingle(&drive,&entry->record,dst,entry->name,FALSE);
  return stageRedSeaFileWrite(dst,(U8*)entry->name,entry->user_data,
                             entry->size,entry->date,entry->attr) != 0;
}
#include "distrocopy.inc"

static Bool distroHas(char *list, char *path) {
  // Lists are the ISO's absolute paths, separated by ';'. Match a
  // complete component and allow both stored and expanded .Z names.
  int n = StrLen(path);
  if (n > 2 && equal(path+n-2,".Z"))
    n -= 2;
  while (*list) {
    char *end = list;
    while (*end && *end!=';')
      end++;
    int k = end-list;
    if (k > 2 && end[-1]=='Z' && end[-2]=='.')
      k -= 2;
    if (n == k && !MemCmp((U8*)list,(U8*)path,k))
      return TRUE;
    list = *end ? end+1 : end;
  }
  return FALSE;
}
typedef struct {
  char *roots, *empty, *exclude, *selection;
  int count;
} DistroPlan;
static Bool distroPrepare(DistroPlan *plan, GfEntry **head, int block, int depth) {
  if (depth>128 || gfLinkedLstCnt(*head)!=stageCount(block))
    return FALSE;
  while (*head) {
    GfEntry *node = *head;
    char *path = (char*)node->full_name+2;
    Bool dir = !!(node->attr & RS_ATTR_DIR);
    if (stageOmit(node) || distroHas(plan->exclude,path) ||
        (*plan->selection && !distroHas(plan->selection,path) &&
         !FilesFindMatch(path,plan->selection,0)) ||
        (!depth && dir && *plan->roots && !distroHas(plan->roots,path)) ||
        (!dir && FilesFindMatch(path,"*.ISO.C;*.ISO;*.BIN.C",0))) {
      *head = node->next;
      node->next = NULL;
      gfDirTreeDel(node);
      continue;
    }
    if (!treeName(node->name) || ++plan->count>8192)
      return FALSE;
    if (dir) {
      if (distroHas(plan->empty,path)) {
        gfDirTreeDel(node->sub);
        node->sub = NULL;
      } else if (!distroPrepare(plan,&node->sub,node->clus,depth+1))
        return FALSE;
    } else if (!(node->attr & RS_ATTR_COMPRESSED) && !IsDotC(node->name) &&
               !IsDotZ(node->name) && StrOcc(node->name,'.') && StrLen(node->name)<=35) {
      if (node->size<0 || node->size>=sizeof readbuf-sizeof(CArcCompress) ||
          (node->size && (node->clus < drive.root_clus || node->clus>=STAGE_BLOCKS ||
                         node->size>sizeof volume-node->clus*BLK_SIZE)))
        return FALSE;
      U8 *data = node->size ? volume+node->clus*BLK_SIZE : (U8*)"";
      CArcCompress *arc = CompressBuf(data,node->size,NULL);
      if (!arc)
        return FALSE;
      node->user_data = (U8*)arc;
      node->size = arc->compressed_size;
      StrCpy(node->name+StrLen(node->name),".Z");
      node->attr |= RS_ATTR_COMPRESSED;
    }
    head = &node->next;
  }
  return TRUE;
}
static Bool distroValidate(I64 ptr);
static U8 *distroImage(I64 roots,I64 empty,I64 exclude,I64 selection,I64 embedded) {
  if (staged || !Fs || drive.size != STAGE_BLOCKS || !gdOwnership(GD_DV))
    return NULL;
  DistroPlan plan = {literal(roots),literal(empty),literal(exclude),
                     selection ? literal(selection) : "",0};
  if (embedded && !distroValidate(embedded)) return NULL;
  I64 extra = embedded ? MSize((U8 *)(U32)embedded) : 0;
  if (memoryFault || StrLen(plan.roots)>510 || StrLen(plan.empty)>510 ||
      StrLen(plan.exclude)>510 || StrLen(plan.selection)>510)
    return NULL;
  GfEntry *tree = gfRedSeaFilesFind("*", GF_FUF_RECURSE, "/", NULL, 0);
  U8 *result = NULL;
  if (tree && distroPrepare(&plan,&tree,drive.root_clus,0)) {
    gfDirFilesSort(&tree,0);
    // Count the extra empty screenshot directory, then reserve the
    // RedSea bitmap sectors and pad to the final DVD block boundary.
    I64 blocks = (distroSize(tree) + extra) / BLK_SIZE + 1;
    I64 bitmap = 1, prev, total;
    do {
      prev = bitmap;
      total = CeilU64(ISO_BASE+1+bitmap+blocks,4);
      bitmap = (total-ISO_BASE+4095)/4096;
    } while (prev!=bitmap);
    if (total < ISO_BLOCKS && total*BLK_SIZE <= RedSeaUnusedDrvSpace('T')) {
      CDirEntry *root = (CDirEntry *)(volume+drive.root_clus*BLK_SIZE);
      stageOffset = ISO_BASE;
      stageLimit = total;
      staged = CAlloc(total*BLK_SIZE,Fs);
      Bool ok = staged && stageRedSeaFmt((gfLinkedLstCnt(tree)+10)/8,root->date) &&
                distroCopyTree2(tree,stageRoot) && stageEnsureDir("/Tmp") &&
                stageEnsureDir("/Tmp/ScrnShots");
      if (ok && embedded) {
        // Add the nested document only to the private output. Both images
        // have already been allocated to their exact RedSea block counts.
        char name[128];
        CDirEntry *tmp = stageParent("/Tmp/DbgDistro.ISO.C",name);
        ok = tmp && stageRedSeaFileWrite(tmp,(U8 *)name,(U8 *)(U32)embedded,extra,
                                         tmp->date,RS_ATTR_CONTIGUOUS);
      }
      if (ok)
        result = staged;
      else
        Free(staged);
      staged = NULL;
      stageRoot = NULL;
      stageOffset = stageLimit = 0;
    }
  }
  gfDirTreeDel2(tree);
  return result;
}

// A malformed descriptor, directory or bitmap cannot escape the private
// staging allocation. The normal mount additionally validates all .Z data.
static Bool distroValidate(I64 ptr) {
  if (!ptr || (U64)ptr>0xffffffffU)
    return FALSE;
  U8 *image=(U8*)(U32)ptr;
  I64 size=MSize(image);
  if (size<20*2048 || size>=sizeof readbuf || size%2048)
    return FALSE;
  DataImage im={.data=image,.blocks=size/BLK_SIZE};
  return isoDataValid(&im) && im.records<=8192;
}

// The regeneration script verifies the actual stored bytes without
// changing the mount table, including every compressed dictionary.
static I64 distroFile(I64 path) {
  DataImage image = {.checkPacked=TRUE};
  if (!openDataImage(&image,path) || image.records>8192)
    return 0;
  return (I64)image.blocks * BLK_SIZE;
}
