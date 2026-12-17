// A local forward declaration reserves a function index. A declaration
// of an already linked ISO procedure instead refers to its actual slot.
// Calls get defaults from the declaration in this translation unit.
static BoundExtern *boundExtern(const char *name) {
  for (int i=J.nExtern-1;i>=0;i--)
    if (equal(nativeDecls[J.bindings[i].index].name,name))
      return &J.bindings[i];
  return NULL;
}

static int localBodyAt(const char *name) {
  for (int i=J.i;i+2<J.nt;i++) {
    if (J.t[i].k!=TK_NAME || J.t[i+1].k!='(' || !equal(J.t[i].s,name)) continue;
    int j=i+2,depth=1;
    while (j<J.nt && depth) {
      depth+=(J.t[j].k=='(')-(J.t[j].k==')');
      j++;
    }
    if (!depth && j<J.nt && J.t[j].k=='{') return j;
  }
  return 0;
}

// A mounted header can redeclare an ISO type already present in the
// AOT catalog. Identical packed records have different local type ids.
// Compare the full layout, including base fields, union aliases, nested
// classes and recursive pointers, before accepting an extern binding.
static int externType(int ty,int native,int *visited);
static int externFields(int ty,int first,int end,int *visited) {
  if (nativeRecord(ty)) {
    const NativeClass *r=nativeClasses+ty-256;
    if (r->end-r->begin>end-first)return -1;
    for(int i=r->begin;i<r->end;i++) {
      const NativeField *a=nativeFields+i,*b=nativeFields+first++;
      if (a->type!=b->type || a->offset!=b->offset || a->count!=b->count ||
          !equal(a->name,b->name))return -1;
    }
    return first;
  }
  if (!isClass(ty) || ty-CLASS_T>=J.ns)return -1;
  const Structure *s=J.structs+ty-CLASS_T;
  if (s->first<0 || s->last<s->first || s->last>J.nf)return -1;
  if (s->parent) {
    first=externFields(s->parent,first,end,visited);
    if (first<0)return -1;
  }
  for (int i=s->first;i<s->last;i++) {
    if (first>=end)return -1;
    const Field *a=J.fields+i;
    const NativeField *b=nativeFields+first++;
    // A [0] tail occupies no bytes in the ISO's fixed-size entry.
    int count=a->count<0 && a->offset==s->n?0:a->count;
    if (a->offset!=b->offset || count!=b->count || !equal(a->name,b->name) ||
        !externType(a->type,b->type,visited))return -1;
  }
  return first;
}
static int externType(int ty,int native,int *visited) {
  if (ty==native)return 1;
  if (ty/PTR!=native/PTR)return 0;
  ty&=PTR-1;
  native&=PTR-1;
  if (!isClass(ty) || ty-CLASS_T>=J.ns || !nativeRecord(native))return 0;
  int i=ty-CLASS_T;
  if (visited[i])return visited[i]==native;
  const Structure *s=J.structs+i;
  const NativeClass *r=nativeClasses+native-256;
  if (s->base!=r->base || s->n!=r->size || !equal(s->name,r->name))return 0;
  visited[i]=native;
  return externFields(ty,r->begin,r->end,visited)==r->end;
}
static int externMatch(int ty,int native) {
  // CInit assigns Bool and I8i to RT_I8. StartOS uses the raw name
  // before loading KernelA. Do not generalize this to pointer types.
  if (ty==native || (native==BOOL8 && ty==INT8))return 1;
  int visited[CLASS_SLOTS]={0};
  return externType(ty,native,visited);
}

static int externParameters(Sym *f,const NativeDecl *d) {
  int slot=f->id;
  if (!d->prototype || d->params!=J.local || d->variadic!=!!(f->type&ARG_VARIADIC) ||
      !externMatch(J.returnType[slot],d->prototype[0])) return -1;
  int packed=0;
  for (int j=0;j<J.local;j++) {
    int actual=J.paramType[slot][j], expected=d->prototype[j+1];
    if (externMatch(actual,expected)) continue;
    if (!localPrototypeType(expected,actual)) return -1;
    packed=1;
  }
  return packed;
}

