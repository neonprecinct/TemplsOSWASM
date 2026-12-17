// A file produced by Cmp has already been compiled and validated by the
// guest. Bind it only if all bytes match one of this task's recent outputs.
// Never instantiate arbitrary bytes from the drive, including native BINs.
typedef struct {
  U8 bytes[sizeof expressionImages[0]];
  CTask *task;
  U64 generation;
  U32 length;
} ProjectImage;
static ProjectImage projects[16];
static unsigned nextProject;
typedef struct {
  U8 *header, *code;
  GHash *entry;
  CTask *task;
  U64 generation;
} LoadedProject;
static LoadedProject loadedProjects[ITEMS(expressionImages)];

static void releaseProject(U8 *addr) {
  for (int i=0; i<ITEMS(loadedProjects); ++i) {
    LoadedProject *p=loadedProjects+i;
    if (!p->header || (p->header!=addr && p->code!=addr && (U8 *)p->entry!=addr))
      continue;
    if (p->task!=Fs || p->generation!=Fs->task_num) continue;
    if (p->code==addr) p->code=NULL;
    if ((U8 *)p->entry==addr) { p->entry=NULL; continue; }
    LoadedProject old=*p;
    *p=(LoadedProject){0};
    if (old.entry && MSize((U8 *)old.entry)==HASH_GENERIC &&
        (old.entry->type&HTT_MODULE) && old.entry->user_data0==(U32)addr)
      // A module name can be loaded twice and freed out of order.
      for (int j=1; j<=ITEMS(loadedProjects); ++j) {
        GHash *found=guestHashLookup((U8*)literal(old.entry->str),currentTable(),
                                     HTT_MODULE,j,TRUE,NULL);
        if (!found) break;
        if (found==old.entry) {
          HashRemDel(old.entry,currentTable(),j);
          break;
        }
      }
    if (old.code && guestExpressions[i].guest==old.code) {
      discardExpression(old.code);
      Free(old.code);
    }
  }
}

static I64 projectImage(I64 op,I64 addr,I64 size,I64 header,I64 entry) {
  if (op==3) {
    for (int i=0; i<ITEMS(loadedProjects); ++i) {
      LoadedProject *p=loadedProjects+i;
      if (p->task==Fs && p->entry && (U32)p->entry==addr &&
          p->generation==Fs->task_num && p->code && expressionAt((U32)p->code))
        return guestExpressions[i].length;
    }
    return 0;
  }
  if (!Fs || (U64)addr>0xffffffffU || size<8 || size>sizeof expressionImages[0]) return 0;
  U8 *buf=(U8 *)(U32)addr;
  if (op==0) {
    ExpressionModule *m=expressionAt(addr);
    if (!m || m->length!=size || m->routine || m->literals) return 0;
    ProjectImage *p=&projects[nextProject++ % ITEMS(projects)];
    p->task=Fs;
    p->generation=Fs->task_num;
    p->length=size;
    memcpy(p->bytes,m->image,size);
    return 1;
  }
  if (op==2) {
    ExpressionModule *m=expressionAt(addr);
    if (!m || m-guestExpressions>=ITEMS(loadedProjects) || m->length!=size ||
        (U64)header>0xffffffffU || (U64)entry>0xffffffffU ||
        MSize((U8 *)(U32)header)!=PROJECT_HEADER_BYTES || MSize((U8 *)(U32)entry)!=HASH_GENERIC) return 0;
    GHash *h=(GHash *)(U32)entry;
    if (!(h->type&HTT_MODULE) || h->user_data0!=header) return 0;
    loadedProjects[m-guestExpressions]=(LoadedProject){(U8 *)(U32)header,buf,h,Fs,Fs->task_num};
    return 1;
  }
  if (op!=1 || MSize(buf)<size) return 0;
  for (int i=0; i<ITEMS(projects); ++i) {
    ProjectImage *p=&projects[i];
    if (p->task!=Fs || p->generation!=Fs->task_num || p->length!=size) continue;
    int j=0;
    while (j<size && p->bytes[j]==buf[j]) ++j;
    if (j!=size) continue;
    int slot=freeModuleSlot(0);
    if (slot<0) return 0;
    ExpressionModule *m=guestExpressions+slot;
    if (!(m->guest=MAlloc(size,NULL))) return 0;
    moduleStorage(slot);
    m->length=size;
    m->routine=m->functions=m->instructionBytes=m->literals=0;
    m->depth=jitDepth+1;
    m->owner=Fs;
    memcpy(m->image,p->bytes,size);
    memcpy(m->guest,p->bytes,size);
    return (U32)m->guest;
  }
  return 0;
}
