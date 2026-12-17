// PrsStmt changes extern and _extern to import declarations while
// OPTf_EXTERNS_TO_IMPORTS is set. These are references, not Wasm bodies.
// The name only becomes callable after resolving a real service or AOT
// signature. In particular, unavailable system symbols have no address.
typedef struct {
  char *symbol,*target;
  int opcode,argc,variadic;
  char *types[17];
} SystemImport;
static const SystemImport importMap[]={
#include "importmap.inc"
};
typedef struct {
  int argc,variadic,args[16],mask,lastClass;
  I64 values[16];
} ImportPrototype;
static void importParams(ImportPrototype *p,int depth);
static char *importName(int *ty,int depth) {
  if (!accept('(')) {
    char *name=TOK.s;
    need(TK_NAME);
    return name;
  }
  need('*');
  int indirect=pointerType(0);
  char *name=TOK.s;
  need(TK_NAME);
  need(')');
  need('(');
  ImportPrototype cb={0};
  importParams(&cb,depth+1);
  if (cb.argc>6 || cb.variadic) *ty=indirect+PTR+1;
  else {
    int mask=0;
    for(int i=0;i<cb.argc;i++) if(cb.args[i]==REAL_T) mask|=1<<i;
    *ty=indirect+CB_TYPE+cb.argc+(mask<<3)+callbackResult(*ty);
  }
  return name;
}
static void importParams(ImportPrototype *p,int depth) {
  if (depth>3) {bad();return;}
  if (K!=')') do {
    if (K==TK_RANGE && TOK.v==3) {
      J.i++;
      p->variadic=1;
      break;
    }
    if (p->argc>=16 || J.err) {bad();return;}
    int i=p->argc++,ty=consumeType();
    if (K==TK_NAME || K=='(') importName(&ty,depth);
    p->args[i]=ty;
    if (accept('=')) {
      int real=0;
      I64 value;
      if (nameis("lastclass")) {
        if (!i || ty!=PTR+UINT8 || depth) {bad();return;}
        value=0;
        p->lastClass|=1<<i;
      } else if (K==TK_STR) { value=TOK.v; J.i++; }
      else if (!numberExpr(255,&value,0,&real)) {bad();return;}
      if (real && ty!=REAL_T) {bad();return;}
      if (!real && ty==REAL_T) value=realBits((F64)value);
      p->mask|=1<<i;
      p->values[i]=value;
    }
  } while(!J.err && (accept(',')||accept(';')));
  need(')');
}
static int importTypeMatch(int ty,char *label) {
  if (!*label) return 1; // callback or varargs, checked at the call
  int n=StrLen(label),stars=0;
  while(n && label[n-1]=='*') n--,stars++;
  char base[48];
  if (n>=sizeof base) return 0;
  memcpy(base,label,n);
  base[n]=0;
  return ty==type(base)+stars*PTR;
}
static int importNativeType(int ty) {
  int base=ty&(PTR-1);
  if (isClass(base) && base-CLASS_T<J.ns) {
    int native=nativeType(J.structs[base-CLASS_T].name);
    if (native && width(native)==width(base)) return ty-base+native;
  }
  return ty;
}
enum { LEXICAL_TRANSFER=-2 };
static void addImport(char *name,int ty,ImportPrototype *p,int aliased,const SystemImport *sys) {
  if (J.nImports>=ITEMS(J.imports)) {bad();return;}
  SourceImport *slot=J.imports+J.nImports++;
  *slot=(SourceImport){.name=name,.native=-1};
  char *target=name;
  if (!aliased && ty==1 && !p->argc && !p->variadic &&
      (equal(name,"TestExcept") || equal(name,"TakeExcept"))) {
    // A branch target belongs to this body, never the exports table.
    slot->native=LEXICAL_TRANSFER;
    return;
  }
  if (aliased) {
    if (!sys) return;
    if (sys->argc!=p->argc || sys->variadic!=p->variadic || !importTypeMatch(ty,sys->types[0])) {bad();return;}
    for (int i=0;i<p->argc;i++)
      if (!importTypeMatch(p->args[i],sys->types[i+1])) {bad();return;}
    target=sys->target;
  }
  if (p->argc<0 || (!p->argc && (findGuestRecord(target)>=0 ||
      equal(target,"Fs") || equal(target,"Gs")))) {
    slot->target=target;
    return;
  }
  int builtin=0;
  for (int i=0;built[i].name;i++) if (equal(target,built[i].name)) {
    builtin=built[i].id!=UNAVAILABLE;
    break;
  }
  int idx=findNative(target);
  if (idx<0 || !tableSlot(idx) || !nativeDecls[idx].prototype || (builtin && aliased)) {
    if (builtin) slot->target=target;
    return;
  }
  const NativeDecl *d=nativeDecls+idx;
  if (d->params!=p->argc || d->variadic!=p->variadic ||
      d->prototype[0]!=importNativeType(ty)) return;
  int changed=p->mask!=d->defaults || p->lastClass!=d->classMask;
  for (int i=0;i<p->argc;i++) {
    if (d->prototype[i+1]!=importNativeType(p->args[i])) return;
    if ((p->mask&(1<<i)) && (p->values[i]!=d->value[i] || (d->textMask&(1<<i))))
      changed=1;
  }
  slot->target=target;
  // Preserve specialized services for the usual declaration. A custom
  // default on a matched prototype belongs to the importing call site.
  if (builtin && !changed) return;
  slot->native=idx;
  slot->mask=p->mask;
  slot->lastClass=p->lastClass;
  slot->first=J.nImportValues;
  for (int i=0;i<p->argc;i++) if (p->mask&(1<<i)) {
    if (J.nImportValues>=ITEMS(J.importValues)) {bad();return;}
    J.importValues[J.nImportValues++]=p->values[i];
  }
}
static int parseImport(void) {
  int converted=TOK.literalLen==-2;
  int fromHeader=converted && TOK.v==16;
  if (!converted && !is("import") && !is("_import")) return 0;
  if (is("extern") && J.t[J.i+1].k==TK_NAME && equal(J.t[J.i+1].s,"class")) return 0;
  int internal=is("_intern"),aliased=internal||is("_import")||is("_extern");
  J.i++;
  const SystemImport *sys=NULL;
  if (aliased) {
    I64 opcode=-1;
    char *symbol=TOK.s;
    if (internal) {
      if (!extentExpr(255,&opcode,0) || opcode<0 || opcode>65535) {bad();return 1;}
    } else need(TK_NAME);
    for (int i=0;i<ITEMS(importMap);i++)
      if (internal ? importMap[i].opcode==opcode : equal(symbol,importMap[i].symbol)) {
        sys=&importMap[i];
        break;
      }
  }
  int ty=consumeType();
  do {
    char *name=importName(&ty,0);
    ImportPrototype p={0};
    if (accept('(')) importParams(&p,0);
    else {
      p.argc=-1;
      if (K=='[') {ArrayShape dims; arrayLength(ty,&dims);}
    }
    if (J.err) break;
    int unusedArg=0;
    if (fromHeader && !aliased && !p.variadic) {
      // KLoad, PrsExp and CExcept return different types than their
      // public declarations. Keep the actual linked result types.
      // AsmLineLst uses LexPutLine's pointer to advance to the next line.
      if (equal(name,"Load") && ty==PTR+UINT8 && p.argc==3 && p.mask==6 &&
          p.args[0]==PTR+UINT8 && p.args[1]==2 &&
          importNativeType(p.args[2])==PTR+nativeType("CBinFile"))
        ty=p.args[2];
      if (p.argc==2 && !p.mask && importNativeType(p.args[0])==PTR+nativeType("CCmpCtrl")) {
        if (equal(name,"IsLexExpression2Bin") && ty==2 && p.args[1]==2*PTR+UINT8)
          ty=BOOL8;
        if (equal(name,"LexPutLine") && ty==1 && p.args[1]==PTR+UINT8)
          ty=PTR+UINT8;
      }
      // CMain.HC defines and invokes CInit() with no parameters.
      // CompilerB.HH also permits a caller to supply a Bool first.
      if (equal(name,"CInit") && ty==1 && p.argc==1 && !p.mask && p.args[0]==BOOL8) {
        unusedArg=BOOL8;
        p.argc=0;
      }
    }
    // KernelC declares an I64 note, while KMisc consumes an I8.
    // Calls through the original ISO header must use the actual
    // callee's signed byte conversion. Keep user prototypes strict.
    if (fromHeader && !aliased && equal(name,"Ona2Freq") &&
        ty==REAL_T && p.argc==1 && p.args[0]==2 && !p.mask && !p.variadic)
      p.args[0]=INT8;
    // StrA compares each byte to an I64. The public KernelC declaration
    // spells the character as U8, unlike the linked definition.
    if (fromHeader && !aliased && equal(name,"StrOcc") && ty==2 &&
        p.argc==2 && p.args[0]==PTR+UINT8 && p.args[1]==UINT8 && !p.mask && !p.variadic)
      p.args[1]=2;
    // The spawnable entry points take a defaulted, unused I64 argument
    // in KTask and Mouse, omitted from KernelC's no-argument spelling.
    if (fromHeader && !aliased && !p.argc && !p.mask && !p.variadic &&
        ((ty==1 && (equal(name,"SrvCmdLine") || equal(name,"UserCmdLine"))) ||
         (ty==BOOL8 && equal(name,"MsHardDrvrInstall")))) {
      p.argc=p.mask=1;
      p.args[0]=2;
      p.values[0]=0;
    }
    // The drive letter is passed in an I64 by DskFmt.HC.
    if (fromHeader && !aliased && equal(name,"Fmt") && ty==1 &&
        p.argc==4 && p.args[0]==UINT8 && !p.variadic) p.args[0]=2;
    // KernelC callers discard the transfer status. The browser disk
    // adapter returns Bool to report failed or out-of-range transfers.
    if (fromHeader && !aliased && ty==1 &&
        (equal(name,"ATAReadBlks") || equal(name,"ATAWriteBlks")))
      ty=BOOL8;
    addImport(name,ty,&p,aliased,sys);
    if (!J.err) J.imports[J.nImports-1].unusedArg=unusedArg;
    if (p.argc>=0 || !accept(',')) break;
    ty=pointerType(ty&(PTR-1));
  } while (!J.err);
  // Consecutive public prototypes also occur without a separator.
  if (!is("public")) need(';');
  return 1;
}
static SourceImport *sourceImport(char *name) {
  for (int i=J.nImports-1;i>=0;i--)
    if (equal(name,J.imports[i].name)) return &J.imports[i];
  return NULL;
}