static void bindExtern(Sym *f) {
  int idx=findNative(f->name),slot=f->id;
  if (idx<0 || !tableSlot(idx) || localBodyAt(f->name)) return;
  int packed=externParameters(f,nativeDecls+idx);
  if (packed<0) { bad(); return; }
  if (packed) {
    // The declaration may fall in a different prefix from both the
    // first use and the definition. Keep the declared defaults before
    // returning the temporary procedure index to the free pool.
    if (J.nImports==ITEMS(J.imports) || J.nPending==ITEMS(J.pending)) {
      bad();
      return;
    }
    int index=J.nPending++;
    LocalPrototype *p=J.pending+index;
    p->signature=f->type;
    p->result=J.returnType[slot];
    p->fields=J.fieldMask[slot];
    p->lastClass=J.lastClassMask[slot];
    memcpy(p->params,J.paramType[slot],sizeof p->params);
    memcpy(p->defaults,J.defaults[slot],sizeof p->defaults);
    J.imports[J.nImports++]=(SourceImport){
      .name=(char *)nativeDecls[idx].name,.native=idx,
      .mask=J.defaultMask[slot],.first=index};
  } else {
    BoundExtern *b=boundExtern(f->name);
    if (!b) {
      if (J.nExtern==ITEMS(J.bindings)) { bad(); return; }
      b=&J.bindings[J.nExtern++];
    }
    b->index=idx;
    b->signature=f->type;
    b->result=J.returnType[slot];
    memcpy(b->params,J.paramType[slot],sizeof b->params);
    b->mask=J.defaultMask[slot];
    b->fieldMask=J.fieldMask[slot];
    b->lastClass=J.lastClassMask[slot];
    memcpy(b->values,J.defaults[slot],sizeof b->values);
  }
  // Return the temporary parsing slot to the next real function.
  J.fieldMask[slot]=J.defaultMask[slot]=J.lastClassMask[slot]=J.returnType[slot]=0;
  memset(J.paramType[slot],0,sizeof J.paramType[slot]);
  memset(J.defaults[slot],0,sizeof J.defaults[slot]);
  memset(f,0,sizeof *f);
  J.nfunc--;
}

// Only bindExtern creates targetless imports with a native type
// witness. They may resolve to a later packed source definition only.
// finishProgram rejects every unfilled local slot before execution.
static int reservePackedExtern(const SourceImport *decl) {
  if ((U32)decl->first>=J.nPending || J.nfunc>=JIT_SLOTS-1) {
    bad();
    return 0;
  }
  const LocalPrototype *p=J.pending+decl->first;
  Sym *f=J.functions+J.nfunc++;
  StrCpy(f->name,decl->name);
  int id=f->id=J.nfunc;
  f->type=p->signature;
  J.returnType[id]=p->result;
  J.fieldMask[id]=p->fields;
  J.defaultMask[id]=decl->mask;
  J.lastClassMask[id]=p->lastClass;
  memcpy(J.paramType[id],p->params,sizeof p->params);
  memcpy(J.defaults[id],p->defaults,sizeof p->defaults);
  return 1;
}

// An unresolved source prototype may mention the kernel's forward CDC
// before the packed definition is available. Check the complete member
// layout before linking that pointer to a local source body. This rule
// does not bind a packed record to a native compositor operation.
static int localPrototypeType(int before,int after) {
  if (before==after) return 1;
  if (before<PTR || (before&(PTR-1))!=DC_T || before/PTR!=after/PTR) return 0;
  int ty=after&(PTR-1);
  if (!isClass(ty) || ty-CLASS_T>=J.ns) return 0;
  Structure *s=J.structs+ty-CLASS_T;
  if (s->first<0 || s->last<s->first || s->last>J.nf || s->parent ||
      s->base || !equal(s->name,"CDC")) return 0;
  for (int i=0;i<ITEMS(layoutViews);i++) if (layoutViews[i].type==DC_T) {
    if (layoutViews[i].size!=s->n) return 0;
    int first=layoutViews[i].first;
    for (int j=s->first;j<s->last;j++) {
      Field *a=J.fields+j;
      if (first>=layoutViews[i].end) return 0;
      const NativeField *b=nativeFields+first++;
      int field=a->type==PTR+ty ? PTR+DC_T : a->type;
      if (a->offset!=b->offset || a->count!=b->count ||
          !equal(a->name,b->name) || !externMatch(field,b->type)) return 0;
    }
    return first==layoutViews[i].end;
  }
  return 0;
}
