static I64 pdNormalize(I64 input,I64 output,I64 size) {
  if ((U64)input>0xffffffffU || (U64)output>0xffffffffU || input==output ||
      (U64)size>sizeof region.arena) return -1;
  U8 *src=(U8 *)(U32)input,*r=(U8 *)(U32)output,*dst=r;
  if (!heapBase(src) || MSize(src)<size || MSize(r)<size+2) return -1;
  I64 ch;
  *dst++='['; //Border
  while (size--) {
    ch=*src++;
    if ('a'<=ch && ch<='z') //lower is most common so do first
      *dst++=ch;
    else if ('A'<=ch && ch<='Z')
      *dst++=ch+'a'-'A'; //Convert to lower
  }
  *dst++=']'; //Border
  return dst-r-2;
}

static I64 pdCenters(I64 addr,I64 size,I64 step,I64 best) {
  if ((U64)addr>0xffffffffU || (U64)size>sizeof region.arena ||
      (U64)step>2*size || (U64)best>size) return -1;
  U8 *buf=(U8 *)(U32)addr;
  if(MSize(buf)<size+2 || buf[0]!='[' || buf[size+1]!=']')return -1;
  U8 *src=buf+1+step/2, *end=buf+size+1, *f,*b;
  I64 len,work=65536;
  while(step<2*size && work-->0) {
    if (!(step&1)) {
    //Odd
    f=src+1;
    b=src-1;
    while (f<end && b>buf && *f==*b) {
      --work;
      f++;
      b--;
    }
    ++step;
    len=f-b+1-2;
    if (len>best) {
      best=len;
      return (step<<32)|best;
    }

    }
    //Even
    f=src+1;
    b=src;
    while (f<end && b>buf && *f==*b) {
      --work;
      f++;
      b--;
    }
    ++step;
    len=f-b+1-2;
    if (len>best) {
      best=len;
      return (step<<32)|best;
    }

    src++;
  }
  return step<<32;
}
