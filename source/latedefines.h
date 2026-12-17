// DefinePrint and DefineLoad update the task's real hash. Cache bucket
// presence only: a task can remove, shadow or edit a definition at any time.
static int numericDefinition(char *name,I64 *value) {
  if (!Fs || aotActive || !dynamicBuckets[HashStr((U8 *)name)&255] || gridDimension(name)) return 0;
  GHash *h=guestHashLookup((U8 *)name,currentTable(),HTT_DEFINE_STR,1,TRUE,NULL);
  if (!h || MSize((U8 *)h)<sizeof(GHash) || h->cnt!=-1 || !h->data) return 0;
  char *data=literal(h->data);
  if (memoryFault || !data || !*data || StrLen(data)>128) return 0;
  return numericLiteral(data,value);
}
static int numericLiteral(char *data,I64 *value) {
  // Accept a complete signed numeric token. Never turn arbitrary
  // strings in the guest hash into code or evaluate nested directives.
  char *first=data;
  while (*first==' ' || *first==9) first++;
  if (*first=='+' || *first=='-') first++;
  if (!char_bmp_dec_numeric((U8)*first)) return 0;
  static CCmpCtrl cc;
  CmpCtrlNew(&cc,data,0);
  int k=LexOne(&cc), neg=k=='-';
  if (neg || k=='+') k=LexOne(&cc);
  if (k==LX_TK_F64) *value=cc.cur_i64^((U64)neg<<63);
  else if (k==LX_TK_I64) *value=neg ? (I64)(0ULL-(U64)cc.cur_i64) : cc.cur_i64;
  else return 0;
  return LexOne(&cc) ? 0 : k;
}
static void resolveDefinitions(void) {
  if (!env) return;
  J.liveGlobals=env->count;
  for (int i=J.i;i<J.nt;i++) {
    Token *t=J.t+i;
    if (t->k!=TK_NAME && !J.resolved[i]) continue;
    I64 value;
    int k=numericDefinition(t->s,&value);
    if (k) {
      t->k=compilerToken(k);
      t->v=value;
      J.resolved[i]=1;
    } else if (J.resolved[i]) {
      t->k=TK_NAME;
      J.resolved[i]=0;
    }
  }
}
// Only sizes of materialized top-level integer cells may participate in
// extents. The existing dimension evaluator owns overflow and byte limits.
static int activeGlobalSize(char *name,I64 *value) {
  if (!streamReady || aotActive || jitDepth || J.scope || !env) return 0;
  Sym binding,*s=lookup(env->vars,env->count,name);
  U32 addr=0;
  if (!s) {
    addr=packedGlobal(name,&binding);
    if (!addr) return 0;
    s=&binding;
  }
  if (s->count || !(s->type==2 || (s->type>=UINT8 && s->type<=BOOL8))) return 0;
  if (addr) {
    int bytes=width(s->type);
    U8 *cell=checked(addr,bytes,0);
    if (!cell) return 0;
    *value=getWorld(cell,bytes);
    if (signedWidth(s->type)<0) {
      int shift=64-bytes*8;
      *value=(I64)((U64)*value<<shift)>>shift;
    }
  } else {
    if (s->boxed || (U32)(s->id-256)>=J.liveGlobals) return 0;
    *value=env->v[s->id-256];
  }
  return 1;
}
static int dimensionBoundary(int start) {
  if (!streamReady || aotActive || jitDepth || J.suspend || J.definitionsOnly || !env) return 0;
  int i=start;
  if (equal(J.t[i].s,"public")) i++;
  if (i>=J.nt || J.t[i].k!=TK_NAME || !type(J.t[i].s)) return 0;
  i++;
  while (i<J.nt && J.t[i].k=='*') i++;
  if (i>=J.nt || J.t[i++].k!=TK_NAME) return 0;
  while (i<J.nt && J.t[i].k=='[') {
    for (i++;i<J.nt && J.t[i].k!=']';i++) {
      if (J.t[i].k!=TK_NAME) continue;
      Sym s;
      if (lookup(env->vars,env->count,J.t[i].s) || packedGlobal(J.t[i].s,&s)) return 1;
    }
    i++;
  }
  return 0;
}
// Check the literal destinations of definition writes in one source
// statement or procedure. The name is the only compile-time information:
// actual values, branches and user input must come from running the code.
static int writesDefinition(int first,int end,int usedAfter) {
  for (int i=first;i+2<end;i++) {
    Token *p=J.t+i;
    if (p->k!=TK_NAME || (!equal(p->s,"DefinePrint") && !equal(p->s,"DefineLoad")) ||
        p[1].k!='(' || p[2].k!=TK_STR || p[2].v<(U32)J.str ||
        p[2].v>=(U32)J.str+J.sl) continue;
    char *name=(char *)(U32)p[2].v;
    if (gridDimension(name)) continue;
    if (usedAfter<0) return 1;
    for (int j=usedAfter;j<J.nt;j++) {
      Token *t=J.t+j;
      if ((t->k==TK_NAME || J.resolved[j]) && equal(t->s,name))
        return 1;
    }
  }
  return 0;
}
static DefinitionSet definitionCalls(int first,int end) {
  DefinitionSet calls={{0}};
  for (int i=first;i<end;i++) {
    if (J.t[i].k!=TK_NAME) continue;
    Sym *f=lookup(J.functions,J.nfunc,J.t[i].s);
    if (f)
      for (int word=0;word<ITEMS(calls.bits);word++)
        calls.bits[word]|=J.defineCalls[f->id].bits[word];
  }
  return calls;
}
static void recordDefinitions(int first,int end,char *name) {
  Sym *f=lookup(J.functions,J.nfunc,name);
  if (!f) return;
  int id=f->id;
  J.defineCalls[id]=definitionCalls(first,end);
  if (writesDefinition(first,end,-1)) {
    J.defineStart[id]=first;
    J.defineEnd[id]=end;
    J.defineCalls[id].bits[id/64]|=1ULL<<(id%64);
  }
}
static int definitionBoundary(int first) {
  if (J.i>=J.nt || !streamReady || aotActive || jitDepth || J.err || J.suspend) return 0;
  if (writesDefinition(first,J.i,J.i)) return 1;
  DefinitionSet set=definitionCalls(first,J.i);
  for (int word=0;word<ITEMS(set.bits);word++) {
    U64 calls=set.bits[word];
    while (calls) {
      int id=word*64+__builtin_ctzll(calls);
      if (writesDefinition(J.defineStart[id],J.defineEnd[id],J.i)) return 1;
      calls&=calls-1;
    }
  }
  return 0;
}
// Compile only the remaining statements. Preserve procedure IDs, their
// Wasm bodies, globals, source locations, token offsets and string storage.
// Earlier side effects (including all popup replies) must occur just once.
static int compileAfterDefines(void) {
  if (++J.stages>64) {bad();return 0;}
  int n=0;
  for (int i=0;i<J.siteCount;i++)
    if ((U32)J.sites[i].addr-(U32)J.body<sizeof J.body) J.sites[n++]=J.sites[i];
  J.siteCount=n;
  J.out=J.main;
  // A function waiting on input may have been compiled in a previous
  // window. Its caller still needs continuation guards in the new body.
  J.offset=J.mainpos=J.mainlen=J.result=0;
  J.ask=J.mainWait;
  memset(J.cursor,255,sizeof J.cursor);
  streamReady=1;
  int size=finishProgram();
  streamReady=0;
  return size;
}
