// A saved object cannot keep compiler-heap addresses. The mutable global
// in each instance holds a generation-tagged reference to its own record
// in the executing task's heap. Ranges are checked by the same memory
// service as local structures and arrays.
enum { PACKED_OBJECT=3912 };
typedef struct {
  CTask *task;
  U64 generation, token;
  U8 *owner;
  U32 bytes;
} ObjectBlock;
static ObjectBlock objectBlocks[512];
static U32 objectSerial, objectTop;
static U8 *objectOwner[COMPILER_LEVELS];
static int objectLive(ObjectBlock *block) {
  return block->task==Fs && block->generation==Fs->task_num &&
         MSize((U8 *)(U32)block->token)==block->bytes;
}
static void discardObjectBlocks(U8 *address) {
  if (!address || !Fs) return;
  for (int i=0;i<objectTop;i++) {
    ObjectBlock *b=objectBlocks+i;
    if (b->task!=Fs || b->generation!=Fs->task_num) continue;
    if ((U32)b->token==(U32)address) *b=(ObjectBlock){0};
    else if (b->owner==address) {
      if (objectLive(b)) Free((U8 *)(U32)b->token);
      *b=(ObjectBlock){0};
    }
  }
}
static U64 objectStorage(U64 ref,I64 bytes,U64 length) {
  if (!Fs) goto fail;
  if (bytes<=0) {
    for (int i=0;ref && i<objectTop;i++) {
      ObjectBlock *b=objectBlocks+i;
      if (ref!=b->token || !objectLive(b)) continue;
      if (!bytes) return (U32)ref;
      Free((U8 *)(U32)ref);
      *b=(ObjectBlock){0};
      return 0;
    }
    if (bytes<0) return 0;
    goto fail;
  }
  if (ref>0xffffffffU || bytes>=8192 || length<=bytes || length>8192 ||
      ref-(U32)literalBytes>=sizeof literalBytes ||
      literalAvailable((U32)ref-(U32)literalBytes)!=length) goto fail;
  int i=0;
  while (i<ITEMS(objectBlocks) && objectBlocks[i].task &&
         objectBlocks[i].generation==objectBlocks[i].task->task_num) i++;
  if (i==ITEMS(objectBlocks)) goto fail;
  U8 *src=(U8 *)(U32)ref;
  U8 *dst=MAlloc(bytes,Fs);
  if (!dst) goto fail;
  memcpy(dst,src,bytes);
  // Give each string field its own immutable range. A subscript into
  // one name must not be able to reach the following relocation record.
  for (int at=bytes;at<length-1;) {
    if (at+4>=length) goto malformed;
    U32 field=getWorld(src+at,2), n=getWorld(src+at+2,2);
    at+=4;
    if (field+8>bytes || !n || at+n>=length || src[at+n-1] ||
        getWorld(dst+field,8)) goto malformed;
    U32 string=0;
    for (int j=0;j<n;j+=32) {
      I64 chunk[4]={0};
      memcpy(chunk,src+at+j,n-j<32 ? n-j : 32);
      string=packedString(n,j,chunk[0],chunk[1],chunk[2],chunk[3]);
      if (memoryFault) goto malformed;
    }
    if (!string) goto malformed;
    putWorld(dst+field,string,8);
    at+=n;
  }
  if (!++objectSerial) ++objectSerial;
  U64 token=((U64)objectSerial<<32)|(U32)dst;
  if (i>=objectTop) objectTop=i+1;
  objectBlocks[i]=(ObjectBlock){Fs,Fs->task_num,token,objectOwner[jitDepth],bytes};
  return token;
malformed:
  Free(dst);
fail:
  memoryFault=1;
  return 0;
}
