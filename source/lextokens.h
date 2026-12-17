// The lexer uses the original KernelA token codes. Convert at the boundary to
// the compact statement compiler codes so both backends use the same stream.
static int compilerToken(int k) {
  switch (k) {
  case LX_TK_DIV_EQU:
    return TK_DIVIDE;
  case LX_TK_MOD_EQU:
    return TK_MODULO;
  case LX_TK_AND_EQU:
    return TK_BITAND;
  case LX_TK_OR_EQU:
    return TK_BITOR;
  case LX_TK_XOR_EQU:
    return TK_BITXOR;
  case LX_TK_SHL_EQU:
    return TK_LSHIFT;
  case LX_TK_SHR_EQU:
    return TK_RSHIFT;
  case LX_TK_DOT_DOT:
    return TK_RANGE;
  case LX_TK_ELLIPSIS:
    return TK_RANGE;
  case LX_TK_F64:
    return TK_F64;
  case LX_TK_IDENT:
    return TK_NAME;
  case LX_TK_STR:
    return TK_STR;
  case LX_TK_CHAR_CONST:
  case LX_TK_I64:
  case LX_TK_INS_BIN:
    return TK_I64;
  case LX_TK_SHL:
    return TK_SHL;
  case LX_TK_SHR:
    return TK_SHR;
  case LX_TK_LESS_EQU:
    return TK_LESS_EQU;
  case LX_TK_GREATER_EQU:
    return TK_GREATER_EQU;
  case LX_TK_EQU_EQU:
    return TK_EQU_EQU;
  case LX_TK_NOT_EQU:
    return TK_NOT_EQU;
  case LX_TK_AND_AND:
    return TK_AND_AND;
  case LX_TK_XOR_XOR:
    return TK_XOR_XOR;
  case LX_TK_OR_OR:
    return TK_OR_OR;
  case LX_TK_PLUS_PLUS:
    return TK_INC;
  case LX_TK_MINUS_MINUS:
    return TK_DEC;
  case LX_TK_ADD_EQU:
    return TK_PLUS;
  case LX_TK_SUB_EQU:
    return TK_MINUS;
  case LX_TK_MUL_EQU:
    return TK_TIMES;
  case LX_TK_DEREFERENCE:
    return TK_ARROW;
  default:
    return k;
  }
}

// Replace a recognized grid loop in the temporary source, leaving line
// counts and all subsequent byte offsets intact for compiler diagnostics.
static void terrainCall(char *dst,int length,const char *call) {
  int n=StrLen(call),lines=0;
  for (int i=0;i<length;i++) lines+=dst[i]=='\n';
  if (n+lines>length) return;
  memcpy(dst,call,n);
  memset(dst+n,' ',length-n-lines);
  memset(dst+length-lines,'\n',lines);
}

