// Reserve stable Wasm indices before compiling the first aggregate.
// The private initializer and explicit JS disposal function are emitted
// after collecting all uses, once per module and outside the source map.
static int unitReserveObjects(void) {
  if (unit.init) return 1;
  if (unit.count+2>=ITEMS(unit.signature)) return 0;
  unit.init=unit.count+1;
  for (int j=0;j<2;j++) {
    int i=++unit.count;
    unit.where[i]=(struct UnitSource){0};
    unit.signature[i]=(PackedSignature){0};
    StrCpy(unit.name[i],j ? "$release" : "");
  }
  return 1;
}
static int unitStringField(U64 dst,U64 str) {
  if (!unit.init || !dst || dst>0xffffffffU || !str || str>0xffffffffU ||
      unit.strings==ITEMS(unit.string) || heapRemaining((U8 *)(U32)dst)<8) return 0;
  int n=MSize((U8 *)(U32)str);
  if (n<=0 || n>sizeof unit.text-unit.textUsed || ((U8 *)(U32)str)[n-1]) return 0;
  int i=unit.strings++;
  unit.string[i].dst=dst;
  unit.string[i].start=unit.textUsed;
  unit.string[i].n=n;
  memcpy(unit.text+unit.textUsed,(U8 *)(U32)str,n);
  unit.textUsed+=n;
  return 1;
}
static void unitObjectAddress(int cell) {
  emit(0x23); emit(cell); emit(0x50); emit(4); emit(64);
  for (int j=0;j<7;j++) integer(0);
  rawCall(unit.init); drop(); emit(11);
  integer(PACKED_OBJECT); emit(0x23); emit(cell); service(1);
}
static int unitObjectLiteral(U32 addr,int size) {
  U8 image[8192];
  if (size<=0 || size>=sizeof image || MSize((U8 *)addr)!=size) return 0;
  memcpy(image,(U8 *)addr,size);
  int used=size;
  for (int j=0;j<unit.strings;j++) {
    U32 offset=unit.string[j].dst-addr;
    if (offset>=size) continue;
    int n=unit.string[j].n;
    if (offset+8>size || used+4+n>=sizeof image || getWorld(image+offset,8)) return 0;
    putWorld(image+used,offset,2); putWorld(image+used+2,n,2);
    memcpy(image+used+4,unit.text+unit.string[j].start,n);
    used+=n+4;
  }
  image[used++]=0;
  // Reuse the checked, immutable literal service. Each 32-byte chunk
  // comprises four i64 operands, including embedded zero bytes.
  for (int i=0;i<used;i+=32) {
    I64 chunk[4]={0};
    memcpy(chunk,image+i,used-i<32 ? used-i : 32);
    integer(PACKED_STRING); integer(used); integer(i);
    for (int j=0;j<4;j++) integer(chunk[j]);
    service(6);
    if (i+32<used) drop();
  }
  return used;
}
static int unitObjectHelpers(void) {
  for (int release=0;release<=1;release++) {
    int slot=unit.init+release;
    J.offset=0;
    for (int i=0;i<unit.cells;i++) if (unit.cell[i].bytes) {
      integer(PACKED_OBJECT);
      if (release) {
        emit(0x23); emit(i); integer(-1); service(2);
      } else {
        int n=unitObjectLiteral(unit.cell[i].data,unit.cell[i].bytes);
        if (!n) return 0;
        integer(unit.cell[i].bytes); integer(n); service(3);
      }
      emit(0x24); emit(i);
    }
    integer(0); emit(11);
    if (J.err || J.offset>sizeof unit.bodies-unit.used) return 0;
    unit.start[slot]=unit.used;
    unit.length[slot]=J.offset;
    memcpy(unit.bodies+unit.used,J.main,J.offset);
    unit.used+=J.offset;
  }
  return 1;
}
