// Used by the build-time instantiation only. link.cjs removes these exports
// from the final module after extracting and relocating the function bodies.
// The AOT image shares the release timestamp used by NewFiles and
// sys_compile_time. Interactive #exe macros still evaluate Now.
static void aotDateLiteral(char *dst,int time) {
  CDateStruct stamp;
  Date2Struct(&stamp,(CDate){.raw=GUEST_BUILD_CDATE});
  StrCpy(dst,time ? "00:00:00" : "00/00/00");
  digits(dst,time ? stamp.hour : stamp.mon,2,10);
  digits(dst+3,time ? stamp.min : stamp.day_of_mon,2,10);
  digits(dst+6,time ? stamp.sec : stamp.year%100,2,10);
}
API U32 aotInfo(int k) {
  switch (k) {
  case 0:
    return (U32)sourceText;
  case 1:
    return (U32)code;
  case 2:
    return (U32)J.body;
  case 3:
    return J.funpos;
  case 4:
    return (U32)aotCalls;
  case 5:
    return nCalls;
  case 6:
    return (U32)J.str;
  case 7:
    return J.sl;
  case 8:
    return (U32)nativeData;
  case 9:
    return sizeof nativeData;
  case 10:
    return LITERAL_START;
  case 11:
    return (U32)aotDeps;
  case 12:
    return nDeps;
  case 13:
    return ITEMS(nativeDecls);
  case 16:
    // Only unconditional waits propagate to every caller. A visitor
    // with no waits must remain callable by ordinary drawing code.
    return J.waits[1] && !J.visitorArg;
  case 21:
    return J.visitorArg;
  case 22:
    return VISITOR_ARG;
  case 23:
    return (U32)listingData;
  case 24:
    return sizeof listingData;
  case 25:
    return (U32)J.sites;
  case 26:
    return J.siteCount;
  case 17:
    return WAIT_TABLE;
  case 18:
    return WAIT_PREFIX;
  case 20:
    return 120 + J.trackCarry;
  case 19:
    return MODULE_LENGTH;
  case 15:
    return J.warnings;
  case 14:
    // Ask the compiler's own prompt namespace before adding a dependency
    // for a command passed to PopUp or PopUpPrint.
    for (int i=0; built[i].name; i++)
      if (equal(built[i].name,sourceText)) return 1;
    return 0;
  }
  return 0;
}
API int aotBuild(int id, int off) {
  if (compilerSealed) __builtin_trap();
  compilerAot++;
  if ((unsigned)id >= ITEMS(nativeDecls) || off < LITERAL_START || off >= sizeof nativeData)
    return 0;
  Fs = tasks + 2;
  env = &trial;
  memset(env, 0, sizeof *env);
  init_ops();
  aotActive = 1;
  aotSymbol = id;
  aotLiteral = (U32)nativeData + off;
  nCalls = nDeps = compilingFile = 0;
  int size = programCompile(sourceText);
  aotActive = 0;
  if (!size)
    return -1 - J.t[J.err ? J.err - 1 : 0].start;
  if (J.nfunc != 1 || J.funpos < 1 || J.sl + off >= sizeof nativeData)
    return 0;
  return size;
}
#include "kernelfresh.h"