static void aotDateLiteral(char *,int);
// The KW_INCLUDE path from Compiler/Lex.HC. The file loader reuses a
// read buffer, so copy each source to a stable offset before the next read.
// A top-level Cd("...");; changes the base for following includes in
// this compilation. Keep it local until the linked Cd statement runs.
// Failed compilation or a syntax probe must never move the caller.
static int lexicalPath(char *base, char *name, char *buf, int dir) {
  char joined[512];
  if (*base && *name == '/') {
    // A rooted include after Cd(__DIR__);; inherits that drive even
    // though the containing source has not executed at the prompt yet.
    if (StrLen(name) > 508)
      return 0;
    joined[0] = *base;
    joined[1] = ':';
    StrCpy(joined + 2, name);
    name = joined;
  } else if (*base && *name && name[1] != ':') {
    int n = StrLen(base);
    if (n + StrLen(name) > 508)
      return 0;
    StrCpy(joined, base);
    if (joined[n - 1] != '/')
      joined[n++] = '/';
    StrCpy(joined + n, name);
    name = joined;
  }
  return dir ? dirNameAbs(name, buf) : fileNameAbs(name, buf);
}
static void lexicalCd(char *base) {
  if (J.nt < 2 || J.t[J.nt-1].k != ';') return;
  Token *cd = J.t + J.nt - 2;
  char next[512], *path = "~";
  if (J.nt>=5 && cd->k==')' && cd[-1].k==TK_STR && cd[-2].k=='(') {
    cd-=3;
    path=J.str+cd[2].v;
  }
  if (cd->k != TK_NAME || !equal(cd->s, "Cd") ||
      (cd != J.t && cd[-1].k != ';' && cd[-1].k != '}'))
    return;
  if (StrLen(path) < 511 && lexicalPath(base, path, next, 1) &&
      StrLen(next) < sizeof Fs->dir && readDirectory(next))
    StrCpy(base, next);
}
// Retain the outer compilation's source positions across nested #exe
// runs. Generated prelinked stubs have no corresponding source line.
static struct {
  int first, end;
  char name[512];
} errorSources[128];
static int errorSourceCount;
// Build-time variants replace hardware-specific sections with portable HolyC.
// Feed all statements and definitions through this same HolyC lexer.
// A single edited byte leaves the source exactly as supplied by the user.
static CCmpCtrl *inheritedDefs[COMPILER_LEVELS];
static char *criticalSource(char *path,char *data,int size,int *systemHeader) {
  // The private object compiler requests source only, with neither
  // service permissions nor effects on the enclosing prompt's survey.
  int object=systemHeader==NULL;
  static const struct {
    const char *path,*compressed,*original,*source;
    int size,kind,compiler_target;
    const char *saved;
  } files[] = {
#include "criticalsource.inc"
  };
  for(int i=0;i<ITEMS(files);i++) {
    if (size!=files[i].size ||
        (!isoSourcePath(path,files[i].path) && !isoSourcePath(path,files[i].compressed)))
      continue;
    if (files[i].kind==KCFG_UNIT && !inheritedDefs[jitDepth]) continue;
    for (int j=0;j<size;j++) if (data[j]!=files[i].original[j])return NULL;
    if (object) {
      if (files[i].saved) return (char *)files[i].saved;
      return files[i].compiler_target ? (char *)files[i].source : NULL;
    }
    if (!files[i].source) {
      *systemHeader=files[i].kind;
      return NULL;
    }
    if (files[i].kind==VECTOR_UNIT || files[i].kind==KMAIN_UNIT || files[i].kind==COMPILE_UNIT || files[i].kind==COMPILE_COC ||
        files[i].kind==MODULE_UNIT || files[i].kind==MESSAGE_UNIT || files[i].kind==JOB_UNIT) {
      *systemHeader=files[i].kind;
      surveyKinds|=1;
    } else if (files[i].kind==ACCOUNT_KEYS || files[i].kind==KEYBOARD_UNIT ||
               files[i].kind==MOUSE_UNIT || files[i].kind==KCFG_UNIT) {
      *systemHeader=files[i].kind;
      surveyKinds|=1;
    } else if (files[i].kind==WIN_KEYS) {
      *systemHeader=WIN_KEYS;
      surveyKinds|=2;
    } else if (files[i].kind==CTRLS_A || files[i].kind==WALL_UNIT ||
               files[i].kind==AC_UNIT || files[i].kind==DISPLAY_UNIT) {
      // Only verified files can own persistent callbacks or call the
      // private completion and display services.
      *systemHeader=files[i].kind;
      surveyKinds|=files[i].kind==CTRLS_A ? 2 : 8;
    } else surveyKinds|=files[i].kind;
    return (char *)files[i].source;
  }
  return NULL;
}
// A detached file can use the source loader's earlier definitions.
// Nested includes in the actual loader retain their own dependency order.
typedef struct {
  const char *path,*compressed,*original;
  int size;
  const char *loader,*prefix,*suffix;
} UnitSource;
static const UnitSource *unitSource(char *path,char *data,int size) {
  static const UnitSource files[] = {
#include "graphicsdeps.inc"
  };
  if (!match(path,"T:/Adam/Gr/") && !match(path,"T:/Apps/")) return NULL;
  for (int i=0;i<ITEMS(files);i++) {
    const UnitSource *f=files+i;
    if (size!=f->size || (!equal(path,f->path) && !equal(path,f->compressed)))
      continue;
    for (int j=0;j<size;j++) if (data[j]!=f->original[j]) return NULL;
    return f;
  }
  return NULL;
}
enum { UNIT_DEPS = -1 };
static int pushDependencies(CCmpCtrl *cc,const UnitSource *leaf,const char *text) {
  int n=StrLen(text)+1;
  if (n>sizeof sourceText-J.sourceEnd) {
    message("Included source limit exceeded");
    return 0;
  }
  char *p=sourceText+J.sourceEnd;
  memcpy(p,text,n);
  J.sourceEnd+=n;
  LexIncludeStr(cc,(char *)leaf->loader,p);
  cc->lex_include_stk->system_header=UNIT_DEPS;
  surveyKinds|=match((char *)leaf->path,"T:/Apps/") ? 4 : 8;
  return 1;
}
static int includeFile(CCmpCtrl *cc, char *base) {
  CLexFile *parent = cc->lex_include_stk;
  if (parent->depth >= 15) {
    message("Include depth limit");
    return 0;
  }
  char name[512], ext[512], path[512];
  cc->str_buf = (U8 *)name;
  cc->str_cap = sizeof name;
  if (Lex(cc) != LX_TK_STR || StrLen(name) + 1 != cc->cur_str_len || StrLen(name) > 490) {
    message("Expected quoted include name");
    return 0;
  }
  // A #exe block has its own lexer root but is still part of a file.
  // Only the top-level terminal include has to end the command.
  if (parent->depth < 0 && !*parent->full_name && (Lex(cc) != ';' || Lex(cc) != LX_TK_EOF)) {
    message("Expected semicolon after include");
    return 0;
  }
  ExtDft(ext, name, "HC.Z");
  if (!lexicalPath(base, ext, path, 0)) {
    message("Invalid include path");
    return 0;
  }
  for (CLexFile *f = parent; f; f = f->next)
    if (equal(path, f->full_name)) {
      message("Circular include");
      return 0;
    }
  char resolved[512];
  char *data = (char *)accessRecord(path, NULL, 0, 0, 0, 0, resolved);
  if (!data) {
    printColor(4, "Include not found ");
    printColor(4, path);
    RawPutChar(10);
    printColor(4, "Current directory ");
    printColor(4, *base ? base : Fs->dir);
    RawPutChar(10);
    return 0;
  }
  if (parent->depth < 0) {
    const char *file = path;
    for (const char *p = path; *p; p++)
      if (*p == '/')
        file = p + 1;
    int n = StrLen(file);
    if (n >= 2 && equal(file + n - 2, ".Z"))
      n -= 2;
    if (n > 62)
      n = 62;
    memcpy(J.displayFile, file, n);
    J.displayFile[n] = 0;
  }
  const UnitSource *leaf=NULL;
  if (parent->system_header==UNIT_DEPS) {
    // Never run an edited sibling as an implicit prerequisite. An
    // explicit #include remains free to compile it as ordinary HolyC.
    if (!unitSource(resolved,data,readSize)) {
      message(match(resolved,"T:/Apps/") ?
        "Edited application dependency requires an explicit include" :
        "Edited graphics dependency requires an explicit include");
      return 0;
    }
  } else if (!J.nt && !J.tokenBase && !J.loadedFrom && !aotActive && !jitDepth && parent->depth<=0) {
    // ExeFile procedures already share their loader's classes and globals.
    leaf=unitSource(resolved,data,readSize);
  }
  // Build detached prerequisites and target together against the
  // same local variables. Application Load.HC keeps its linked scopes.
  char *actions = parent->system_header==UNIT_DEPS ? NULL :
    prelinkedUnit(parent->depth >= 0 ? parent->full_name : "", resolved, data, readSize);
  int systemHeader=0;
  char *critical = actions ? NULL : criticalSource(resolved,data,readSize,&systemHeader);
  if (actions)surveyKinds|=1;
  char *original=data;
  if (actions) data=actions;
  else if (critical) data=critical;
  int len = StrLen(data) + 1;
  if (len > SOURCE_UNIT_LIMIT || len > sizeof sourceText - J.sourceEnd) {
    message("Included source limit exceeded");
    return 0;
  }
  char *source = sourceText + J.sourceEnd;
  // A mounted adaptation can change the source length while retaining
  // the original DolDoc attachment IDs. Only the wallpaper binds its
  // image through the persistent page callback instead.
  if (!actions && systemHeader!=WALL_UNIT && (critical ? StrLen(original)+1 : len)<readSize) {
    if (!loadBinary(original, readSize, source)) {
      message("Unsupported binary document data");
      return 0;
    }
    J.hasAttachment = 1;
  }
  // V5.03 KeepAway.HC:449-450. && binds before ||. When last_owner
  // is the first team member, the second comparison dereferences NULL.
  // Guard only that comparison. All defined cases retain their result.
  // Match the complete ISO file including the 23 binary sprites. Leave
  // the drive, all edited sources, and ordinary NULL checks untouched.
  enum { compareAt = 9206, birdAt = 20505 };
  static const char fireBefore[]="case CH_SPACE:\n\t    Spawn(&FireTask,NULL,\"Fire\",,Fs);\n\t    break;";
  static const char fireAfter[]="case CH_SPACE:\nTaskWait(Spawn(&FireTask,NULL,\"Fire\",,Fs));\nbreak;";
  _Static_assert(sizeof fireAfter==sizeof fireBefore,"BigGuns source offsets");
  static const char birdRead[] = "elevations[tmpb->p.y/MAP_SCALE][tmpb->p.x/MAP_SCALE]";
  static const char edgeRead[] =
      "elevations[ClampI64(tmpb->p.y/MAP_SCALE,0,MAP_HEIGHT-1)]"
      "[ClampI64(tmpb->p.x/MAP_SCALE,0,MAP_WIDTH-1)]";
  static const char guard[] = "nearest_ball[o->team] && ";
  if (!actions && readSize == 107079 && len == 15021 &&
      (isoSourcePath(resolved, "T:/Apps/KeepAway/KeepAway.HC.Z") ||
       isoSourcePath(resolved, "T:/Apps/KeepAway/KeepAway.HC")) &&
      includeFingerprint(data, readSize) == 0xc0e35c3eb7317345ULL &&
      match(data + compareAt, "o->get_ball_dt<nearest_ball[o->team]->get_ball_dt)")) {
    if (len + sizeof guard - 1 > sizeof sourceText - J.sourceEnd) {
      message("Included source limit exceeded");
      return 0;
    }
    surveyKinds|=4;
    memcpy(source, data, compareAt);
    memcpy(source + compareAt, guard, sizeof guard - 1);
    memcpy(source + compareAt + sizeof guard - 1, data + compareAt, len - compareAt);
    len += sizeof guard - 1;
  } else if (!actions && readSize == 6276 && len == 6075 &&
             (isoSourcePath(resolved, "T:/Demo/Games/BigGuns.HC.Z") ||
              isoSourcePath(resolved, "T:/Demo/Games/BigGuns.HC")) &&
             includeFingerprint(data, readSize) == 0x57eff0fed5a47695ULL &&
             match(data + 1497, "x=(dust_x[i]+w)%MAP_WIDTH;") && match(data+5744,fireBefore)) {
    // V5.03 BigGuns.HC:72. Negative wind gives a negative signed
    // remainder, indexing before elevs in DrawIt. Wrap to MAP_WIDTH
    // (2048, a power of two) in the temporary compilation input only.
    // Keep ordinary signed %, array bounds checks, and the disk bytes.
    surveyKinds|=4;
    memcpy(source, data, len);
    terrainCall(source+1497, sizeof("x=(dust_x[i]+w)%MAP_WIDTH;")-1,
                "x=(dust_x[i]+w)&2047;");
    // BigGuns.HC:296. ScanKey may drain Fire and Exit or Restart in
    // the same turn. TaskWait starts the new worker through its first
    // Sleep, after QueIns, before CleanUp frees the parent's ODE.
    // The recoil and audio still run asynchronously.
    memcpy(source+5744,fireAfter,sizeof fireAfter-1);
    if (probeIncludes) {
      enum { first = 419, end = 1592, game = 4682, done = 6064 };
      includeRange(path,data,J.sourceEnd,first,readSize,PROBE_SOURCE);
      includeRange(path,data,J.sourceEnd+first,end-first,readSize,PROBE_ADAPTED);
      includeRange(path,data,J.sourceEnd+end,game-end,readSize,PROBE_SOURCE);
      includeRange(path,data,J.sourceEnd+game,done-game,readSize,PROBE_ADAPTED);
      includeRange(path,data,J.sourceEnd+done,len-done,readSize,PROBE_SOURCE);
    }
  } else if (!actions && readSize == 138205 && len == 24147 &&
             (isoSourcePath(resolved, "T:/Demo/Games/Talons.HC.Z") ||
              isoSourcePath(resolved, "T:/Demo/Games/Talons.HC")) &&
             includeFingerprint(data, readSize) == 0x12c568e53d508d7eULL &&
             match(data + birdAt, birdRead)) {
    // V5.03 Talons.HC:1037. Circling birds near the edge can fly
    // outside the 1024-by-1024 height map. Sample the nearest edge
    // cell for altitude only. Keep flight coordinates, valid samples,
    // attached sprites, edited files and global bounds checks intact.
    int extra = sizeof edgeRead - sizeof birdRead;
    if (len + extra > sizeof sourceText - J.sourceEnd) {
      message("Included source limit exceeded");
      return 0;
    }
    int next = birdAt + sizeof birdRead - 1;
    surveyKinds|=4;
    memcpy(source, data, birdAt);
    J.terrainTables=1;
#include "terraincalls.inc"
    memcpy(source + birdAt, edgeRead, sizeof edgeRead - 1);
    memcpy(source + next + extra, data + next, len - next);
    len += extra;
  } else if (!actions && readSize == 37983 && len == 36673 &&
             (isoSourcePath(resolved, "T:/Apps/X-Caliber/X-Caliber.HC.Z") ||
              isoSourcePath(resolved, "T:/Apps/X-Caliber/X-Caliber.HC")) &&
             includeFingerprint(data, readSize) == 0xbe41ed8815e60adbULL &&
             match(data + 18560, "U0 MyDerivative(") &&
             match(data + 18789, "tmpm=ode->next_mass;") &&
             match(data + 19423, "tmpm1=ode->next_mass;") &&
             match(data + 20138, "tmpm1=tmpm1->next;") &&
             match(data + 20171, "    tmpm=tmpm->next;") &&
             match(data + 23233, "U0 CheckDamage()") &&
             match(data + 23681, "tmpm1=ode->next_mass;") &&
             match(data + 23740, "if (tmpm1->type==MT_HUMAN_SHIP)") &&
             match(data + 23892, "tmpm1=tmpm1->next;") &&
             match(data + 25429, "ShipDel(tmpsp);") &&
             match(data + 25879, "ShipDel(tmpsp);") &&
             match(data + 26244, "if (!tmpsp->exploding)") &&
             match(data + 26616, "Shot *ShotNew(") &&
             match(data + 27006, "  QueIns(tmps,shot_head.last);\n}")) {
    // V5.03 X-Caliber.HC:1013/1032. ShipDel unlinks and frees the
    // exploding ship. The temperature test at 1051 used to dereference
    // its freed address before continuing to the saved next ship.
    // ShotNew also needs its explicit pointer return (1085 and 1119).
    // Only patch the in-memory compilation of the exact ISO file.
    enum { first = 18560, end = 27038 };
    static const struct { int at; const char *code; } insert[] = {
      // MyDerivative ignores ions on both sides of every force pair.
      // ODEState2Internal reserves six state variables per mass. Preserve
      // queue order for every contributing pair without repeatedly
      // scanning the 500 inert ions emitted by each solar flare.
      {18787, "I64 j,k,n=0;MyMass **active=MAlloc(ode->n_internal/6*sizeof(I64));"
              // Bit 16 opts this ODE into the port's bounded catch-up
              // only after it invokes this exact verified callback.
              "ode->flags|=0x10000;if(!active)return;tmpm=ode->next_mass;while(tmpm!=&ode->next_mass){"
              "if(tmpm->type!=MT_ION)active[n++]=tmpm;tmpm=tmpm->next;}"},
      {25429+sizeof("ShipDel(tmpsp);")-1, "tmpsp=NULL;"},
      {25879+sizeof("ShipDel(tmpsp);")-1, "tmpsp=NULL;"},
      {26244+sizeof("if (")-1, "tmpsp && "},
      {end-2, "return tmps;"}
    };
    int extra=0,prev=0;
    for(int i=0;i<ITEMS(insert);i++) extra+=StrLen(insert[i].code);
    if (len + extra > sizeof sourceText - J.sourceEnd) {
      message("Included source limit exceeded");
      return 0;
    }
    surveyKinds|=4;
    char *dst=source;
    for(int i=0;i<ITEMS(insert);i++) {
      int at=insert[i].at,n=StrLen(insert[i].code);
      memcpy(dst,data+prev,at-prev);
      dst+=at-prev;
      memcpy(dst,insert[i].code,n);
      dst+=n;
      prev=at;
    }
    memcpy(dst,data+prev,len-prev);
    int shift=StrLen(insert[0].code);
    terrainCall(source+shift+18787,18844-18787,"for(j=0;j<n;j++){tmpm=active[j];");
    terrainCall(source+shift+19417,19485-19417,"for(k=0;k<n;k++){tmpm1=active[k];");
    terrainCall(source+shift+20138,20156-20138,"");
    terrainCall(source+shift+20171,20197-20171,"}Free(active);");
    // Every ion in a solar flare (500 particles per flare) used to
    // rescan *every other ion* for MT_HUMAN_SHIP, exhausting the loop
    // budget when three flares overlap. Only ShipNew assigns that tag
    // and only the human ship has it. facing_sun implies human != NULL.
    // Visit those same masses in order, including detached sections.
    terrainCall(source+shift+23681,23740-23681,
                "for(i=0;i<human->masses;i++){tmpm1=&human->p[i];");
    terrainCall(source+shift+23892,sizeof("tmpm1=tmpm1->next;")-1,"");
    // Do not count the adapted routines as unmodified bodies.
    if (probeIncludes) {
      includeRange(path, data, J.sourceEnd, first, readSize,PROBE_SOURCE);
      includeRange(path, data, J.sourceEnd + first, end + extra - first, readSize,PROBE_ADAPTED);
      includeRange(path, data, J.sourceEnd + end + extra, len - end, readSize,PROBE_SOURCE);
    }
    len += extra;
  } else {
    // Keep unmodified ranges in both passes. compactLeaf uses them to
    // reclaim space for the rest of the project. traceProcedure instruments
    // only the requested kind, so edited and original counts stay separate.
    if(probeIncludes && !actions && !critical)
      includeRange(path,data,J.sourceEnd,len,readSize,PROBE_SOURCE);
    // Only the verified V5.03 input can select this replacement. Use
    // the original bytes for the file fingerprint, and the generated
    // extent for the program-counter range. Never trace a prelinked stub.
    if(probeIncludes==PROBE_ADAPTED && !jitDepth && critical)
      includeRange(resolved,original,J.sourceEnd,len,readSize,PROBE_ADAPTED);
    memcpy(source, data, len);
  }
  if (!jitDepth && !actions && errorSourceCount < ITEMS(errorSources)) {
    int i = errorSourceCount++;
    errorSources[i].first = J.sourceEnd;
    errorSources[i].end = J.sourceEnd + len;
    StrCpy(errorSources[i].name, resolved);
  }
  J.sourceEnd += len;
  if (leaf && leaf->suffix) {
    // An explicit include sequence or local definitions own the rest
    // of the translation unit. Resolve the cycle only for a lone unit.
    int detached=1;
    if (parent->depth>=0)
      for (char *s=cc->ptr;*s;s++)
        if (*s=='{' || (*s=='#' && match(s,"#include"))) { detached=0; break; }
    if (detached && !pushDependencies(cc,leaf,leaf->suffix)) return 0;
  }
  LexIncludeStr(cc, path, source);
  cc->lex_include_stk->system_header=systemHeader;
  // Only the fingerprinted, adapted Win.HC contains trusted calls to
  // the task-ring boundary. Macro expansions get their own file frame.
  cc->lex_include_stk->window_source=critical &&
    (isoSourcePath(resolved,"T:/Adam/Win.HC") || isoSourcePath(resolved,"T:/Adam/Win.HC.Z"));
  if (leaf && leaf->prefix && *leaf->prefix && !pushDependencies(cc,leaf,leaf->prefix))
    return 0;
  return 1;
}

