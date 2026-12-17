// Classes defined at the prompt are V5.03 CHashClass allocations. Preserve
// their order in this terminal so pointer signatures can reuse the same
// compiler type numbers after the transient Wasm emitter has been reset.
static int pfLoadClasses(Environment *live) {
  if (!live || live->nclasses<0 || live->nclasses>ITEMS(live->classRecords)) return 0;
  for (int i=0; i<live->nclasses; i++) {
    U32 record=live->classRecords[i];
    if (MSize((U8 *)record)!=sizeof world.class_records[0] ||
        packedLayout(record,sizeof world.class_records[0][0])!=CLASS_T+i) return 0;
  }
  return 1;
}
static int pfRememberClass(U32 record) {
  Environment *live=envs+(Fs-tasks-2);
  J.ns=J.nf=0;
  if (live->nclasses>=ITEMS(live->classRecords) || !pfLoadClasses(live) ||
      packedLayout(record,sizeof world.class_records[0][0])!=CLASS_T+live->nclasses ||
      J.ns!=live->nclasses+1) return 0;
  live->classRecords[live->nclasses++]=record;
  return 1;
}
// Instance declarators share the same shape whether attached directly
// to a class body or introduced later by that class name.
static int pfInstances(CCmpCtrl *scan,int k,PackedScript *script) {
  do {
    int stars=0;
    while (k=='*') { stars++; k=Lex(scan); }
    if (stars>=PTR_STARS_NUM || k!=LX_TK_IDENT || !pfScriptAdd(script,scan->ident,PS_CELL)) return 0;
    k=Lex(scan);
    int rank=0,total=1;
    while (k=='[') {
      int extent;
      if (++rank>8 || !pfExtent(scan,&extent) || !extent || extent>1048576/total) return 0;
      total*=extent;
      k=Lex(scan);
    }
    if (k!=',') break;
    k=Lex(scan);
  } while (1);
  return k==';';
}
// Look ahead only far enough to distinguish a single named class from
// bootstrap-only syntax. PrsClass and PrsVarLst own layout and metadata.
static int pfClassDecl(CCmpCtrl *scan,int mode,char *name,PackedScript *script) {
  if (mode==PF_FILE || Lex(scan)!=LX_TK_IDENT || type(scan->ident) ||
      Fs<tasks+2 || Fs>=tasks+2+MAX_USERS) return 0;
  Environment *live=envs+(Fs-tasks-2);
  // Only direct prompt declarations register a permanent type number in
  // pfRememberClass. Avoid renumbering earlier bootstrap types there.
  // ExePutS2 and CmpBuf use the live compiler's own class records.
  if (mode==PF_PROMPT) {
    if (live->nclasses>=ITEMS(live->classRecords)) return 0;
    for (char *p=live->definitions; *p; p++)
      if (match(p,"class ")) return 0;
  }
  char id[48];
  StrCpy(id,scan->ident);
  if (!pfScriptAdd(script,id,PS_CLASS)) return 0;
  if (name) StrCpy(name,id);
  int k=Lex(scan);
  if (k==':') {
    if (Lex(scan)!=LX_TK_IDENT || !pfRecord(type(scan->ident))) return 0;
    k=Lex(scan);
  }
  if (k!='{') return 0;
  int members=0;
  for (;;) {
    k=Lex(scan);
    if (k=='}') break;
    if (k!=LX_TK_IDENT || ++members>128) return 0;
    int ty=type(scan->ident), self=equal(id,scan->ident);
    if (!self && !pfScalar(ty) && !pfRecord(ty)) return 0;
    do {
      k=Lex(scan);
      if (self && k!='*') return 0;
      while (k=='*') k=Lex(scan);
      if (k!=LX_TK_IDENT) return 0;
      k=Lex(scan);
      while (k=='[') {
        int extent;
        if (!pfExtent(scan,&extent) || !extent) return 0;
        k=Lex(scan);
      }
      while (k==LX_TK_IDENT) {
        k=Lex(scan);
        if (k==LX_TK_STR) {k=Lex(scan);continue;}
        for (;;) {
          if (k=='&' || k=='-' || k=='+') k=Lex(scan);
          if (k!=LX_TK_F64 && k!=LX_TK_I64 && k!=LX_TK_IDENT) return 0;
          k=Lex(scan);
          if (k!='+' && k!='-' && k!='/' && k!='*') break;
          k=Lex(scan);
        }
      }
    } while (k==',');
    if (k!=';') return 0;
  }
  k=Lex(scan);
  // PrsStmt passes declarators following the closing brace directly
  // to PrsGlblVarLst. Accept named instances, pointer lists and arrays.
  if (k!=';' && !pfInstances(scan,k,script)) return 0;
  return members && (mode!=PF_PROMPT || !Lex(scan)) ? PF_CLASS_DECL : 0;
}
static int pfRecordInit(CCmpCtrl *scan) {
  if (Lex(scan)!='{') return 0;
  int depth=1;
  while (depth) {
    int k=Lex(scan);
    if (k=='{') {if (++depth>12) return 0;}
    else if (k=='}') depth--;
    else if (k!=',' && k!='-' && k!='+' && k!=LX_TK_CHAR_CONST &&
             k!=LX_TK_I64 && k!=LX_TK_F64 && k!=LX_TK_STR) return 0;
  }
  return 1;
}
