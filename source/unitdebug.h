// A CmpJoin object has one Wasm body per emitted procedure or top-level
// expression. Keep the source position from the start of PrsStmt and
// resolve it only once the sizes of all preceding sections are known.
static void unitLocation(LexSession *s) {
  CLexFile *f=s->cc.lex_include_stk;
  unit.current=(struct UnitSource){0};
  while (f && f->macro_origin) f=f->next;
  if (!f || !laSource(s,f->line_start) || f->line_num<1) return;
  char *start=f->line_start;
  int line=f->line_num;
  // Lex may read and put back the newline following a token.
  char *token=s->cc.start;
  if (laSource(s,token) && token>=f->buf && token<start && line>1) {
    start=token;
    while (start>f->buf && start[-1]!='\n') start--;
    line--;
  }
  unit.current=(struct UnitSource){laSource(s,start),line};
}
static void unitOffset(int i,int first) {
  unit.first[i]=first;
}

// Standard Wasm function names, with the same indices as the export and
// call instructions. Keep both the imported service and module entry named.
static int unitNames(void) {
  int count=2, length=64;
  for (int i=1;i<=unit.count;i++)
    if (unit.name[i][0]) {
      length+=2+(i>=128)+StrLen(unit.name[i]);
      count++;
    }
  // Keep a valid near-capacity module usable without the optional section.
  if (pos>sizeof code-length || pos>sizeof expressionImages[0]-length) return pos;
  int at=pos+1;
  part(0);
  bytes((U8 *)"\4name",5);
  int functions=pos+1;
  part(1);
  moduleIndex(count);
  bytes((U8 *)"\0\5h.svc",7);
  for (int i=1;i<=unit.count;i++) {
    int n=StrLen(unit.name[i]);
    if (!n) continue;
    moduleIndex(i);
    code[pos++]=n;
    bytes((U8 *)unit.name[i],n);
  }
  moduleIndex(unit.count+1);
  code[pos++]=1;
  code[pos++]='f';
  lenfix(functions);
  lenfix(at);
  return pos;
}

// ICAdd records the lexer line on every intermediate operation. Follow
// OptPass789A's debugger policy: the first position for a source line wins,
// unmapped rows remain zero, and the final row is the exclusive end. No
// instruction templates or machine-address relocations are involved.
static void unitBeginLines(LexSession *s,U64 record) {
  struct UnitSource *src=&unit.current;
  src->count=0;
  if (!record || !src->line) return;
  U64 last=getWorld(laCtrl(s)+LA_CC_max_line,8);
  if (last<src->line || last-src->line>=ITEMS(unit.rows)-unit.usedRows) return;
  src->base=unit.usedRows;
  src->count=last-src->line+1;
  memset(unit.rows+src->base,0,src->count*sizeof unit.rows[0]);
  unit.usedRows+=src->count;
}
static void unitMark(U64 line,U32 offset) {
  struct UnitSource *src=&unit.current;
  if (line<=src->line || line-src->line>=src->count) return;
  U32 *row=unit.rows+src->base+(line-src->line);
  if (!*row) *row=offset;
}
static void unitShift(U32 start,U32 extra) {
  // A short-circuit arm inserts a guard in front of the emitted RHS.
  // Calls awaiting a later definition are stored as unit-relative
  // offsets. Only the current caller can have moved.
  for (int i=unit.deferred-1;i>=0;i--) {
    struct UnitCall *r=unit.reloc+i;
    if (r->caller!=unit.count+1) break;
    if (r->offset>=unit.used+start) r->offset+=extra;
  }
  struct UnitSource *src=&unit.current;
  for (int i=1;i<src->count;i++) {
    U32 *row=unit.rows+src->base+i;
    if (*row && *row>=start) *row+=extra;
  }
}
static U32 unitAddress(int i,U32 row) {
  if (!row) return unit.first[i];
  U32 offset=unit.rows[unit.where[i].base+row];
  return offset && offset<unit.length[i] ? unit.first[i]+offset : 0;
}
static void unitDebugMap(void) {
  for (int i=1;i<=unit.count;i++) {
    GHash *h=(GHash *)unit.signature[i].record;
    U32 line=unit.where[i].line;
    if (!h || !line || MSize((U8 *)h)<HASH_GENERIC || h->dbg_info) continue;
    int count=unit.where[i].count ? unit.where[i].count : 1;
    U32 *info=(U32 *)MAlloc((3+count)*sizeof(U32),NULL);
    if (!info) continue;
    info[0]=line;
    info[1]=line+count-1;
    for (int row=0;row<count;row++) info[2+row]=unitAddress(i,row);
    info[2+count]=unit.first[i]+unit.length[i];
    unit.debug[i]=(U8 *)info;
    h->dbg_info=(U32)info;
  }
}
static void unitCleanup(void) {
  for (int i=1;i<=unit.count;i++) {
    if (!unit.debug[i]) continue;
    GHash *h=(GHash *)unit.signature[i].record;
    if (MSize((U8 *)h)>=HASH_GENERIC && h->dbg_info==(U32)unit.debug[i])
      h->dbg_info=0;
    Free(unit.debug[i]);
    unit.debug[i]=NULL;
  }
  unit.output=0;
}

// Supply the exact span consumed by LexPutLine to AsmLineLst. The original
// source is still owned by the controller even after an include has popped.
static I64 unitTrace(LexSession *s,U64 lines) {
  if (!lines || !checked(lines,16,1)) return 0;
  char *src=s->view->source;
  while (unit.traceIndex<=unit.count) {
    int i=unit.traceIndex;
    U32 row=unit.traceRow++;
    U32 off=row ? unit.traceAt : unit.where[i].start-(U32)src;
    if (unit.traceRow>=unit.where[i].count || off>=s->end || !src[off]) {
      unit.traceIndex++;
      unit.traceRow=0;
    }
    if (off>=s->end || !src[off]) continue;
    U32 end=off;
    while (end<s->end && src[end] && src[end]!='\n' && src[end]!='\r') end++;
    if (end>=s->end) { unit.traceAt=end; continue; }
    if (src[end]) {
      int ch=src[end++];
      if (end<s->end && src[end]==(ch=='\n'?'\r':'\n')) end++;
    }
    unit.traceAt=end;
    U32 address=unitAddress(i,row);
    if (!address || end<=off || end>=s->end) continue;
    putWorld((U8 *)(U32)lines,(U32)src+off,8);
    putWorld((U8 *)(U32)lines+8,(U32)src+end,8);
    return address;
  }
  return 0;
}