// The parser owns every token spelling, number and string after Lex.
// Reclaim lines without tokens in a completed large leaf before opening
// its siblings. Keep physical line breaks, every line containing a token,
// and the full file size/hash in the optional source probe. Never turn a
// large unit into a candidate for persistent public source definitions.
static void compactLeaf(CLexFile *file) {
  if (jitDepth || aotActive || J.hasAttachment || !file->next || !file->next->next ||
      J.source!=sourceText || !errorSourceCount) return;
  int n=errorSourceCount-1;
  int start=errorSources[n].first,end=errorSources[n].end;
  if (file->buf!=sourceText+start || end!=J.sourceEnd ||
      end-start<=sizeof env->definitions) return;
  // Only ordinary ordered leaf tokens can be remapped in one pass.
  int first=J.nt;
  while (first && J.t[first-1].start>=start) first--;
  for (int i=first;i<J.nt;i++)
    if (J.t[i].start>=end || (i>first && J.t[i].start<J.t[i-1].start)) return;
  int slot=probeCount-1;
  if (probeIncludes && (slot<0 || includeRanges[slot].start!=start ||
      includeRanges[slot].end!=end)) return;
  int read=start,write=start,next=first;
  while (read<end-1) {
    int line=read;
    while (read<end-1 && sourceText[read]!='\n') read++;
    if ((next<J.nt && J.t[next].start<read) ||
        end-start-(read-write)<sizeof env->definitions) {
      while (next<J.nt && J.t[next].start<read)
        J.t[next++].start-=line-write;
      while (line<read) sourceText[write++]=sourceText[line++];
    }
    if (read<end-1) sourceText[write++]=sourceText[read++];
  }
  sourceText[write++]=0;
  errorSources[n].end=J.sourceEnd=write;
  if (probeIncludes) includeRanges[slot].end=write;
}

