// Synchronous packed functions have Wasm scalar locals. A local whose
// address is taken, an array, or an aggregate also needs a checked range
// in the page's linear memory. Keep these separate from heap allocations.
enum { PACKED_STORAGE=3782, PACKED_OFFSET };
static U64 packedBytes[4*1024*1024/8];
static struct { U32 start, size; } packedRanges[8192];
static U32 packedTop;

static I64 packedRemaining(U32 off) {
  U32 lo=0,hi=packedTop;
  while (lo<hi) {
    U32 mid=(lo+hi)/2;
    if (packedRanges[mid].start>off) hi=mid;
    else lo=mid+1;
  }
  if (!lo) return -1;
  U32 left=off-packedRanges[lo-1].start;
  if (left>packedRanges[lo-1].size) return -1;
  return packedRanges[lo-1].size-left;
}
static I64 packedStorage(U64 bytes,U64 mark,U64 initial,U8 fill) {
  U32 first=mark ? (mark>>32)-1 : packedTop;
  if (!bytes) {
    // Cleanup must work after a failed guest read or an exhausted frame.
    if (first<=packedTop) packedTop=first;
    return 0;
  }
  if (memoryFault) return mark;
  U32 offset=0;
  if (packedTop) {
    U32 i=packedTop-1;
    // Reserve a gap so one-past never aliases the following local.
    offset=(packedRanges[i].start+packedRanges[i].size+8)&~7U;
  }
  if (first>packedTop || packedTop>=ITEMS(packedRanges) ||
      offset>=sizeof packedBytes || bytes>=sizeof packedBytes-offset) {
    memoryFault=1;
    return mark;
  }
  U8 *p=(U8 *)packedBytes+offset;
  memset(p,fill,bytes);
  if (initial) memcpy(p,&initial,bytes>8 ? 8 : bytes);
  packedRanges[packedTop].start=offset;
  packedRanges[packedTop++].size=bytes;
  return ((U64)(first+1)<<32)|(U32)p;
}
