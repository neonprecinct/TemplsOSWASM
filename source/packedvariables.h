// Recognize typed cells in the V5.03 task hash. Bootstrap variables use
// Environment slots and stay in that compiler, even on a name collision.
static int pfVariable(char *name) {
  if (!Fs || aotActive || !ident((U8)*name)) return 0;
  if (Fs>=tasks+2 && Fs<tasks+2+MAX_USERS) {
    Environment *live=envs+(Fs-tasks-2);
    if (lookup(live->vars,live->count,name)) return 0;
  }
  GHash *h=guestHashLookup((U8 *)name,(GTable *)guestHashTable(),HTT_GLBL_VAR,1,FALSE,NULL);
  if (!h || MSize((U8 *)h)!=GUEST_GLOBAL_SIZE) return 0;
  U64 c=getWorld((U8 *)h+OFF_meta_gv_var_class,8);
  if (c-(U32)world.class_records>=sizeof world.class_records &&
      c-(U32)world.cmp_types>=sizeof world.cmp_types) {
    int i=0;
    while (i<J.ns && (!J.structs[i].packedAddress ||
          c-J.structs[i].packedAddress>=sizeof world.class_records[0])) i++;
    if (i==J.ns && !packedType(c)) return 0;
  }
  Sym v;
  return packedBinding((U8 *)h,&v) && (pfType(v.type) || pfAggregate(v.type)) ? v.type : 0;
}
static int pfVariableType(LexSession *s, U64 data, U64 cls, int *record) {
  if (!data || data>0xffffffffU) return 0;
  for (int i=0; i<s->nglobals; i++) {
    U8 *h=(U8 *)s->globals[i];
    if (MSize(h)!=GUEST_GLOBAL_SIZE || !(getWorld(h+OFF_meta_gv_type,4)&HTT_GLBL_VAR) ||
        data!=getWorld(h+OFF_meta_gv_data_addr,8) ||
        cls!=getWorld(h+OFF_meta_gv_var_class,8)+sizeof world.cmp_types[0][0]) continue;
    Sym v;
    *record=i+1;
    return packedBinding(h,&v) && (pfType(v.type) || pfAggregate(v.type)) ? v.type : -1;
  }
  return 0;
}
static void pfReleaseVariable(U8 *h) {
  if (MSize(h)!=GUEST_GLOBAL_SIZE) return;
  guestFree(getWorld(h+OFF_meta_gv_data_addr,8));
  U64 link=getWorld(h+OFF_meta_gv_dim+OFF_meta_dim_next,8);
  while (link && link<=0xffffffffU && MSize((U8 *)(U32)link)==GUEST_DIM_SIZE) {
    U64 next=getWorld((U8 *)(U32)link+OFF_meta_dim_next,8);
    guestFree(link);
    link=next;
  }
}
// KernelA's signed and unsigned 16, 32 and 64 bit union types expose
// a one-dimensional array for each smaller integer width.
static int pfIntView(int ty) {
  return ty==2 || (ty>=UINT16 && ty<=UINT64);
}
static int pfIntTag(char *name) {
  return equal(name,"i8") || equal(name,"u8") || equal(name,"i16") ||
         equal(name,"u16") || equal(name,"i32") || equal(name,"u32");
}
static int pfParts(int parent,int item) {
  if (!pfIntView(parent) || item<UINT8 || item>INT32 || width(item)>=width(parent)) return 0;
  return width(parent)/width(item);
}
static int pfVariableTail(CCmpCtrl *scan,int mode,int ty,PackedScript *script) {
  for (int i=0;i<480;i++) {
    int k=Lex(scan);
    if (k==';') return mode!=PF_PROMPT || pfPromptFollowing(scan,1);
    if (k=='.' || k==LX_TK_DEREFERENCE) {
      if (Lex(scan)!=LX_TK_IDENT || (!J.ns && !vectorType(ty%PTR) &&
          (!script || !script->classes) && !pfIntTag(scan->ident))) return 0;
      continue;
    }
    if (!k || k==LX_ERROR || k=='{' || k=='}' || k=='#') return 0;
    if (k==LX_TK_IDENT) {
      I64 value;
      if (!pfScriptFind(script,scan->ident) && !pfVariable(scan->ident) && !findConstant(scan->ident,&value) && !realConstant(scan->ident,&value) &&
          !numericDefinition(scan->ident,&value) && !pfNamed(scan->ident) && pfScanInternal(scan->ident)<0 &&
          !pfScalar(type(scan->ident))) return 0;
    }
  }
  return 0;
}
// Only complete, rectangular aggregate initializers enter this path.
// The regular array compiler also supports partial and flat initializer lists.
static int pfArrayValues(CCmpCtrl *scan,int *dims,int rank,int isString) {
  int k=Lex(scan);
  if (isString && rank==1 && k==LX_TK_STR)
    return !*dims || scan->cur_str_len<=*dims;
  if (k!='{') return 0;
  int n=0;
  do {
    if (++n>1048576 || (*dims && n>*dims)) return 0;
    if (rank>1) {
      if (!pfArrayValues(scan,dims+1,rank-1,isString)) return 0;
    } else {
      k=Lex(scan);
      if (k=='-' || k=='+') k=Lex(scan);
      I64 value;
      if (k!=LX_TK_I64 && k!=LX_TK_F64 && k!=LX_TK_CHAR_CONST &&
          !(k==LX_TK_IDENT && (realConstant(scan->ident,&value) || numericDefinition(scan->ident,&value)))) return 0;
    }
  } while ((k=Lex(scan))==',');
  return k=='}' && (!*dims || n==*dims);
}
// A single complete declarator can be committed or unlinked as a unit.
// The authoritative extent, initializer and type calculations are in
// PrsGlblVarLst and PrsVarInit2, not in this look-ahead cursor.
static int pfVariableDecl(CCmpCtrl *scan,int k,int ty,int stars,char *name,int mode,PackedScript *script) {
  if (Fs>=tasks+2 && Fs<tasks+2+MAX_USERS) {
    Environment *live=envs+(Fs-tasks-2);
    if (lookup(live->vars,live->count,name)) return 0;
  }
  if (pfNamed(name) || internalByName(name)>=0) return 0;
  I64 value;
  if (findConstant(name,&value) || numericDefinition(name,&value)) return 0;
  int array=0, braces=0, parens=0,dims[8]={0},total=1;
  while (k=='[') {
    if (array==ITEMS(dims) || !pfExtent(scan,&dims[array])) return 0;
    if (!dims[array] && array) return 0;
    if (dims[array]>1048576/total) return 0;
    if (dims[array]) total*=dims[array];
    array++;
    k=Lex(scan);
  }
  if (vectorType(ty) && !stars && k=='=') {
    // The packed vector member list has an exact number of components.
    // Leave partial/flat initializers to the regular declaration parser.
    if (array>=ITEMS(dims)) return 0;
    dims[array]=vectorCount(ty);
    if (!pfArrayValues(scan,dims,array+1,0)) return 0;
    k=Lex(scan);
  } else if (pfRecord(ty) && !stars && k=='=') {
    if (!pfRecordInit(scan)) return 0;
    k=Lex(scan);
  } else if (array) {
    if (k=='=') {
      if (!pfArrayValues(scan,dims,array,ty==UINT8 && !stars)) return 0;
      k=Lex(scan);
    } else if (!dims[0]) return 0;
  } else if (k=='=') {
    for (int i=0;i<480;i++) {
      k=Lex(scan);
      if (k==';') break;
      if (k=='(') parens++;
      else if (k==')') parens--;
      else if (k=='{') braces++;
      else if (k=='}') braces--;
      else if (k==',' && (parens||braces)) continue;
      else if (k==',') break;
      else if (k==LX_TK_IDENT) {
        if (!findConstant(scan->ident,&value) && !realConstant(scan->ident,&value) &&
            !numericDefinition(scan->ident,&value) && !pfVariable(scan->ident)) return 0;
      } else if (k!=LX_TK_I64 && k!=LX_TK_F64 && k!=LX_TK_CHAR_CONST &&
                 k!='-' && k!='+' && k!='*' && k!='/' && k!='%' && k!='&' &&
                 k!='|' && k!='~' && k!='!' && k!='[' && k!=']') return 0;
      if (parens<0 || braces<0) return 0;
    }
  }
  // In a file, a single PrsGlblVarLst can introduce several scalar
  // names. Keep a prompt declaration atomic for rollback on error.
  if (mode!=PF_PROMPT && !stars && !array && pfScalar(ty)) {
    while (k==',') {
      if (Lex(scan)!=LX_TK_IDENT || !pfScriptAdd(script,scan->ident,PS_CELL)) return 0;
      k=Lex(scan);
    }
  }
  if (k!=';' || parens || braces || (mode==PF_PROMPT && Lex(scan))) return 0;
  return PF_GLOBAL_DECL;
}