static LexDefineArena displayMacros[COMPILER_LEVELS];
static int streamReady;
static const LexDefine streamDefines[]={
#include "sysexe.inc"
};
static void copyLexDefs(LexDefineArena *dest, CCmpCtrl *cc) {
  if(!cc->def_count)return;
  memcpy(dest->text,cc->arena.text,cc->def_size);
  memcpy(dest->defs,cc->arena.defs,cc->def_count*sizeof *dest->defs);
  memcpy(dest->bucket,cc->arena.bucket,sizeof dest->bucket);
}
// Form actions and nested compiler users see names inside quoted source.
// Look them up in the same arena instead of copying a second name list.
static int numericLiteral(char *data,I64 *value);
static int sourceAction(char *name,I64 *value) {
  LexDefine d;
  return lexLocal(displayMacros+jitDepth,J.numDefines,name,&d) &&
         *d.data>='0' && *d.data<='9' && numericLiteral(d.data,value)==LX_TK_I64;
}
// A nested #exe runs against a slice of its parent's file. Retain
// that slice's initial line, including for a stream inside a stream.
static int streamLine[COMPILER_LEVELS];
static int fileLine(CLexFile *f, char *at) {
  while (f->macro_origin && f->next) {
    at=f->macro_origin;
    f=f->next;
  }
  int line=!f->next && streamLine[jitDepth] ? streamLine[jitDepth] : 1;
  for (char *s=f->buf; s<at && *s; s++) if (*s=='\n') line++;
  return line;
}
static int streamBlock(CCmpCtrl *cc,char *base);
static void lowerPrefix(int count);
// Public libraries may be needed by retainPublicUnits at commit.
// Other closed leaves can be released once the entire token prefix
// has been lowered. In particular, small private leaves need not fill
// the text arena when MakeAdam has already compiled their procedures.
static int publicCandidate(char *file);
static int keepClosedSource(char *text,int size) {
  return size+1<=sizeof env->definitions && publicCandidate(text);
}
static void retireClosedSources(CCmpCtrl *cc,int *boundary) {
  if (jitDepth || aotActive || J.hasAttachment || J.source!=sourceText ||
      !J.included || !J.tokenBase || !J.nt || *boundary!=J.nt ||
      J.sourceEnd<3*SOURCE_TREE_LIMIT/8 || J.suspend || J.afterDefines)
    return;
  CLexFile *parent=cc->lex_include_stk;
  if (!parent || !parent->next || parent->macro_origin ||
      (U32)(parent->buf-sourceText)>=J.sourceEnd) return;
  int keep=parent->buf-sourceText+StrLen(parent->buf)+1;
  if (keep>=J.sourceEnd) return;
  for (CLexFile *f=parent;f;f=f->next)
    if (f->macro_origin || (U32)(f->buf-sourceText)>=keep ||
        (U32)(f->buf_ptr-sourceText)>=keep) return;
  // Separate pending public definitions from the source line buffer.
  // The terminal must see them in inclusion order, and only after the
  // entire command has succeeded. An open ancestor has already been
  // read in full. Remember how much of it we have inspected.
  int scan=J.scannedSource ? J.scannedSource : StrLen(sourceText)+1;
  int next=J.pendingBytes;
  while (scan<J.sourceEnd) {
    int size=StrLen(sourceText+scan)+1;
    if (keepClosedSource(sourceText+scan,size)) {
      if (size>sizeof J.pendingPublic-next) break;
      memcpy(J.pendingPublic+next,sourceText+scan,size);
      next+=size;
    }
    scan+=size;
  }
  lowerPrefix(*boundary);
  if (J.err) return;
  *boundary=0;
  J.pendingBytes=next;
  J.scannedSource=scan<keep ? scan : keep;
  // If the pending area filled up, keep any additional candidates in
  // the active source area. This preserves the usual capacity error.
  int write=keep;
  for(int i=scan<keep ? keep : scan;i<J.sourceEnd;) {
    int size=StrLen(sourceText+i)+1;
    if(keepClosedSource(sourceText+i,size))
      for(int j=0;j<size;j++)sourceText[write++]=sourceText[i+j];
    i+=size;
  }
  // Diagnostic locations and optional fingerprints for lowered procedures
  // were consumed at emit time. A new sibling can reuse those offsets.
  while(errorSourceCount && errorSources[errorSourceCount-1].first>=keep)
    errorSourceCount--;
  if(probeIncludes)
    while(probeCount && includeRanges[probeCount-1].start>=keep)probeCount--;
  J.sourceEnd=write;
}
static int gridDimension(const char *name);
static void tokens(char *src) {
  CCmpCtrl cc;
  char base[512] = {0};
  int braces = 0, declaring = 0, localLayouts = 0, parens = 0, brackets = 0;
  // Pressure may only drain a completed top-level include. Never split
  // one long function, an open initializer or a file containing a lone
  // oversized token stream. Keep the ordinary small-source path unchanged.
  int boundary = 0, beforeDefines = -1;
  I64 unused,header,option;
  U64 importBit=findConstant("OPTf_EXTERNS_TO_IMPORTS",&option) &&
                (U64)option<64 ? 1ULL<<option : 0;
  if(findConstant("OPTf_WARN_UNUSED_VAR",&unused) && findConstant("OPTf_WARN_HEADER_MISMATCH",&header))
    J.streamOptions=(1ULL<<unused)|(1ULL<<header);
  CmpCtrlNew(&cc, src, LX_DIRECTIVES | (aotActive ? LX_AOT : 0));
  if(inheritedDefs[jitDepth]){
    CCmpCtrl *parent=inheritedDefs[jitDepth];
    cc.def_size=parent->def_size;
    cc.def_count=parent->def_count;
    copyLexDefs(&cc.arena,parent);
    if (jitDepth) {
      CLexFile *f=parent->lex_include_stk;
      while (f->macro_origin && f->next) f=f->next;
      StrCpy(cc.lex_include_stk->full_name,f->full_name);
      J.streamOptions=jitFrames[jitDepth-1].streamOptions;
    }
  }
  if (!jitDepth)
    errorSourceCount = 0;
  if(probeIncludes && !jitDepth)probeCount=0;
  J.source = src;
  J.sourceEnd = StrLen(src) + 1;
  while (!J.err) {
    int cut = beforeDefines<0 ? boundary : beforeDefines;
    if (J.nt >= TOKEN_LIMIT && cut && !aotActive && !jitDepth && J.included) {
      lowerPrefix(cut);
      if (J.err) break;
      if (beforeDefines>=0) beforeDefines=0;
      boundary = 0;
    }
    cc.str_buf = (U8 *)(J.str + J.sl);
    cc.str_cap = sizeof J.str - J.sl;
    // A class in this stream is not visible to LexExpression yet.
    // Keep all other assertions, including those inside functions,
    // on the live V5.03 expression path.
    if (declaring || (!braces && localLayouts)) cc.flags |= LX_SOURCE_LAYOUT;
    else cc.flags &= ~LX_SOURCE_LAYOUT;
    int k = Lex(&cc);
    Token *t = &J.t[J.nt];
    *t=(Token){.s="", .start=cc.start-src};
    int limit=beforeDefines==0 && J.included && !jitDepth && !aotActive
             ? TOKEN_SLOTS-16 : TOKEN_LIMIT;
    if (k == LX_ERROR || J.nt >= limit) {
      J.err = J.nt + 1;
      break;
    }
    if (streamReady && !aotActive && k == LX_TK_IDENT && cc.ident[0]=='_') {
      int expanded=0;
      for(int i=0;i<ITEMS(streamDefines);i++) {
        const LexDefine *def=streamDefines+i;
        if(!equal(cc.ident,def->name))continue;
        if(cc.lex_include_stk->depth>=14){
          J.err=J.nt+1;
          break;
        }
        LexIncludeStr(&cc,(char*)def->name,def->data);
        cc.lex_include_stk->macro_origin=cc.start;
        expanded=1;
        break;
      }
      if(expanded || J.err)continue;
    }
    if (!braces && k == LX_TK_IDENT &&
        (equal(cc.ident,"class") || equal(cc.ident,"union")))
      declaring=1;
    if (!braces && k == ';') declaring=0;
    if (k == '(') parens++;
    if (k == ')' && parens) parens--;
    if (k == '[') brackets++;
    if (k == ']' && brackets) brackets--;
    if (k == '{')
      braces++;
    if (k == '}' && braces && !--braces && declaring) {
      localLayouts=1;
      declaring=0;
    }
    if (k == LX_TK_IDENT && J.nt && t[-1].k == '#' && equal(cc.ident,"exe")) {
      // Never run code in the offline link pass or validation-only survey.
      if (!streamReady || aotActive || !streamBlock(&cc,base)) {
        J.err=J.nt;
        break;
      }
      --J.nt;
      J.definitionsOnly=0;
      continue;
    }
    // A deferred definition may be consumed in a later sibling file.
    // The staged compiler needs both the writer's and the caller's token
    // spans until it has run the actual initializer. Retire only complete
    // includes preceding the writer. The screen dimensions are live reads.
    if (beforeDefines<0 && J.included && !jitDepth && !aotActive && k==',' &&
        J.nt>=3 && t[-3].k==TK_NAME && t[-2].k=='(' && t[-1].k==TK_STR &&
        (equal(t[-3].s,"DefinePrint") || equal(t[-3].s,"DefineLoad")) &&
        !gridDimension(J.str+t[-1].v))
      beforeDefines=boundary;
    if (J.included && !braces && k == ';')
      lexicalCd(base);
    if (J.included && k == LX_TK_IDENT && J.nt > 0 && t[-1].k == '#' &&
        equal(cc.ident, "include")) {
      --J.nt;
      // A terminal command such as Cd;#include "Once"; has a single
      // statement terminator before the directive.
      if (!braces && cc.lex_include_stk->depth<0) lexicalCd(base);
      if (!includeFile(&cc, base)) {
        J.err = J.nt + 1;
        break;
      }
      continue;
    }
    if (!k && cc.lex_include_stk->next) {
      compactLeaf(cc.lex_include_stk);
      if (!braces && !parens && !brackets && J.nt && cc.lex_include_stk->depth > 0 &&
          !cc.lex_include_stk->macro_origin &&
          (t[-1].k == ';' || t[-1].k == '}'))
        boundary = J.nt;
      CLexFile *f = LexFilePop(&cc);
      cc.ptr = f->buf_ptr;
      cc.flags &= ~(CCF_USE_LAST_U16 | CCF_LAST_WAS_DOT);
      if ((cc.last = f->last))
        cc.flags |= CCF_USE_LAST_U16;
      if (beforeDefines<0) retireClosedSources(&cc,&boundary);
      continue;
    }
    if (aotActive && k==LX_TK_IDENT && equal(cc.ident,"__CMD_LINE__")) {
      t->k=TK_I64;
      t->v=0;
      J.nt++;
      continue;
    }
    int buildStamp=aotActive && k==LX_TK_IDENT &&
        (equal(cc.ident,"__DATE__") || equal(cc.ident,"__TIME__"));
    if (buildStamp || (k == LX_TK_IDENT && (equal(cc.ident, "__DIR__") || equal(cc.ident, "__FILE__") ||
                             equal(cc.ident, "__LINE__")))) {
      // Resolve these in the file containing this token, including when
      // the token was produced by a textual macro expansion.
      CLexFile *f = cc.lex_include_stk;
      while (f->macro_origin && f->next)
        f = f->next;
      if (equal(cc.ident, "__LINE__")) {
        t->k = TK_I64;
        t->v = fileLine(cc.lex_include_stk,cc.start);
        J.nt++;
        continue;
      }
      char path[516];
      if (buildStamp)
        aotDateLiteral(path,equal(cc.ident,"__TIME__"));
      else if (f->full_name[0])
        StrCpy(path, f->full_name);
      else if (aotActive) {
        StrCpy(path, "T:/");
        StrCpy(path + 3, nativeDecls[aotSymbol].file);
      } else {
        StrCpy(path, Fs->dir);
        if (path[0] && path[StrLen(path) - 1] != '/')
          StrCpy(path + StrLen(path), "/");
        StrCpy(path + StrLen(path), "CommandLine");
      }
      int len = StrLen(path);
      if (equal(cc.ident, "__DIR__")) {
        while (len > 3 && path[len - 1] != '/')
          len--;
        if (len > 3)
          len--;
        path[len] = 0;
      }
      if (J.sl + len + 1 > sizeof J.str) {
        J.err = J.nt + 1;
        break;
      }
      t->v = J.sl;
      t->k = TK_STR;
      t->literalLen = len + 1;
      memcpy(J.str + J.sl, path, len + 1);
      J.sl += len + 1;
      J.nt++;
      continue;
    }
    t->k = compilerToken(k);
    // Capture the option at the directive, before a subsequent #exe
    // restores the caller's mode.
    // StartOS loads the public headers after the kernel and compiler
    // have been linked. Resolve those declarations as guest imports.
    // Do not alter the option seen by the parent or a later source file.
    if (!braces && k==LX_TK_IDENT &&
        (equal(cc.ident,"extern")||equal(cc.ident,"_intern")||equal(cc.ident,"_extern"))) {
      // Preserve the authenticated header provenance even when the
      // caller already set OPTf_EXTERNS_TO_IMPORTS explicitly.
      if (cc.lex_include_stk && cc.lex_include_stk->system_header==16)
        t->v=cc.lex_include_stk->system_header;
      if (J.streamOptions&importBit) t->literalLen=-2;
      else if (cc.lex_include_stk && cc.lex_include_stk->system_header==16) {
        surveyKinds|=cc.lex_include_stk->system_header;
        t->literalLen=-2;
      }
    }
    // Character constants share integer expression semantics. Preserve
    // their distinct statement syntax without changing the operator table.
    if (k == LX_TK_CHAR_CONST)
      t->literalLen = -1;
    // A named flag expanded into an integer is not a typed line number.
    // Keep its origin across source window relocation.
    if (k == LX_TK_I64 && cc.lex_include_stk->macro_origin)
      t->literalLen=1;
    if (k == LX_TK_ELLIPSIS)
      t->v = 3;
    if (!k)
      break;
    if (k == LX_TK_IDENT) {
      t->s = tokenName(cc.ident);
      // Only exact ISO bytes have a nonzero owner. Expanded macros
      // have separate lexer frames and never inherit this provenance.
      if (cc.lex_include_stk && cc.lex_include_stk->system_header>=DOC_INSTALLER)
        for (int k=0;k<ITEMS(startupHooks);k++)
          if (equal(t->s,startupHooks[k].name)) t->literalLen=-cc.lex_include_stk->system_header;
      if (cc.lex_include_stk && cc.lex_include_stk->system_header==COMPILE_UNIT &&
          (equal(cc.ident,"PortParseStmt") || equal(cc.ident,"PortWasmJoin") ||
           equal(cc.ident,"PortProject") || equal(cc.ident,"CmpCtrlNew") ||
           equal(cc.ident,"CmpCtrlDel") || equal(cc.ident,"Lex") ||
           equal(cc.ident,"PrsStmt") || equal(cc.ident,"CmpLoadDefines")))
        t->literalLen=-COMPILE_UNIT;
      if (cc.lex_include_stk && cc.lex_include_stk->system_header==COMPILE_COC &&
          equal(cc.ident,"PortEmitIC"))
        t->literalLen=-COMPILE_COC;
      // A macro expansion, application or edited file cannot inherit
      // the module loader's internal Wasm binding services.
      if (cc.lex_include_stk && cc.lex_include_stk->system_header==MODULE_UNIT &&
          (equal(cc.ident,"PortBodySize") || equal(cc.ident,"PortProject") ||
           equal(cc.ident,"PortBootExport")))
        t->literalLen=-MODULE_UNIT;
      if (cc.lex_include_stk && cc.lex_include_stk->system_header==MESSAGE_UNIT &&
          (equal(cc.ident,"PortLine") || equal(cc.ident,"GetKey") || equal(cc.ident,"GetMsg")))
        t->literalLen=-MESSAGE_UNIT;
      if (cc.lex_include_stk && cc.lex_include_stk->system_header==KMAIN_UNIT &&
          equal(cc.ident,"PortBoot")) t->literalLen=-KMAIN_UNIT;
      if (cc.lex_include_stk && cc.lex_include_stk->system_header==KCFG_UNIT &&
          equal(cc.ident,"PortStream")) t->literalLen=-KCFG_UNIT;
      if (cc.lex_include_stk && cc.lex_include_stk->system_header==KEYBOARD_UNIT &&
          (equal(cc.ident,"PortInput") || equal(cc.ident,"PortKeyHook") || equal(cc.ident,"PortKeyChar")))
        t->literalLen=-KEYBOARD_UNIT;
      if (cc.lex_include_stk && cc.lex_include_stk->system_header==MOUSE_UNIT &&
          (equal(cc.ident,"PortInput") || equal(cc.ident,"PortScreen")))
        t->literalLen=-MOUSE_UNIT;
      if (cc.lex_include_stk && cc.lex_include_stk->system_header==DISPLAY_UNIT &&
          (equal(cc.ident,"PortRawCell") || equal(cc.ident,"PortBoot")))
        t->literalLen=-DISPLAY_UNIT;
      if (cc.lex_include_stk && cc.lex_include_stk->system_header==VECTOR_UNIT &&
          equal(cc.ident,"PortVector")) t->literalLen=-VECTOR_UNIT;
      if (cc.lex_include_stk && cc.lex_include_stk->system_header==JOB_UNIT &&
          (equal(cc.ident,"PortJobWake") || equal(cc.ident,"PortJobCall") ||
           equal(cc.ident,"PortDispatch")))
        t->literalLen=-JOB_UNIT;
      if (cc.lex_include_stk && cc.lex_include_stk->system_header==AC_UNIT &&
          equal(cc.ident,"PortAC"))
        t->literalLen=-AC_UNIT;
      if (cc.lex_include_stk && cc.lex_include_stk->window_source &&
          (equal(cc.ident,"PortScreen") || equal(cc.ident,"PortWindowStack")))
        t->literalLen=-3;
    }
    else if (k == LX_TK_F64 || k == LX_TK_I64 || k == LX_TK_CHAR_CONST)
      t->v = cc.cur_i64;
    else if (k == LX_TK_INS_BIN) {
      CLexFile *owner = cc.lex_include_stk;
      while (owner->macro_origin && owner->next)
        owner = owner->next;
      t->v = graphicToken((char *)cc.start, owner->buf, base);
    } else if (k == LX_TK_STR) {
      if (J.nt && J.t[J.nt - 1].k == TK_STR) {
        // Adjacent strings share the final terminator, even across comments.
        for (int i = 0; i < cc.cur_str_len; i++)
          J.str[J.sl + i - 1] = J.str[J.sl + i];
        t[-1].literalLen += cc.cur_str_len - 1;
        J.sl += cc.cur_str_len - 1;
        continue;
      }
      t->v = J.sl;
      t->literalLen = cc.cur_str_len;
      J.sl += cc.cur_str_len;
    }
    J.nt++;
  }
  J.warnings += cc.warning_count;
  int defs = cc.def_count;
  if (defs && !aotActive && !J.err) {
    copyLexDefs(displayMacros+jitDepth,&cc);
    J.numDefines=defs;
  }
  CmpCtrlDel(&cc);
}
