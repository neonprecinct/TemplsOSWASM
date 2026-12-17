// ExeFile may define procedures against an already running caller. A
// WebAssembly table cannot grow new function definitions in place. Emit an
// extended module with the same procedure indices and a callback-only entry.
// Older addresses keep referring to their original bodies after redefinition.
typedef __typeof__(J) SourceFrame;
static void copyProcedures(SourceFrame *to, SourceFrame *from) {
#define KEEP(f) memcpy(&to->f,&from->f,sizeof to->f)
  KEEP(functions); KEEP(nfunc); KEEP(serviceAdapters); KEEP(start); KEEP(length);
  KEEP(defaults); KEEP(fieldMask); KEEP(defaultMask); KEEP(lastClassMask);
  KEEP(paramType); KEEP(returnType); KEEP(waits); KEEP(keyWaits);
  KEEP(siteCount); KEEP(sites); KEEP(trackStack); KEEP(trackCarry);
  KEEP(libraryUnits); KEEP(loadedFrom); KEEP(loadCalls);
  to->funpos=from->funpos;
  memcpy(to->body,from->body,from->funpos);
  to->sl=from->sl;
  memcpy(to->str,from->str,from->sl);
#undef KEEP
}
static int loadedDepth;
static I64 callLoaded(int id) {
  if (!J.loadCalls || !J.loadedFrom || id<J.loadedFrom || id>J.nfunc ||
      !J.length[id] || J.functions[id-1].type & ARG_COUNT_MASK ||
      loadedDepth || jitDepth || reentry || activeWorker || !foregroundCodeSize) {
    memoryFault=1;
    return 0;
  }
  I64 args[]={0,0,0,0,0,0,id}, *save=activeCallback;
  activeCallback=args;
  loadedDepth++;
  I64 result=execute(foregroundModule,foregroundCodeSize);
  loadedDepth--;
  activeCallback=save;
  return result;
}
static int loadProcedures(char *src,int isfile,I64 *result) {
  if (loadedDepth || reentry || activeWorker || !env || activeCallback ||
      (!isfile && (!J.loadedFrom || !StrMatch((U8 *)"&",(U8 *)src)))) return 0;
  // Compile in the owner's slot so absolute references to the string pool
  // and class metadata remain stable. The spare slot is only a snapshot.
  enum { slot=COMPILER_LEVELS-1 };
  int oldFile=compilingFile,oldPos=pos;
  SourceFrame *parent=&jitFrames[slot];
  *parent=J;
  beforeCompile[slot]=*env;
  attachments[slot]=attachments[0];
  displayMacros[slot]=displayMacros[0];
  memcpy(jitSources[slot],sourceText,sizeof sourceText);
  StrCpy(sourceText,src);
  compilingFile=isfile;
  memset(&J,0,sizeof J);
  copyProcedures(&J,parent);
  J.ns=parent->ns;
  J.nf=parent->nf;
  memcpy(J.structs,parent->structs,sizeof J.structs);
  // Field names point into this slot's immutable spelling arena.
  // Reinstall the original strings and index before lexing the child.
  // Its private additions disappear when the parent snapshot returns.
  J.spellingEnd=parent->spellingEnd;
  memcpy(J.spellings,parent->spellings,J.spellingEnd);
  memcpy(J.spellingSlots,parent->spellingSlots,sizeof J.spellingSlots);
  memcpy(J.fields,parent->fields,sizeof J.fields);
  if (!J.loadedFrom) J.loadedFrom=J.nfunc+1;
  J.out=J.main;
  J.included=isfile;
  CCmpCtrl macros;
  macros.def_size=0;
  macros.def_count=parent->numDefines;
  macros.arena=displayMacros[0];
  if (macros.def_count) {
    int last=macros.def_count-1;
    macros.def_size=macros.arena.defs[last].data+macros.arena.defs[last].length;
  }
  inheritedDefs[0]=&macros;
  tokens(sourceText);
  inheritedDefs[0]=NULL;
  if (!J.err) preprocess();
  if (!J.err) resolveDefinitions();
  if (J.hasAttachment) bad();
  if (isfile) {
    // Only declaration-only includes can be linked without evaluating
    // top-level statements. Other files use normal nested compilation.
    while (!J.err && K) {
      if (accept(';')) continue;
      nameis("public");
      int external=nameis("extern");
      int ty=consumeType();
      char *name=declarator(&ty);
      need('(');
      if (!J.err) procedure(name,ty,external);
    }
    if (J.nfunc==parent->nfunc || J.offset) bad();
    for (int i=parent->nfunc+1;i<=J.nfunc;i++)
      if (!J.length[i] || J.keyWaits[i]) bad();
  } else {
    while (!J.err && K) statement();
    if (!J.loadedAddress) bad();
  }
  if (!J.err && env->count==beforeCompile[slot].count) {
    integer(0);
    emit(11);
  } else bad();
  int size=J.err ? 0 : programModule();
  if (size && !isfile && J.sl>parent->sl) {
    memcpy(parent->str+parent->sl,J.str+parent->sl,J.sl-parent->sl);
    parent->sl=J.sl;
  }
  if (size && isfile) {
    copyProcedures(parent,&J);
    foregroundCodeSize=size;
    memcpy(foregroundModule,code,size);
  }
  memcpy(sourceText,jitSources[slot],sizeof sourceText);
  displayMacros[0]=displayMacros[slot];
  attachments[0]=attachments[slot];
  *env=beforeCompile[slot];
  J=*parent;
  pos=oldPos;
  compilingFile=oldFile;
  if (size && !isfile) *result=execute(code,size);
  return size!=0;
}
