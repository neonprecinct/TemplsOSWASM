// Classes declared by a prior source statement may be present in this
// task's hash before a prompt has loaded their CHashClass layout.
static int pfTypeName(char *name) {
  int ty=type(name);
  if (ty || !Fs || aotActive) return ty;
  GHash *h=guestHashLookup((U8 *)name,(GTable *)guestHashTable(),HTT_CLASS,1,FALSE,NULL);
  if (!h || MSize((U8 *)h)!=sizeof world.class_records[0]) return 0;
  return packedType((U32)h);
}
// Share the checked constant-expression grammar with the regular
// declaration compiler. This is a side-effect-free routing decision.
// PrsArrayDims still constructs all CArrayDim nodes during parsing.
static int pfExtent(CCmpCtrl *scan,int *result) {
  int k=Lex(scan);
  if (k==']') { *result=0; return 1; }
  if (jitDepth+1>=COMPILER_LEVELS) return 0;
  ++jitDepth;
  J.i=J.nt=J.err=J.ns=J.nf=J.local=J.spellingEnd=0;
  memset(J.spellingSlots,0,sizeof J.spellingSlots);
  while (k && k!=']' && k!=LX_ERROR && k!=LX_TK_INS_BIN && J.nt<256) {
    Token *t=J.t+J.nt++;
    *t=(Token){.s="", .k=compilerToken(k)};
    if (k==LX_TK_IDENT) {
      t->s=tokenName(scan->ident);
      if (J.nt>=3 && t[-1].k=='(' && t[-2].k==TK_NAME && equal(t[-2].s,"sizeof"))
        pfTypeName(scan->ident);
    }
    if (k==LX_TK_I64 || k==LX_TK_CHAR_CONST) t->v=scan->cur_i64;
    k=Lex(scan);
  }
  J.t[J.nt]=(Token){.s=""};
  I64 count;
  int ok=k==']' && extentExpr(255,&count,0) && !J.err && J.i==J.nt &&
         count>=1 && count<=1048576;
  if (ok) *result=count;
  --jitDepth;
  return ok;
}
