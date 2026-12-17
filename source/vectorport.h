// Cooperative software callbacks have no register image, privilege bits,
// or access to another task. Resolve each handle again at delivery.
typedef struct {
  I64 fp;
  U32 record;
  char name[48];
} SoftwareHandler;
typedef struct {
  CTask *owner;
  U64 serial;
  SoftwareHandler slots[192];
} SoftwareTable;
static SoftwareTable userEvents[HEAP_SLOTS];

static int handlerValid(SoftwareHandler *h, int create) {
  I64 fp=h->fp;
  if (!fp) return 1;
  if ((U64)fp-NATIVE_ID < ITEMS(nativeDecls)) {
    int i=fp-NATIVE_ID;
    const NativeDecl *n=nativeDecls+i;
    return !n->params && !n->kind && !n->variadic && tableSlot(i) && !suspends(i);
  }
  if ((U64)fp-CB_PACKED < ITEMS(packedSignatures)) {
    PackedSignature *sig=packedSignatures+(fp-CB_PACKED);
    if (!sig->record || pfLookup(sig->record)!=sig || sig->argc || sig->result!=1) return 0;
    if (create) h->record=sig->record;
    return h->record==sig->record;
  }
  if (fp<=0 || fp>J.nfunc || jitDepth || !runtimeEvent(fp)) return 0;
  const char *name=runtimeName(fp);
  if (create) StrCpy(h->name,name);
  return equal(h->name,name);
}

static I64 softwareEvent(I64 irq, I64 install, I64 fp) {
  CHeapCtrl *heap=taskHeap(Fs);
  if (!heap || irq<64 || irq>255) return 0;
  SoftwareTable *t=userEvents+(heap-taskHeaps);
  if (t->owner!=Fs || t->serial!=Fs->task_num) {
    memset(t,0,sizeof(*t));
    t->owner=Fs;
    t->serial=Fs->task_num;
  }
  SoftwareHandler *slot=t->slots+(irq-64);
  if (install) {
    SoftwareHandler h={.fp=fp};
    if (!handlerValid(&h,1)) return 0;
    *slot=h;
    return 1;
  }
  return handlerValid(slot,0) ? slot->fp : 0;
}
