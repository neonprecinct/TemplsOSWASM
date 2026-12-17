// Keep lexical routing side-effect free. An accepted statement is parsed
// once by PrsStmt with the live CCmpCtrl, including the expression tree.
static int pfPromptInternal(char *name) {
  int id=internalByName(name);
  if (id<0) return 0;
  // IC_FS and IC_GS yield pointers. The packed scalar path lacks record
  // field metadata even when an unrelated user class is in scope.
  if (guestInternalData[id].op==IC_FS || guestInternalData[id].op==IC_GS) return 0;
  if (guestInternalData[id].op>=0) return 1;
  static const char *simple[]={
    "Print","PutChars","MStrPrint","StrCmp","StrICmp","StrNCmp","StrNICmp",
    "StrOcc","StrFirstOcc","StrLastOcc","Str2I64","Str2F64","WildMatch",
    "Arg","Ceil","Exp","Floor","Ln","Log10","Log2","Pow","Pow10","Round",
    "Sign","Trunc","Clamp","Max","Min","Pow10I64"
  };
  for (int i=0;i<ITEMS(simple);i++) if (equal(name,simple[i])) return 1;
  return 0;
}
static int pfExprHead(int k) {
  return k==LX_TK_I64 || k==LX_TK_F64 || k=='(' || k=='-' || k=='~' ||
         k=='!' || k==LX_TK_PLUS_PLUS || k==LX_TK_MINUS_MINUS;
}
static int pfFlow(char *s) {
  return equal(s,"if") || equal(s,"while") || equal(s,"do") ||
         equal(s,"for") || equal(s,"switch");
}
// A compound command can refer to earlier packed variables and functions.
// Do not select a partially recognized body: a later syntax failure must
// never cause already executed arguments to run again.
static int pfControl(CCmpCtrl *scan) {
  int braces=0,parens=0,brackets=0,last=0;
  for (int i=0;i<1024;i++) {
    int k=Lex(scan);
    if (!k) return !braces && !parens && !brackets && (last==';' || last=='}');
    if (k==LX_ERROR || k=='#' || k==LX_TK_INS_BIN) return 0;
    if ((last==LX_TK_PLUS_PLUS || last==LX_TK_MINUS_MINUS) && (k=='*' || k=='(')) return 0;
    if (k=='{') braces++;
    if (k=='}' && --braces<0) return 0;
    if (k=='(') parens++;
    if (k==')' && --parens<0) return 0;
    if (k=='[') brackets++;
    if (k==']' && --brackets<0) return 0;
    if (k==LX_TK_IDENT && last!='.' && last!=LX_TK_DEREFERENCE) {
      char *s=scan->ident;
      I64 val;
      if (!pfFlow(s) && !equal(s,"else") && !equal(s,"break") &&
          !equal(s,"case") && !equal(s,"default") && !equal(s,"start") &&
          !equal(s,"end") && !pfVariable(s) && !pfNamed(s) && !pfPromptInternal(s) &&
          !findConstant(s,&val) && !realConstant(s,&val) && !numericDefinition(s,&val)) return 0;
    }
    last=k;
  }
  return 0;
}
