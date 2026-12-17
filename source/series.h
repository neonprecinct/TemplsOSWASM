// The four build-time replacements for Optimization.HC work in
// bounded slices. Keep the accumulator observable to prevent a compiler
// from replacing the entire experiment with a closed-form expression.
static I64 seriesSlice(I64 mode, I64 offset) {
  // MPAdd partitions an ascending interval across the guest JobQue
  // cores. One request contains two unsigned endpoints, [lo,hi).
  if (mode==5) {
    U64 lo=(U64)offset>>32,hi=(U32)offset;
    if (hi<=lo || hi-lo>1000000) return 0;
    volatile U64 partial=0;
    for (U64 i=lo;i<hi;i++) partial+=i;
    return partial;
  }
  if ((U64)offset>79000000 || offset%1000000) return 0;
  volatile U64 sum=0;
  U64 i=80000000-offset, low=i-1000000;
  switch(mode) {
    case 1: {
      volatile U64 limit=offset+1000001;
      i=offset+1;
      do { U64 term=i++; sum+=term; } while(i<limit);
      break;
    }
    case 2:
      do { sum+=i; --i; } while(i!=low);
      break;
    case 3:
      do {
        sum+=i--; sum+=i--; sum+=i--; sum+=i--;
        sum+=i--; sum+=i--; sum+=i--; sum+=i--;
      } while(i!=low);
      break;
    case 4:
      for (U64 n=1000000;n;--n)sum+=low+n;
      break;
    default: return 0;
  }
  return sum;
}
