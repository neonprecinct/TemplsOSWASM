// A standalone data table can also arrive via #include. Decide only
// the route here. PrsAsmBlk parses the operands, validates the labels
// and rejects unknown directives before publishing the one export.
static int packedTableInclude(CCmpCtrl *scan,char *source) {
  static U8 text[8192];
  CmpCtrlNew(scan,source,0);
  scan->str_buf=text;
  scan->str_cap=sizeof text;
  if (Lex(scan)!=LX_TK_IDENT || !equal(scan->ident,"asm") ||
      Lex(scan)!='{' || Lex(scan)!=LX_TK_IDENT ||
      StrLen(scan->ident)>=48 || Lex(scan)!=LX_TK_DBL_COLON)return 0;
  int items=0,k;
  while ((k=Lex(scan))!='}') {
    if (k==';')continue;
    if (k!=LX_TK_IDENT)return 0;
    char *name=(char *)scan->ident;
    if (!equal(name,"WASM") && !equal(name,"DU8") && !equal(name,"DU16") && !equal(name,"DU32") &&
        !equal(name,"DU64") && !equal(name,"IMPORT") && !equal(name,"BINFILE")) {
      if (Lex(scan)!=':')return 0;
      continue;
    }
    items++;
    while ((k=Lex(scan))!=';')
      if (!k || k==LX_ERROR || k=='#' || k=='{' || k=='}')return 0;
  }
  return items && !pfCommandEnd(scan);
}

// Use the V5.03 command loop when the complete included unit can be
// recognized without executing directives. Never retry after dispatch.
static int packedProgramInclude(char *input) {
  memoryFault=0;
  static CCmpCtrl scan;
  char name[512], ext[512], path[512], resolved[512];
  CmpCtrlNew(&scan,input,0);
  scan.str_buf=(U8 *)name;
  scan.str_cap=sizeof name;
  if (Lex(&scan)!='#' || Lex(&scan)!=LX_TK_IDENT || !equal(scan.ident,"include") ||
      Lex(&scan)!=LX_TK_STR || StrLen(name)>490 || scan.cur_str_len!=StrLen(name)+1 ||
      Lex(&scan)!=';' || Lex(&scan)) return 0;
  ExtDft(ext,name,"HC.Z");
  if (!lexicalPath("",ext,path,0)) return 0;
  char *data=(char *)accessRecord(path,NULL,0,0,0,0,resolved);
  if (!data || readSize>=65535 || StrLen(data)+1<readSize) return 0;
  if (!packedSource(data,PF_SCRIPT,NULL,NULL) && !packedTableInclude(&scan,data)) return 0;
  // ExePutS2 consumes the original include directive verbatim. Retain the
  // normal command startup, graphics state, timer and diagnostic handling.
  U8 *src=StrNew((U8 *)input,Fs);
  if (!src) return 0;
  I64 arg=(U32)src;
  U8 *command=MStrPrint((U8 *)"ExePutS2(%d);",1,&arg);
  if (!command) { Free(src); return 0; }
  executeSource((char *)command,1);
  Free(command);
  Free(src);
  return 1;
}
