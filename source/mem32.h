// Browser backing for the ISO Mem32Dev allocator. The address comes from
// the module linker. Only the linked HolyC routines maintain the range list.
enum { MEM32_SIZE = 1024*1024, DEV_PAGE = 65536, MEM64_PAGES = 32 };
static struct {
  U8 lower[MEM64_PAGES*DEV_PAGE], shared[MEM32_SIZE+1];
} devMemory __attribute__((aligned(DEV_PAGE)));
#define mem32Pool devMemory.shared

static U64 mem32Field(U8 *node, int offset, int width) {
  U64 value = 0;
  memcpy(&value, node+offset, width);
  return value;
}
#define M32(node,member) mem32Field(node,OFF_ranges_##member,8)
#define M32_TYPE(node) mem32Field(node,OFF_ranges_type,4)

// Require a complete, ordered, doubly linked partition of this region.
// A strictly increasing cursor bounds traversal, including malformed cycles.
// A zero address means validate only. Candidate nodes must be unlinked.
static I64 mem32Inspect(U32 addr, U64 candidate) {
  U8 *head = world.mem32_head;
  U64 cur = (U32)mem32Pool, end = cur + MEM32_SIZE;
  I64 result = addr ? -1 : 1;
  if (candidate) {
    U8 *node = (U8 *)(U32)candidate;
    if (candidate > 0xffffffffU || MSize(node)!=sizeof world.mem32_head ||
        M32_TYPE(node)!=2)
      return -1;
    U64 start = M32(node,base), size = M32(node,size);
    if (start<cur || start>=end || !size || size>end-start)
      return -1;
  }
  U64 prev = (U32)head, p = M32(head,next);
  while (p!=(U32)head) {
    U8 *node = (U8 *)(U32)p;
    if (!p || p>0xffffffffU || p==candidate || MSize(node)!=sizeof world.mem32_head ||
        M32(node,last)!=prev || M32(node,base)!=cur)
      return -1;
    U64 size = M32(node,size), type = M32_TYPE(node);
    if (!size || size>end-cur || (type && type!=2))
      return -1;
    if (type && addr>=cur && addr<cur+size)
      result = cur+size-addr;
    cur += size;
    prev = p;
    p = M32(node,next);
  }
  return cur==end && M32(head,last)==prev ? result : -1;
}
#undef M32
#undef M32_TYPE

static I64 mem32Service(I64 op, I64 arg) {
  if (op==0) return (U32)mem32Pool;
  if (op==1) return MEM32_SIZE;
  if (op==2) return mem32Inspect(0,0)>0;
  if (op==3) return arg && mem32Inspect(0,arg)>0;
  return 0;
}
