// Statement backend. All emitted procedures take seven i64 operands. The only
// external symbol is the port module's svc function. No host source evaluation.
enum {
  TK_SHL = 257,
  TK_SHR,
  TK_LESS_EQU,
  TK_GREATER_EQU,
  TK_EQU_EQU,
  TK_NOT_EQU,
  TK_AND_AND,
  TK_XOR_XOR,
  TK_OR_OR,
  TK_INC,
  TK_DEC,
  TK_PLUS,
  TK_MINUS,
  TK_TIMES,
  TK_ARROW,
  TK_NAME,
  TK_STR,
  TK_F64 = 300,
  TK_DIVIDE,
  TK_MODULO,
  TK_BITAND,
  TK_BITOR,
  TK_BITXOR,
  TK_LSHIFT,
  TK_RSHIFT,
  TK_RANGE
};
static char *pairs[] = {"<<", ">>", "<=", ">=", "==", "!=", "&&", "^^",
                        "||", "++", "--", "+=", "-=", "*=", "->"};
// Store identifier text once per lexer activation. Most tokens are
// punctuation and numbers, and many identifiers recur across a unit.
// Keep 16 slots for expression delimiters, lookahead and the EOF token.
// Retire finished units at the same watermark. Keep headroom only
// when a pending definition delays retirement of otherwise closed files.
enum { TOKEN_LIMIT=20480-16, TOKEN_SLOTS=20480+8192 };
typedef struct {
  int k;
  char *s;
  I64 v;
  int start, literalLen;
} Token;
_Static_assert(sizeof(Token)==24,"Wasm token layout");
// V5.03's CArrayDim list has one record per subscript. total_cnt holds
// the product of all following extents, measured in elements, not bytes.
typedef struct {
  int rank;
  struct { int cnt, total_cnt; } dims[8];
} ArrayShape;
typedef struct {
  char name[48];
  int id, type, count, boxed;
  ArrayShape shape;
} Sym;
typedef struct {
  char *name;
  int size;
  char *fields[6];
  int widths[6];
} Record;
static Record records[] = {
#include "fields.inc"
};
static struct {
  char *name;
  I64 value;
} names[] = {
#include "values.inc"
#include "stringlibnames.inc"
#include "containersnames.inc"
#include "bootdef.inc"
#include "bootnames.inc"
    {"MEM_PAG_BITS", 9},
    {"MEM_PAG_SIZE", 512},
    {"MEM_HEAP_HASH_SIZE", 1024},
    {"MEM_FREE_PAG_HASH_SIZE", 256},
    {"MEM_EXTRA_HASH2_PAGS", 2},
    {"BLK_SIZE", 512},
    {"FFB_NEXT_BLK", FFB_NEXT_BLK},
    {"TRUE", 1},
    {"FALSE", 0},
    {"NULL", 0},
    {"ON", 1},
    {"OFF", 0},
    {"GR_WIDTH", 640},
    {"GR_HEIGHT", 480},
    {"SPG_TYPE_MASK", 127},
    {NULL, 0}};
enum {
  GET = 1,
  SET,
  PRINT,
  SETZERO,
  DRAW,
  LINE,
  POINT,
  BOX,
  CLAMP,
  SIGN,
  ABS,
  RANDOM,
  DC,
  GETCOLOR,
  SETCOLOR,
  FILL,
  ELSIZE,
  SUMMARY,
  ALLCODE,
  FREE,
  STRLEN,
  PRINTCHAR,
  GETWIDTH,
  GETHEIGHT,
  CYCLES,
  STOP,
  MAXIMUM,
  MINIMUM,
  SCAN,
  SUSPEND,
  CONTINUE_FRAME,
  CD,
  READ,
  WRITE,
  LIST,
  MAKE_DIR,
  DELETE_FILE,
  TYPE,
  CLEAR,
  HELP,
  EDIT,
  PORT_AC,
  TILE_V,
  TILE_H,
  MAX_WIN,
  CIRCLE,
  FLOOD,
  READPIX,
  SEED,
  RAND16,
  RAND32,
  RAND64,
  RANDOM32,
  RANDOM64,
  ASK,
  INPUT_PC,
  FIND,
  BOTTOM = FIND + 2, // The old OnceExe service slot is retired.
  UNAVAILABLE,
  MS_MOUSE,
  PUTHEX,
  OCCURS,
  MATCH_WILD,
  COMPARE,
  PORT_TASK_END = 1109, PORT_JOB_WAKE, PORT_WINDOW_SYNC, PORT_RELEASE_RECORD, PORT_RAW_CELL,
  PORT_TASK_RESERVE, PORT_TASK_START, PORT_TASK_HASH, PORT_JOB_CALL, PORT_PARSE_STMT, PORT_EMIT_IC, PORT_BOOT, PORT_KEY_HOOK, PORT_KEY_CHAR, PORT_COMMAND_TASK, PORT_WASM_JOIN, PORT_STMT_CALL, PORT_STREAM, PORT_PIXEL, PORT_WINDOW_STACK,
  PORT_SCREEN = 1129, PORT_PLOT = 3780, PORT_FUN_HEADER = 3784, PORT_WASM_SCALAR = 3787,
  CLOCK_PAUSE = 1395, INPUT_LINE, PORT_DISPATCH, PORT_SYMBOL, PORT_TONE,
  PORT_BODY_SIZE = 1377, PORT_HELP_LINE,
  STACK_PUSH = 1388, STACK_POP, STACK_FREE,
  PORT_DOC_RESET_TOP = 3895, PORT_DOC_RESET_ENTRY, PORT_HEAP_LOG = 3905,
  GUEST_INDIRECT = 3907, GUEST_BY_NAME, GUEST_BY_NUMBER, GUEST_VECTOR,
  PORT_INPUT = 3813, LOOP_SLICE = 3901, PORT_ELEVATE, PORT_NORMALS, PORT_SLOPE, PORT_TERRAIN_STRIP = 3918,
  INPUT_PUSH = 3788, INPUT_POP,
  INPUT_BEGIN = 1391, INPUT_HAS, INPUT_LOAD, INPUT_SAVE,
  HOSTMATH = 100,
  MEM_READ = 160,
  MEM_UPDATE,
  MEM_INDEX,
  NEW_OBJECT,
  ALLOC,
  CALLOC,
  A_ALLOC,
  A_CALLOC,
  MSIZE,
  MSIZE2,
  STRNEW,
  A_STRNEW,
  COPY_ALLOC,
  ACOPY_ALLOC,
  MEMCOPY,
  MEMCOMPARE,
  STRCOPY,
  DEALLOC,
  ELEM_TYPE,
  ALIGNED,
  C_ALIGNED,
  BSF,
  BSR,
  STRCAT,
  IS_DIR,
  FILE_COPY,
  FILE_MOVE,
  FILE_COPY_SINGLE,
  FILE_OPEN,
  FILE_CLOSE,
  FILE_SIZE,
  BLOCK_READ,
  BLOCK_WRITE,
  EXT_Z,
  EXT_C,
  FILE_ABS,
  DIR_ABS
};
static struct {
  char *name;
  int id, min, max, noval, floatMask, floatResult;
} built[] = {{"PutHex", PUTHEX, 2, 2, 1},
             {"StrOcc", OCCURS, 2, 2},
             {"WildMatch", MATCH_WILD, 2, 2},
             {"StrCmp", COMPARE, 2, 2},
             {"PortStackFree", STACK_FREE, 1, 1},
             {"PortWasmName", 3879, 1, 1},
             {"PortLexSymbol", 3921, 2, 3},
             {"PortLexNumber", 3922, 2, 2},
             {"PortLexSource", 3923, 4, 4},
             {"PortSeries", 3878, 2, 2},
             {"PortArithmetic", 3876, 6, 6},
             {"PortPDNormalize", 3872, 3, 3},
             {"PortPDCenters", 3873, 4, 4},
             {"PortRunInChild", 3849, 1, 1},
             {"PortModalRun",3867,1,1,2},
             {"PortRadixSort", 3843, 3, 3},
             {"PortSethCompute", 3844, 3, 3},
             {"PortWasmLine", 3840, 2, 3, 2},
             {"PortStackSlot", 3829, 2, 2},
             {"PortStackFrames", 3830, 1, 1},
             {"PortProfile", 3833, 1, 1, 1},
             {"PortSample", 3834, 1, 1},
             {"PortLocalName", 3832, 1, 1},
             {"PortStackName", 3831, 1, 1},
             {"FileFind", FIND, 1, 3},
#include "jobsdefs.inc"
             {"GrCircle", CIRCLE, 4, 5},
             {"GrFloodFill", FLOOD, 3, 6},
             {"GrPeek", READPIX, 3, 3},
             {"Seed", SEED, 0, 2},
             {"RandU16", RAND16, 0, 0},
             {"RandU32", RAND32, 0, 0},
             {"RandU64", RAND64, 0, 0},
             {"RandI32", RANDOM32, 0, 0},
             {"RandI64", RANDOM64, 0, 0},
             {"Cd", CD, 0, 2, 0},
             {"RaiseException", 1382, 0, 0, 1},
             {"SaveExceptRegs", 3911, 1, 1, 1},
             {"ModU64", 1380, 2, 2, 0},
             {"PortClockDate", 1381, 0, 0},
             {"Dir", LIST, 0, 2, 1},
             {"Type", TYPE, 1, 2, 0},
             {"Ed", EDIT, 1, 2, 1},
             {"IsDir", IS_DIR, 1, 1},
             {"Copy", FILE_COPY, 1, 2},
             {"Move", FILE_MOVE, 2, 2},
             {"CopySingle", FILE_COPY_SINGLE, 2, 2},
             {"FOpen", FILE_OPEN, 2, 3},
             {"FSize", FILE_SIZE, 1, 1},
             {"FClose", FILE_CLOSE, 1, 1, 1},
             {"FBlkRead", BLOCK_READ, 2, 4},
             {"FBlkWrite", BLOCK_WRITE, 2, 4},
             {"FileNameAbs", FILE_ABS, 1, 2},
             {"DirNameAbs", DIR_ABS, 1, 1},
             {"IsDotZ", EXT_Z, 1, 1},
             {"IsDotC", EXT_C, 1, 1},
             {"FileRead", READ, 1, 3},
             {"FileWrite", WRITE, 2, 5},
             {"DirMk", MAKE_DIR, 1, 2},
             {"Clear", CLEAR, 0, 0, 1},
             {"PortHelpView", HELP, 1, 1, 1},
             {"PortAC", PORT_AC, 2, 2},
             {"WinMax", MAX_WIN, 0, 1, 1},
             {"WinTileVert", TILE_V, 0, 0, 1},
             {"WinTileHorz", TILE_H, 0, 0, 1},
             {"ScanChar", SCAN, 0, 0},
             {"Print", PRINT, 1, 6, 1},
             {"Break", 1100, 0, 0, 1},
             {"User", 1101, 0, 6, 0},
             {"WinFocus", 1105, 0, 1, 0},
             {"WinZBufUpdate", 1107, 0, 0, 1},
             {"PortScreen", PORT_SCREEN, 2, 6, 0},
             {"PortPlot", PORT_PLOT, 5, 5},
             {"PortElevate", PORT_ELEVATE, 1, 1},
             {"PortNormals", PORT_NORMALS, 2, 2},
             {"PortSlope", PORT_SLOPE, 5, 5},
             {"PortTerrainStrip", PORT_TERRAIN_STRIP, 6, 6},
             {"PortClockPause", CLOCK_PAUSE, 2, 2, 1},
             {"PortSuiteInput",3927,1,1},
             {"PortTourSeries",3924,0,0},
             {"PortTourReturn",3930,0,1,2},
             {"PortOriginal", 3854, 1, 2},
             {"PortSuiteFile",3928,1,1},
             {"PortSuiteFrame", 3916, 3, 3},
             {"PortLine", INPUT_LINE, 1, 1},
             {"PortDispatch", PORT_DISPATCH, 1, 1},
             {"PortBodySize", PORT_BODY_SIZE, 0, 1},
             {"PortHelpLine", PORT_HELP_LINE, 1, 1},
             {"PortSymbol", PORT_SYMBOL, 1, 1},
             {"PortTone", PORT_TONE, 1, 1, 1, 1},
             {"PortWindowSync", PORT_WINDOW_SYNC, 2, 3, 1},
             {"PortReleaseRecord", PORT_RELEASE_RECORD, 5, 5, 0},
             {"PortRawCell", PORT_RAW_CELL, 2, 2, 1},
             {"PortTaskReserve", PORT_TASK_RESERVE, 3, 3, 0},
             {"PortTaskStart", PORT_TASK_START, 4, 4, 1},
             {"PortTaskHash", PORT_TASK_HASH, 1, 1, 0},
             {"PortJobCall", PORT_JOB_CALL, 2, 2, 0},
             {"LastFun", 3778, 0, 2, 0},
             {"PortParseStmt", PORT_PARSE_STMT, 3, 3, 0},
             {"PortFunHeader", PORT_FUN_HEADER, 2, 3, 2},
             {"PortWasmGroup", 3860, 2, 2, 1},
             {"PortEmitIC", PORT_EMIT_IC, 3, 3, 0},
             {"PortWasmScalar", PORT_WASM_SCALAR, 2, 3, 0},
             {"PortStep",3862,1,1,2},
             {"PortKernelHook", 3877, 2, 2, 2},
             {"PortFault", 3893, 2, 2, 2},
             {"PortVector", 3857, 3, 3, 2},
             {"PortBootExport", 3856, 0, 2, 2},
             {"PortProject", 3855, 3, 5, 2},
             {"PortWasmJoin", PORT_WASM_JOIN, 2, 4, 2},
             {"PortStmtCall", PORT_STMT_CALL, 2, 2, 2},
             {"PortStream", PORT_STREAM, 2, 2, 0},
             {"PortPixel", PORT_PIXEL, 4, 5, 0},
             {"PortWindowStack", PORT_WINDOW_STACK, 2, 2, 0},
             {"PortInput", PORT_INPUT, 2, 2, 2},
             {"PortMem32", 3858, 2, 2, 2},
             {"PortKeyLink", 3882, 2, 2},
             {"PortWindowMode", 3881, 0, 0, 2},
             {"PortMenuRun", 3880, 2, 2, 0},
             {"PortPreviewLine", 3888, 1, 1, 2},
             {"PortViewerKey", 3859, 2, 2, 2},
             {"PortMem64", 3870, 4, 4, 2},
             {"RebuildKernel", 3919, 0, 0},
             {"RebuildCompiler", 3920, 0, 0},
             {"PortBoot", PORT_BOOT, 1, 1, 2},
             {"PortKeyHook", PORT_KEY_HOOK, 2, 2, 0},
             {"PortKeyChar", PORT_KEY_CHAR, 2, 2, 2},
             {"PortCommandTask", PORT_COMMAND_TASK, 3, 3, 2},
             {"PortJobWake", PORT_JOB_WAKE, 2, 2, 0},
             {"TaskEndNow", PORT_TASK_END, 0, 0, 1},
             {"EndPeerTask", 1108, 1, 1, 0},
             {"PopUp", 1320, 1, 3, 0},
             {"PopUpPrint", 1321, 1, 6, 0},
             {"MemSet", SETZERO, 3, 3},
             {"Sprite", DRAW, 1, 2, 0},
             {"GrLine", LINE, 5, 6},
             {"GrPlot", POINT, 3, 3},
             {"GrRect", BOX, 5, 5},
             {"ClampI64", CLAMP, 3, 3},
             {"SignI64", SIGN, 1, 1},
             {"AbsI64", ABS, 1, 1},
             {"RandI16", RANDOM, 0, 0},
             {"DCAlias", DC, 0, 2},
             {"DCFill", FILL, 0, 2, 1},
             {"DCDel", 631, 1, 1, 1},
             {"MAlloc", ALLOC, 1, 2},
             {"CAlloc", CALLOC, 1, 2},
             {"AMAlloc", A_ALLOC, 1, 1},
             {"ACAlloc", A_CALLOC, 1, 1},
             {"MAllocAligned", ALIGNED, 2, 4},
             {"CAllocAligned", C_ALIGNED, 2, 4},
             {"CallInd",GUEST_INDIRECT,1,32},
             {"CallExtStr",GUEST_BY_NAME,1,32},
             {"CallExtNum",GUEST_BY_NUMBER,1,32},
             {"HashTableChanged",3906,1,1,1},
             {"PortHeapLog",PORT_HEAP_LOG,2,2},
             {"HeapLog",3767,0,2},
             {"HeapLogAddrRep",3768,0,1,1},
             {"HeapLogSizeRep",3769,0,1,1},
             {"MHeapCtrl", 3770, 1, 1},
             {"HeapCtrlWalk",3771,1,1},
             {"IsInHeapCtrl",3772,2,3},
             {"PortHeapFree",3773,2,2},
             {"PortPointer",3774,2,2},
             {"PortBuffer",3864,3,3},
             {"PortPalette",3865,2,5},
             {"PortFrame",3866,1,3},
             {"MSize", MSIZE, 1, 1},
             {"MSize2", MSIZE2, 1, 1},
             {"MemCpy", MEMCOPY, 3, 3},
             {"MemCmp", MEMCOMPARE, 3, 3},
             {"StrNew", STRNEW, 1, 2},
             {"AStrNew", A_STRNEW, 1, 1},
             {"MAllocIdent", COPY_ALLOC, 1, 2},
             {"AMAllocIdent", ACOPY_ALLOC, 1, 1},
             {"StrCpy", STRCOPY, 2, 2},
             {"StrCat", STRCAT, 2, 2},
             {"Bsf", BSF, 1, 1},
             {"Bsr", BSR, 1, 1},
             {"Free", DEALLOC, 1, 1, 1},
             {"StrLen", STRLEN, 1, 1},
             {"PutChars", PRINTCHAR, 1, 1, 1},
             {"GetTSC", CYCLES, 0, 0},
             {"MaxI64", MAXIMUM, 2, 2},
             {"MinI64", MINIMUM, 2, 2},
#include "realdefs.inc"
#include "stringlibdefs.inc"
#include "containersdefs.inc"
#include "formatlibdefs.inc"
#include "graphicslib.inc"
#include "docguestlib.inc"
#include "guestdrivedefs.inc"
#include "guestfinddefs.inc"
#include "archivedefs.inc"

#include "lexerapidefs.inc"
#include "library.inc"
#include "mathmorelib.inc"
             {NULL}};
typedef struct {
  char name[48];
  int first, last, n, base, parent, negative;
  U32 packedAddress;
} Structure;
typedef struct {
  // Stable interned spelling survives retirement of the source file.
  char *name;
  int type, offset, count;
  I64 format;
  ArrayShape shape;
  int declaringBytes;
} Field;
// Keep source class numbers disjoint from scalar, sprite, vector
// and native class tags. Both front ends share this type namespace.
// The native catalog starts at 256. Move guest layouts above the
// catalog so an include can extend the complete kernel declarations.
enum { CLASS_T=4096, CLASS_SLOTS=384 };
_Static_assert(CLASS_T + CLASS_SLOTS <= 65536, "overlap with pointer depth");
typedef struct {
  char name[48];
  int count;
  I64 v[256];
  Sym vars[256];
  char definitions[16384];
  U32 classRecords[CLASS_SLOTS];
  int nclasses;
  U64 libraryUnits;
} Environment;
static Environment envs[MAX_USERS], trial, *env;
typedef struct {
  int index, mask, lastClass, fieldMask;
  int signature, result, params[16];
  I64 values[16];
} BoundExtern;
typedef struct {
  char *name,*target;
  int native,mask,first;
  U16 unusedArg,lastClass;
} SourceImport;
// A packed class pointer cannot cross the native graphics boundary.
// Keep the source signature until a call requires a local Wasm slot.
typedef struct {
  int result, signature, params[16], fields, lastClass;
  I64 defaults[16];
} LocalPrototype;
// Procedure 0 belongs to the caller. High local IDs still index the
// source callback table, independent of Wasm's private service adapters.
enum { ACCOUNT_KEYS=91 };
enum { COMPILE_UNIT=80, COMPILE_COC };
enum { JIT_SLOTS=1024, DOC_INSTALLER=64, DOC_KEY, DOC_STRING, DOC_GET, DOC_BUFFER, CTRLS_A, WALL_UNIT, HOME_KEYS, AC_UNIT, MODULE_UNIT };
// Source identities are assigned in criticalsource.py. The installer
// and defining unit must both match before a hook can outlive a module.
enum { WIN_KEYS=74, GR_KEYS, BIBLE_KEYS, MESSAGE_UNIT, JOB_UNIT };
enum { DISPLAY_UNIT=79 };
enum { KMAIN_UNIT=92 };
enum { VECTOR_UNIT=90 };
enum { KEYBOARD_UNIT=82, MOUSE_UNIT=83, KCFG_UNIT=87 };
static const struct { char *name; int owner,installer; const char *file; } startupHooks[]={
  {"CtrlAltA",WIN_KEYS,WIN_KEYS}, {"CtrlAltG",WIN_KEYS,WIN_KEYS},
  {"CtrlAltZ",GR_KEYS,GR_KEYS}, {"CtrlAltS",GR_KEYS,GR_KEYS},
  {"CtrlAltB",BIBLE_KEYS,BIBLE_KEYS},
  {"KDDocPutKey",DOC_KEY,DOC_INSTALLER}, {"KDDocPutS",DOC_STRING,DOC_INSTALLER},
  {"DocGetStr2",DOC_GET,DOC_INSTALLER}, {"DocPut",DOC_BUFFER,DOC_INSTALLER},
  {"CtrlsUpdate",CTRLS_A,CTRLS_A},
  {"WallPaper",WALL_UNIT,WALL_UNIT}, {"DrawTermBttn",WALL_UNIT,WALL_UNIT},
  {"LeftClickTermBttn",WALL_UNIT,WALL_UNIT},
  {"MyPutKey",HOME_KEYS,HOME_KEYS,"HomeKeyPlugIns.HC"},
  {"MyPutS",HOME_KEYS,HOME_KEYS,"HomeKeyPlugIns.HC"},
  {"MyPutKey",ACCOUNT_KEYS,ACCOUNT_KEYS,"Demo/AcctExample/HomeKeyPlugIns.HC"},
  {"MyPutS",ACCOUNT_KEYS,ACCOUNT_KEYS,"Demo/AcctExample/HomeKeyPlugIns.HC"}
};
typedef struct { U64 bits[(JIT_SLOTS+63)/64]; } DefinitionSet;
static struct {
  Token t[TOKEN_SLOTS], macros[128];
  char spellings[65536];
  U16 spellingSlots[16384];
  int spellingEnd, visitorArg, tableLoop, terrainTables;
  int loadCalls, loadedFrom, loadedAddress;
  int numDefines, numMacros, tokenBase, prefix;
  int defineStart[JIT_SLOTS],defineEnd[JIT_SLOTS],afterDefines,stages,liveGlobals;
  DefinitionSet defineCalls[JIT_SLOTS];
  U8 resolved[TOKEN_SLOTS];
  U64 streamOptions;
  int nt, i, err, depth, level, result, local, nfunc, ns, nf, alloc, sl, mainpos, mainlen,
      funpos, scope, remember, kind, binary, suspend, prologue, ask, brk, cont, keywait;
  struct {
    int token, depth, index;
  } labels[96];
  int handlerCount, handlerLevels[64];
  int labelCount, labelDepth, handlerDepth, expressionBlocks, route, catching;
  int classEnd, classType, cpuExcluded, taskAddress, callbackAt, callbackFormal;
  I64 defaults[JIT_SLOTS][16];
  int fieldMask[JIT_SLOTS];
  int defaultMask[JIT_SLOTS], lastClassMask[JIT_SLOTS], paramType[JIT_SLOTS][16], returnType[JIT_SLOTS];
  Sym locals[120], functions[JIT_SLOTS];
  int startupHookSlots[sizeof startupHooks/sizeof *startupHooks];
  int nImports,nImportValues;
  SourceImport imports[768];
  LocalPrototype pending[32];
  int nPending;
  I64 importValues[512];
  int nExtern;
  // Adam's AExts alone declares 88 procedures. Bound references do
  // not consume local Wasm procedure indices.
  BoundExtern bindings[192];
  Structure structs[CLASS_SLOTS];
  // Bounded per activation, including fields read back from live classes.
  Field fields[2560];
  int layoutActive, layoutOffset, layoutChecks;
  char str[65536];
  I64 framevars[512];
  U32 drawOwner, capturedCtrl, scanMask;
  int capturedRight;
  int retryDrawing, inDraw, hasBackdrop, layerCols, layerRows, pendingMove;
  int peerLength,peerPhase,peerKey,peerDelay,peerPC;
  int waits[JIT_SLOTS], keyWaits[JIT_SLOTS], cursor[JIT_SLOTS], statementStart, mainWait;
  int site, recordCalls;
  int trackStack, callDepth, drawingJob;
  U32 callerIds[257], frameCount, frameOwner;
  U64 traceFrames[257][2];
  U32 outputDoc, modalStart, modalOwner;
  int modalRun, commandOffset;
  DdOutput outputStyle;
  int warnings, included, fileBase, sourceEnd, definitionsOnly, hasAttachment, serviceAdapters;
  U64 libraryUnits;
  char displayFile[64];
  I64 pausedLocals[JIT_SLOTS][120];
  U8 main[EMIT_STMT_LIMIT], body[EMIT_BODY_LIMIT];
  // A streamed command can lower more library candidates than the
  // terminal can install. Preserve their order until the command commits.
  char pendingPublic[256*1024];
  U8 *out;
  int pendingBytes, scannedSource;
  int offset, length[JIT_SLOTS], start[JIT_SLOTS], objectModule;
  int trackCarry, siteCount;
  struct {
    U8 *addr;
  } sites[256];
  char *source;
} jitFrames[COMPILER_LEVELS];
static int compilingPeerFrame;
static int nestedArgs[COMPILER_LEVELS];
static I64 nestedValues[COMPILER_LEVELS][3];
#define J jitFrames[jitDepth]
#define TOK (J.t[J.i])
#define K (TOK.k)
// Only the top-level continuation spans source windows. Each procedure
// owns its local token range and a different continuation slot.
static int tokenPC(int i) { return J.scope ? i : J.tokenBase+i; }
static void bad() {
  if (!J.err)
    J.err = J.i + 1;
}
static int is(char *s) { return K == TK_NAME && equal(TOK.s, s); }
static int accept(int k) {
  if (K != k || !k || J.err)
    return 0;
  J.i++;
  return 1;
}
static void need(int k) {
  if (!accept(k))
    bad();
}
static int nameis(char *s) {
  if (!is(s))
    return 0;
  J.i++;
  return 1;
}
static int ident(int c) {
  return c == '_' || (upper(c) >= 'A' && upper(c) <= 'Z') || (c >= 128 && c < 256);
}
static int digit(int c) { return c >= '0' && c <= '9'; }
// Names are immutable. A rewrite must replace the token pointer, never
// edit a spelling shared by other tokens. A collision may cost a copy,
// but matching always compares the complete case-sensitive name.
static char *tokenName(char *name) {
  U32 h=0;
  int len=0;
  while (name[len]) h=h*31+(U8)name[len++];
  // Long runs of short field names and sequential generated names
  // must not evict common variable or class names from the table.
  // Use a second, odd stride to cover all power-of-two slot counts.
  h ^= h>>16;
  h *= 0x7feb352dU;
  h ^= h>>15;
  U32 step=(h>>16)|1;
  U16 *slot=NULL;
  for (int j=0;j<32;j++,h+=step) {
    slot=J.spellingSlots+(h&(sizeof J.spellingSlots/sizeof J.spellingSlots[0]-1));
    if (!*slot) break;
    char *text=J.spellings+*slot;
    if (equal(text,name)) return text;
  }
  int first=J.spellingEnd ? J.spellingEnd : 1;
  if (first+len+1>sizeof J.spellings) {
    if (!J.err) J.err=J.nt+1;
    return "";
  }
  *slot=first;
  memcpy(J.spellings+first,name,len+1);
  J.spellingEnd=first+len+1;
  return J.spellings+first;
}
static int tokStart;
// Keep the single-file budget independent of the whole include tree.
// MakeAdam + MakeGr exceed 128 KiB even after compacting large leaves.
enum { SOURCE_UNIT_LIMIT=131072, SOURCE_TREE_LIMIT=2*SOURCE_UNIT_LIMIT };
static char jitSources[COMPILER_LEVELS][SOURCE_TREE_LIMIT];
_Static_assert(sizeof jitSources[0]+sizeof jitFrames[0].fields+
               sizeof jitFrames[0].structs<=528*1024,"source and layout arena");
#define sourceText jitSources[jitDepth]
static int loadBinary(char *, int, char *);
static I64 graphicToken(char *tag, char *source, char *base);
#include "native.h"
_Static_assert(256 + ITEMS(nativeClasses) <= CLASS_T, "overlap with AOT class numbers");
static void integer(I64);
static void service(int);
static void drop(void);
#include "includeprobe.h"
#include "lextokens.h"
static void emit(int b) {
  if (J.err)
    return;
  if (J.offset >= (J.out == J.main ? sizeof J.main-6 : sizeof J.body-12)) {
    bad();
    return;
  }
  J.out[J.offset++] = b;
}
static void integer(I64 n) {
  emit(0x42);
  for (;;) {
    int b = n & 127;
    n >>= 7;
    if (n == ((b & 64) ? -1 : 0)) {
      emit(b);
      return;
    }
    emit(128 | b);
  }
}
static void rawCall(int id) {
  emit(16);
  if (aotActive && J.out == J.body && !J.err) {
    if (nCalls >= ITEMS(aotCalls)) {
      bad();
      return;
    }
    aotCalls[nCalls++] = J.offset;
  }
  // Reserved service adapters precede the source functions. HolyC
  // addresses stay unchanged and index the original callback table.
  if (id) id+=J.serviceAdapters;
  // Wasm call indices are unsigned LEB128, independent of the local
  // variable index space. AOT records only service and self calls.
  for (;id>=128;id>>=7) emit(128|(id&127));
  emit(id);
}
static void drop() { emit(26); }
static void call(int id);
// Type ids 1..6 are the arity adapters. Extra functions use those same
// signatures to insert constant memory opcodes and widths behind their
// address operands. The single checked svc import still performs each
// read, bounds check and update in the original order.
enum { ADAPT_ARGS=6, ADAPT_GET, ADAPT_SET, ADAPT_INDEX, ADAPT_UPDATE,
       ADAPT_STEP, ADAPT_READ };
static const I8 readWidths[]={8,4,-4,2,-2,1,-1};
enum { ADAPT_COUNT=ADAPT_READ+ITEMS(readWidths)-1 };
_Static_assert(ADAPT_COUNT<128,"one-byte adapter indices");
static void callAdapter(int index) {
  emit(16);
  emit(index);
}
// Only ordinary calls with no pending stack checkpoint may omit unused
// arguments here. The checkpoint wrappers themselves use rawService.
static int adaptedService(int n) {
  if (!J.serviceAdapters || (U32)n>=ADAPT_ARGS) return 0;
  callAdapter(n+1);
  return 1;
}
static void service(int n) {
  if (n > 6) {
    bad();
    return;
  }
  if (!J.recordCalls && adaptedService(n)) return;
  while (n++ < 6)
    integer(0);
  call(0);
}
static void local(int id) {
  emit(32);
  emit(id);
}
static void setlocal(int id) {
  emit(33);
  emit(id);
}
#include "checkpoint.h"
static void asBool() {
  emit(0x50);
  emit(0x45);
}
static void condition() {
  asBool();
  emit(4);
  emit(64);
}
// Adam and one optional secondary Seth queue share the browser thread.
// A fresh page uses only Adam. Core0StartMP publishes the second queue.
enum { SETH_CPUS=2 };
static int sethCount=1;
#include "typed.h"
static int timerFunction(const char *s) {
  return equal(s, "Sleep") || equal(s, "SleepUntil");
}
// A peer may wait on a discarded, no-echo character. There is no
// destination for a scan code or a result. Keep all other GetChar
// calls on the ordinary keyboard continuation.
static int peerNoEchoKey(int j) {
  return compilingPeerFrame && jitDepth==1 && j>0 && j+5<J.nt &&
         J.t[j-1].k==';' && J.t[j].k==TK_NAME && equal(J.t[j].s,"GetChar") &&
         J.t[j+1].k=='(' && J.t[j+2].k==',' &&
         ((J.t[j+3].k==TK_I64 && !J.t[j+3].v) ||
          (J.t[j+3].k==TK_NAME && equal(J.t[j+3].s,"FALSE"))) &&
         J.t[j+4].k==')' && J.t[j+5].k==';';
}
static int inputFunction(const char *s) {
  return equal(s, "GetMsg") || equal(s, "GetKey") || equal(s, "GetChar") ||
         equal(s, "DocGetKey") || equal(s, "DocGetStr2") || equal(s, "GetStr") ||
         equal(s, "GetS") || equal(s, "SysGetStr2") || equal(s, "View") || equal(s, "GetI64") ||
         equal(s, "GetF64") || equal(s, "GetDate");
}
// These document motions run on the live task, so they can use the
// ordinary HolyC continuation for DocRecalc. Internal file loaders
// that run synchronously do not own that continuation.
static int motionLayout(void) {
  if (!aotActive)
    return 1;
  const NativeDecl *f = nativeDecls + aotSymbol;
  if (equal(f->file, "Adam/DolDoc/DocEd.HC") && equal(f->name, "DocEd"))
    return 1;
  return equal(f->file, "Adam/DolDoc/DocRecalcLib.HC") &&
         (equal(f->name, "DocTop") || equal(f->name, "DocBottom"));
}
// This prefix bitmap rejects most non-function tokens without a
// linear symbol search. Exact procedure identity still decides the call.
static BoundExtern *boundExtern(const char *name);
static int mayPause(char *s) {
  if (J.loadCalls && equal(s,"Call")) return 1;
  if ((equal(s,"DocRecalc") && motionLayout()) ||
      (!aotActive && (equal(s,"DocTop") || equal(s,"DocBottom"))))
    return suspends(findNative(s));
  if (equal(s, "PortPromptWrite") || equal(s,"PortLinkEdit"))
    return 1;
  if (!*s || !nativeData[WAIT_PREFIX + (((U8)s[0]*31+(U8)s[1])&2047)]) return 0;
  if (!aotActive && (equal(s,"PressAKey") || equal(s,"Refresh"))) return 0;
  for(int i=0;built[i].name;i++) if(equal(s,built[i].name)) {
    // A linked extern takes precedence over a terminal shortcut during
    // code generation. Use that same target to choose the calling ABI.
    BoundExtern *b=!aotActive && J.nExtern ? boundExtern(s) : NULL;
    return b && suspends(b->index);
  }
  return suspends(findNative(s));
}
static Sym *lookup(Sym *syms, int n, char *name) {
  for (int i = n - 1; i >= 0; i--)
    if (equal(syms[i].name, name))
      return &syms[i];
  return NULL;
}
// PrsVarList accepts reg/noreg hints before the type and before each
// local declarator. Physical register allocation belongs to the Wasm VM.
// Address-taken variables still use the normal boxed-local path.
static void localHints(void) {
  if (J.scope)
    while (nameis("reg") || nameis("noreg")) {}
}
static int consumeType() {
  localHints();
  int v = K == TK_NAME ? type(TOK.s) : 0;
  if (!v) {
    bad();
    return 0;
  }
  J.i++;
  localHints();
  return pointerType(v);
}
static int symbol(char *name, int ty) {
  Sym *s;
  if (J.scope) {
    if (J.local >= 110) {
      bad();
      return 0;
    }
    s = &J.locals[J.local];
    s->id = J.local++ + 7;
    if (J.suspend)
      s->id += 2048;
    else if (J.ask)
      s->id += 8192 + J.scope * 120;
  } else {
    // A file can assign inherited slots, but its own declarations shadow
    // them. Ordinary expression lookup still searches from the newest slot.
    s = lookup(env->vars + J.fileBase, env->count - J.fileBase, name);
    if (!s) {
      if (env->count >= 255) {
        bad();
        return 0;
      }
      s = &env->vars[env->count];
      env->v[env->count] = 0; // A completed nested file may have used this slot.
      s->id = 256 + env->count++;
    }
  }
  s->count = s->boxed = s->shape.rank = 0;
  StrCpy(s->name, name);
  s->type = ty;
  return s->id;
}
static void loadvar(int id) {
  if (id == 127)
    return; // computed pointer on the operand stack
  if (id >= 256) {
    if (J.serviceAdapters && !J.recordCalls) {
      integer(id);
      callAdapter(ADAPT_GET);
    } else {
      integer(GET);
      integer(id);
      service(1);
    }
  } else
    local(id);
}
static void storevar(int id) {
  if (id == 127) {
    bad();
    return;
  }
  if (id >= 256) {
    if (J.serviceAdapters && !J.recordCalls) {
      integer(id);
      callAdapter(ADAPT_SET);
    } else {
      setlocal(126);
      integer(SET);
      integer(id);
      local(126);
      service(2);
    }
    drop();
  } else
    setlocal(id);
}
static void expression(int max);
static void coerce(int dest) {
  if (dest == REAL_T && J.kind != RT_F64) {
    emit(J.kind==UINT64?0xba:0xb9);
    emit(0xbd);
  }
  if (dest != REAL_T && J.kind == RT_F64) {
    // Expression values use their i64 representation. Local 126 is
    // the transient value scratch slot and never crosses an expression.
    static const U8 ops[]={CHECKED_TRUNC64(126)};
    for (int i=0;i<sizeof ops;i++) emit(ops[i]);
  }
  J.kind = dest == REAL_T ? RT_F64 : 2;
}
static void exprAs(int dest) {
  expression(255);
  coerce(dest);
  narrow(dest);
}
static void truth() {
  if (J.kind == RT_F64) {
    emit(0xbf);
    integer(0);
    emit(0xbf);
    emit(0x62);
  } else
    asBool();
  J.kind = 2;
}

// Omitted interior slots (f(a,,out)) are distinct from an explicit zero.
// For browser-backed routines consult the same numeric default metadata as
// source calls, including declarations whose body has a ported implementation.
static I64 omittedArgument(const char *name, int index, int mask) {
  if (name)
    for (int i = 0; i < ITEMS(nativeDecls); ++i) {
      const NativeDecl *d = nativeDecls + i;
      int bit = 1 << index;
      if (d->core && index < d->params && (d->defaults & bit) &&
          !((d->textMask | d->classMask | (d->realMask ^ mask)) & bit) &&
          equal(d->name, name))
        return d->value[index];
    }
  return 0;
}
static int typedArguments(int mask, int keepRaw, const char *name) {
  int n = 0;
  if (accept('(')) {
    if (!accept(')')) {
      do {
        if (K == ',' || K == ')')
          integer(omittedArgument(name, n, mask));
        else {
          expression(255);
          if (!keepRaw)
            coerce((mask >> n) & 1 ? REAL_T : 2);
        }
        if (++n > 6) {
          bad();
          return n;
        }
      } while (accept(','));
      need(')');
    }
  }
  return n;
}
static int typedArgs(int mask, int keepRaw) { return typedArguments(mask, keepRaw, NULL); }
static int arguments() { return typedArgs(0, 0); }
#include "classvalues.h"
#include "argvector.h"
// A default like gr.dc must follow the current global at every call.
// Resolve the offset once, then emit the same checked pointer read as
// an explicit member access. No guest address is captured at parse time.
static void emitDefault(I64 value, int field) {
  if (field) {
    integer(MEM_READ);
    loadvar((U64)value>>32);
    integer((U32)value);
    emit(0x7c);
    integer(8);
    service(2);
  } else integer(value);
}
// Default arguments are emitted directly at each call site.
static void userArguments(Sym *f) {
  int n = f->type & ARG_COUNT_MASK, paren = accept('('), last = 0;
  for (int j = 0; j < n; j++) {
    if (!paren || K == ',' || K == ')') {
      // The generated AOT signature omits the original defaults. A
      // recursive call resolves locally, so read its declaration metadata
      // here just as nativeCall does for calls across source bodies.
      const NativeDecl *d = aotActive ? nativeDecls + aotSymbol : NULL;
      if (d && equal(f->name, d->name) && (d->defaults & (1 << j))) {
        if (d->classMask & (1 << j))
          emitClassName(last);
        else if (d->textMask & (1 << j))
          literalArgument(nativeDefaultText[d->value[j]]);
        else
          integer(d->value[j]);
      } else if (!(J.defaultMask[f->id] & (1 << j))) {
        bad();
        return;
      } else if (J.lastClassMask[f->id] & (1 << j))
        emitClassName(last);
      else
        emitDefault(J.defaults[f->id][j],J.fieldMask[f->id]&(1<<j));
    } else {
      int savedAt=J.callbackAt, savedFormal=J.callbackFormal;
      // Only an explicit address in this argument position can bind a
      // sleeping procedure. Never leak it into a nested synchronous call.
      J.callbackAt=K=='&' && J.i+2<J.nt && J.t[J.i+1].k==TK_NAME &&
        (J.t[J.i+2].k==',' || J.t[J.i+2].k==')') ? J.i+2 : 0;
      J.callbackFormal=J.paramType[f->id][j];
      last = classArgument(J.callbackFormal);
      J.callbackAt=savedAt;
      J.callbackFormal=savedFormal;
    }
    if (paren && j + 1 < n && K != ')')
      need(',');
  }
  int variadic = f->type & ARG_VARIADIC;
  int extra = variadic ? extraArguments(paren, n) : 0;
  if (paren)
    need(')');
  if (needsVector(f->type)) {
    packArguments(n, variadic, extra, 0);
    n = 1;
  }
  while (n++ < 7)
    integer(0);
}
static int extentExpr(int limit,I64 *out,int depth);
static int numberExpr(int limit,I64 *out,int depth,int *real);
static int defaultAddress(int type,I64 *value);
static int fieldInfo(int ty,int *offset,int *array,const ArrayShape **shape);
static int localPrototypeType(int before,int after);
static int samePackedType(int member,int param) {
  if (member==param) return 1;
  // KernelA and the portable GrDC can each supply the same packed CDC.
  // Compare both layouts including the two pad fields. Never pass the
  // native compositor handle as a pointer to either record.
  if (param<PTR || member/PTR!=param/PTR ||
      !isClass(param&(PTR-1)) || !isClass(member&(PTR-1))) return 0;
  int forward=(param/PTR)*PTR+DC_T;
  return localPrototypeType(forward,member) && localPrototypeType(forward,param);
}
static int bitmapDefault(char *,I64 *);
static void defaultArgument(int id, int index) {
  if (J.err || index >= 16) {
    bad();
    return;
  }
  // A body may override the default on an earlier prototype.
  J.fieldMask[id]&=~(1<<index);
  J.lastClassMask[id]&=~(1<<index);
  if (nameis("lastclass")) {
    if (!index || J.paramType[id][index] != PTR + UINT8) {
      bad();
      return;
    }
    J.defaultMask[id] |= 1 << index;
    J.lastClassMask[id] |= 1 << index;
    return;
  }
  I64 value=0;
  int ty=J.paramType[id][index];
  Sym *g=ty>=PTR && K==TK_NAME && J.i+1<J.nt && J.t[J.i+1].k=='.' ?
         lookup(env->vars,env->count,TOK.s) : NULL;
  if (g) {
    if (g->count || !isClass(g->type)) { bad(); return; }
    J.i+=2;
    int offset=0,array=0;
    if (!samePackedType(fieldInfo(g->type,&offset,&array,NULL),ty) || array ||
        offset<0 || offset>width(g->type)-8) { bad(); return; }
    value=((U64)g->id<<32)|(U32)offset;
    J.fieldMask[id]|=1<<index;
  } else if (ty==PTR+UINT32 && K==TK_NAME && !lookup(env->vars,env->count,TOK.s) &&
             bitmapDefault(TOK.s,&value)) {
    J.i++;
  } else if (ty==PTR+DC_T && nameis("gr")) {
    // As in graphicsOperand, a device context has a stable handle.
    // Resolve the active task's actual surface at the point of use.
    need('.');
    if (nameis("dc2")) value=1;
    else if (!nameis("dc")) { bad(); return; }
  } else if (accept('&')) {
    if (!defaultAddress(ty,&value)) { bad(); return; }
  } else if (K==TK_STR) {
    value=TOK.v;
    J.i++;
  } else {
    int real;
    if (!numberExpr(255,&value,0,&real)) { bad(); return; }
    if (real && ty!=REAL_T) {
      F64 v=realValue(value);
      if (!(v>=-0x1p63 && v<0x1p63)) { bad(); return; }
      value=(I64)v;
    } else if (!real && ty==REAL_T) value=realBits((F64)value);
  }
  J.defaultMask[id] |= 1 << index;
  J.defaults[id][index] = value;
}
static void bin(int op) {
  int cmpop = 0;
  switch (op) {
  case IC_ADD:
    emit(124);
    break;
  case IC_SUB:
    emit(125);
    break;
  case IC_MUL:
    emit(126);
    break;
  case IC_XOR_XOR:
    emit(133);
    asBool();
    emit(173);
    break;
  case IC_AND:
    emit(131);
    break;
  case IC_OR:
    emit(132);
    break;
  case IC_XOR:
    emit(133);
    break;
  case IC_SHL:
    emit(134);
    break;
  case IC_SHR:
    emit(135);
    break;
  case IC_LESS:
    cmpop = 83;
    break;
  case IC_GREATER:
    cmpop = 85;
    break;
  case IC_LESS_EQU:
    cmpop = 87;
    break;
  case IC_GREATER_EQU:
    cmpop = 89;
    break;
  case IC_EQU_EQU:
    cmpop = 81;
    break;
  case IC_NOT_EQU:
    cmpop = 82;
    break;
  default:
    bad();
  }
  if (cmpop) {
    emit(cmpop);
    emit(173);
  }
}
static void branch(int op, int depth);
// WebAssembly locals store scalar values directly. Address-taken scalars
// and CD2/CD3 values also need checked addresses. Synchronous AOT and
// JIT calls both own a fresh frame. Returning must release its slots,
// including on hot paths such as SpriteInterpolate -> SpriteElemSize. A sleeping function still needs
// its existing task-owned storage across the unwind and subsequent resume.
enum { AUTOMATIC = 2, AUTO_MARK = 123 };
static int stackLocals(void) {
  return J.scope && !jitDepth && !J.ask && !J.suspend && !J.retryDrawing;
}
static void newLocal(int bytes, int temporary, int slot) {
  integer(NEW_OBJECT);
  integer(bytes);
  if (slot >= 0 && bytes <= 3 * sizeof(I64) && stackLocals()) {
    integer(AUTOMATIC);
    local(AUTO_MARK);
    integer(slot);
    service(4);
    // The high word is the activation's original stack watermark plus
    // one. It stays private in a fresh Wasm local, including in recursion.
    setlocal(AUTO_MARK);
    local(AUTO_MARK);
    integer(0xffffffffLL);
    emit(131);
  } else {
    integer(temporary);
    service(2);
  }
}
static void releaseLocals(void) {
  if (!stackLocals()) return;
  local(AUTO_MARK);
  emit(0xa7);
  emit(4);
  emit(64);
  integer(NEW_OBJECT);
  integer(0);
  integer(AUTOMATIC);
  local(AUTO_MARK);
  service(3);
  drop();
  emit(11);
}
#include "exceptions.h"
#include "externs.h"
#include "nativecall.h"
#include "typedops.h"
#include "callbacks.h"
#include "graphicsfields.h"
#include "lvalue.h"
#include "world.h"
static U32 packedGlobal(char *name, Sym *value);
static int packedFunctionCall(char *name);
#include "arrays.h"
#include "importdecl.h"
// Built-in dispatch uses the same word ABI for addresses and integers.
// Recover the ISO return type when an operator needs the pointee. Prefer
// the public system declaration for assembly-backed primitives.
static int servicePointerType(char *name) {
  for (int i=0;i<ITEMS(importMap);i++) {
    const SystemImport *api=importMap+i;
    if (api->argc<0 || !equal(api->target,name)) continue;
    char *label=api->types[0],base[48];
    int len=StrLen(label),n=len;
    while (n && label[n-1]=='*') n--;
    if (!n || n==len || n>=sizeof base) break;
    memcpy(base,label,n);
    base[n]=0;
    int ty=type(base);
    if (ty) return ty+(len-n)*PTR;
    break;
  }
  int idx=findNative(name);
  return idx>=0 && nativeDecls[idx].kind>=PTR ? nativeDecls[idx].kind : 2;
}
// A function result may be the address of the object being assigned.
// Both compiler paths leave that address on the stack exactly once.
static void referenceResult(int addr, int deref, int pre) {
  if (J.err || !(deref || addr || pre)) return;
  if (J.kind < PTR || (!deref && K != '[' && K != TK_ARROW)) {
    bad();
    return;
  }
  Sym computed = {.id = 127, .type = J.kind};
  reference(&computed, addr, deref, pre);
}
static void emitLocation(void) {
  // IC_RIP designates this instruction. Reserve a fixed-width LEB
  // and fill it with the byte offset once all module headers are known.
  if (J.siteCount == ITEMS(J.sites)) {
    bad();
    return;
  }
  J.sites[J.siteCount++].addr = J.out + J.offset;
  emit(0x42);
  for (int i = 0; i < 4; i++) emit(0x80);
  emit(0);
}
static void atom() {
  if (J.err)
    return;
  J.kind = 2;
  int unary = K;
  if (groupedDeref())
    return;
  if (accept('-') || accept('~') || accept('!') || accept('+')) {
    expression(unary == '-' && K != '-' ? PREC_EXP : 0);
    if (unary == '-') {
      if (J.kind == RT_F64) {
        emit(0xbf);
        emit(0x9a);
        emit(0xbd);
      } else {
        integer(-1);
        emit(126);
      }
    } else if (unary == '~') {
      if (J.kind == RT_F64)
        bad();
      integer(-1);
      emit(133);
    } else if (unary == '!') {
      truth();
      emit(0x45);
      emit(173);
    }
    return;
  }
  if (accept('(')) {
    // (*fp)(...) and (*p->fn)(...). Preserve data dereferences in
    // parenthesized expressions that do not form a call.
    int indirect = 0;
    if (K == '*') {
      int cursor = J.i + 1, depth = 1;
      while (cursor < J.nt && depth) {
        if (J.t[cursor].k == '(')
          depth++;
        if (J.t[cursor].k == ')')
          depth--;
        cursor++;
      }
      if (cursor < J.nt && J.t[cursor].k == '(' &&
          !(cursor + 1 < J.nt && J.t[cursor + 1].k == TK_NAME && type(J.t[cursor + 1].s))) {
        indirect = 1;
        J.i++;
      }
    }
    expression(255);
    need(')');
    if (indirect)
      callbackInvoke(J.kind);
    else if (J.classEnd == J.i - 1)
      J.classEnd = J.i;
    return;
  }
  if (accept('$')) {
    emitLocation();
    J.kind = 2;
    return;
  }
  if (K == TK_I64 || K == TK_STR || K == TK_F64) {
    J.kind = K == TK_F64 ? RT_F64 : 2;
    int literal = K;
    integer(TOK.v);
    J.i++;
    if (literal == TK_STR)
      sourceClass(UINT8 + PTR);
    return;
  }
  int pre = accept(TK_INC) ? 1 : accept(TK_DEC) ? -1 : 0, addr = accept('&'), deref = 0;
  // PrsExp emits IC_ADDR over an immediate as well as an lvalue.
  // OptPass789A lowers this to a move. Preserve the literal's bits
  // and pointer type without creating storage or loading any address.
  if (addr && !pre && K==TK_I64) {
    integer(TOK.v);
    J.i++;
    J.kind=PTR+2;
    return;
  }
  while (accept('*'))
    deref++;
  // In *--p = value the update belongs to p, and the assignment belongs
  // to the object at the new address. Leave that address on the stack.
  if (deref && (K == TK_INC || K == TK_DEC)) {
    if (++J.depth > 80) {
      bad();
      return;
    }
    atom();
    J.depth--;
    if (J.kind < PTR || J.err) {
      bad();
      return;
    }
    Sym computed = {.id = 127, .type = J.kind};
    reference(&computed, addr, deref, pre);
    return;
  }
  if ((deref || addr) && accept('(')) {
    expression(255);
    need(')');
    int t = castAhead() ? castType() : J.kind;
    if (t < PTR || (!deref && K != '[' && K != TK_ARROW)) {
      bad();
      return;
    }
    Sym computed = {.id = 127, .type = t};
    reference(&computed, addr, deref, pre);
    return;
  }
  if (K != TK_NAME) {
    bad();
    return;
  }
  int compilerCall = TOK.literalLen == -COMPILE_UNIT || TOK.literalLen == -COMPILE_COC;
  int windowCall = TOK.literalLen == -3;
  int completionCall = TOK.literalLen == -AC_UNIT;
  int vectorCall = TOK.literalLen == -VECTOR_UNIT;
  int moduleCall = TOK.literalLen == -MODULE_UNIT;
  int messageCall = TOK.literalLen == -MESSAGE_UNIT;
  int mainCall = TOK.literalLen == -KMAIN_UNIT;
  int jobCall = TOK.literalLen == -JOB_UNIT;
  int configCall = TOK.literalLen == -KCFG_UNIT;
  int keyboardCall = TOK.literalLen == -KEYBOARD_UNIT;
  int mouseCall = TOK.literalLen == -MOUSE_UNIT;
  int displayCall = TOK.literalLen == -DISPLAY_UNIT;
  char *id = TOK.s;
  J.i++;
  if (compilerCall) {
    // A CMain compilation owns the extended lexer state used to assemble
    // a Wasm module. Keep its session on the matching lexer, parser and
    // code generator, even when running beside mounted frontend examples.
    if (addr || deref || pre) { bad(); return; }
    if (equal(id,"PrsStmt") || equal(id,"CmpLoadDefines")) {
      int target=findNative(id);
      if (target<0) bad(); else nativeCall(target);
      return;
    }
    goto compilerBuiltin;
  }
  SourceImport *imported=J.nImports ? sourceImport(id) : NULL;
  if (imported && !lookup(J.locals,J.local,id) && !lookup(env->vars,env->count,id) &&
      !lookup(J.functions,J.nfunc,id)) {
    if (imported->native==LEXICAL_TRANSFER && !addr && !pre && !deref &&
        transferException(equal(id,"TakeExcept"))) return;
    if (!imported->target && imported->native>=0) {
      if (!reservePackedExtern(imported)) return;
    } else if (!imported->target) {
      printColor(4,"Unavailable or incompatible HolyC import ");
      printColor(4,id);
      RawPutChar(10);
      J.i--;
      bad();
      return;
    }
    if (imported->target) id=imported->target;
    if (imported->target && imported->native>=0 && !addr && !deref && !pre) {
      // Evaluate a header-only argument exactly once, including its side
      // effects, before calling the real zero-parameter definition.
      if (imported->unusedArg && accept('(')) {
        if (K!=')') { exprAs(imported->unusedArg); drop(); }
        need(')');
        if (J.err) return;
      }
      BoundExtern b={.index=imported->native,.mask=imported->mask,
                     .lastClass=imported->lastClass};
      int first=imported->first;
      for (int i=0;i<16;i++) if (b.mask&(1<<i))
        b.values[i]=J.importValues[first++];
      nativeDeclaredCall(b.index,&b);
      return;
    }
  }
  if (K == '(' && (equal(id, "sizeof") || equal(id, "offset"))) {
    integer(objectMeasure(equal(id, "offset")));
    return;
  }
  if (equal(id, "gr") && K == '.' && J.i + 1 < J.nt &&
      !lookup(J.locals,J.local,id) && !lookup(env->vars,env->count,id) &&
      J.t[J.i + 1].k == TK_NAME) {
    char slot[52] = "gr.";
    char *p=J.t[J.i+1].s;
    int n=3;
    while (*p && n < sizeof slot - 1) slot[n++]=*p++;
    if (!*p && findGuestRecord(slot)>=0) {
      J.i += 2;
      if (!globalRef(slot, addr, deref, pre)) bad();
      return;
    }
  }
  if (graphicsOperand(id))
    return;
  if (J.included && equal(id, "Fs") && accept(TK_ARROW)) {
    if (nameis("pix_width"))
      integer(640);
    else if (nameis("pix_height"))
      integer(480);
    else if (nameis("pix_top") || nameis("pix_left"))
      integer(0);
    else {
      // Only geometry is local to the surface. Scroll offsets are live
      // task fields updated by WinMgr and by the drawing code itself.
      J.i--;
      if (!globalRef(id, addr, deref, pre))
        bad();
    }
    return;
  }
  // Frame reads sample paired button edges and coordinates. Writes,
  // references and increment/decrement must use the packed mouse state.
  int mouseSample=0;
  if (J.included && !aotActive && !addr && !pre && !deref && equal(id,"ms") &&
      K=='.' && J.i+1<J.nt && J.t[J.i+1].k==TK_NAME) {
    char *member=J.t[J.i+1].s;
    int after=0;
    if (equal(member,"lb") || equal(member,"rb"))
      after=J.i+2;
    else if (equal(member,"pos") && J.i+3<J.nt &&
             J.t[J.i+2].k=='.' && J.t[J.i+3].k==TK_NAME &&
             (equal(J.t[J.i+3].s,"x") || equal(J.t[J.i+3].s,"y")))
      after=J.i+4;
    if (after && after<J.nt) {
      int op=J.t[after].k;
      mouseSample=op!='=' && !(op>=TK_INC && op<=TK_TIMES) &&
                  !(op>=TK_DIVIDE && op<=TK_RSHIFT) && op!='.';
    }
  }
  if (mouseSample) {
    need('.');
    integer(MS_MOUSE);
    if (nameis("lb"))
      integer(0);
    else if (nameis("rb"))
      integer(3);
    else if (nameis("pos")) {
      need('.');
      if (nameis("x"))
        integer(1);
      else if (nameis("y"))
        integer(2);
      else
        bad();
    } else
      bad();
    service(1);
    return;
  }
  if (equal(id, "YorN") && J.ask) {
    if (accept('('))
      need(')');
    integer(ASK);
    integer(tokenPC(J.i));
    integer(J.scope);
    integer(J.statementStart);
    service(3);
    setlocal(124);
    local(124);
    integer(-1);
    emit(81);
    emit(4);
    emit(64);
    integer(0);
    emit(15);
    emit(11);
    local(124);
    return;
  }
  if (equal(id, "ansf")) {
    J.kind = RT_F64;
    integer(Fs->answer);
    return;
  }
  if ((U8)id[0] == 227 && !id[1]) {
    J.kind = RT_F64;
    integer(realBits(REAL_PI));
    return;
  }
  if (equal(id, "ans")) {
    integer(Fs->answer);
    return;
  }
  Sym *v = lookup(J.locals, J.local, id);
  if (!v)
    v = lookup(env->vars, env->count, id);
  if (v) {
    reference(v, addr, deref, pre);
    if (!J.err && callbackType(J.kind) && K == '(')
      callbackInvoke(J.kind);
    return;
  }
  Sym packed;
  U32 location = packedGlobal(id, &packed);
  if (location) {
    integer(location);
    reference(&packed, addr, deref, pre);
    return;
  }
  if (globalRef(id, addr, deref, pre))
    return;
  if (equal(id, "mp_cnt")) {
    // Fixed-layout AOT applications retain their single-partition
    // specialization. Mounted HolyC and the kernel see live topology.
    if (aotActive && !match((char *)nativeDecls[aotSymbol].file,"Kernel/") &&
        !equal(nativeDecls[aotSymbol].file,"Demo/Templates/MultiCore1.HC") &&
        !equal(nativeDecls[aotSymbol].file,"Demo/MultiCore/MPRadix.HC"))
      integer(1);
    else
      loadvar(GLOBAL_COUNT);
    return;
  }
  if (equal(id,"CDATE_YEAR_DAYS")) {
    integer(realBits(CDATE_YEAR_DAYS_INT/100000.0));
    J.kind = RT_F64;
    return;
  }
  I64 realLiteral;
  if (realConstant(id,&realLiteral)) {
    integer(realLiteral);
    J.kind = RT_F64;
    return;
  }
  if (addr && !deref && !pre && functionAddress(id))
    return;
  Sym *f = lookup(J.functions, J.nfunc, id);
  BoundExtern *binding=!f && !aotActive ? boundExtern(id) : NULL;
  // The early AExts declaration of DocTop would otherwise bypass the
  // internal reset path below. A new CDoc has no published signature yet.
  if (binding && J.scope && equal(id,"DocTop") &&
      equal(J.functions[J.scope-1].name,"DocRst"))
    binding=NULL;
  if (binding) {
    if ((addr || pre) && !deref) { bad(); return; }
    nativeDeclaredCall(binding->index,binding);
    referenceResult(addr,deref,pre);
    return;
  }
  if (!f && !aotActive && packedFunctionCall(id)) {
    referenceResult(addr,deref,pre);
    return;
  }
  if (f) {
    // A nested numeric prompt can inherit declarations of interactive
    // procedures. Only its outer frame can own the browser keyboard.
    if (jitDepth && !compilingPeerInput && !J.scope && J.waits[f->id] && !(jitDepth==1 && compilingPeerFrame==2)) {
      bad();
      return;
    }
    // A direct recursive call would reuse the parent's continuation
    // frame. Follow the ordinary AOT call path so dispatch checks the
    // depth and supplies a separate cursor, locals and checkpoints.
    if (aotActive && J.ask && f->id==J.scope && J.waits[f->id]) {
      nativeCall(aotSymbol);
      referenceResult(addr,deref,pre);
      return;
    }
    userArguments(f);
    if (J.trackStack) {
      integer(STACK_PUSH);
      integer(f->id);
      service(1);
      drop();
      propagateException();
    }
    call(f->id);
    if (J.trackStack) {
      integer(STACK_POP);
      service(0);
      drop();
    }
    if (!J.scope && J.keyWaits[f->id]) {
      integer(1387);
      integer(J.statementStart);
      service(1);
      emit(0xa7);
      emit(4);
      emit(64);
      integer(0);
      emit(15);
      emit(11);
    }
    if (J.waits[f->id]) {
      // A suspended callee must unwind the complete call chain, including
      // callers that use its return value in a larger expression.
      if (J.scope && (!J.ask || (aotActive && f->id == J.scope))) {
        bad();
        return;
      }
      integer(1386);
      integer(J.scope);
      integer(J.statementStart);
      service(2);
      emit(0xa7);
      emit(4);
      emit(64);
      integer(0);
      emit(15);
      emit(11);
    }
    if (needsVector(f->type))
      releaseArguments();
    propagateException();
    J.kind = f->type & ARG_VOID ? 0 : resultType(J.returnType[f->id]);
    sourceClass(J.returnType[f->id]);
    referenceResult(addr,deref,pre);
    return;
  }
  // Definitions exported by a mounted header need the same treatment
  // as literal macro replacements. Variable and function lookup wins.
  if (addr && !deref && !pre) {
    I64 immediate;
    J.i--;
    if (constant(&immediate)) {
      integer(immediate);
      J.kind=PTR+2;
      return;
    }
    J.i++;
  }
  // A call to a linked or built-in function can yield a pointer just
  // like a local function. Compile it through normal symbol resolution
  // once, then dereference the type left by that call. Reusing atom
  // keeps the same argument and scope checks as a parenthesized call.
  if (deref && K=='(') {
    if (J.depth>=80) { bad(); return; }
    J.i--;
    J.depth++;
    atom();
    J.depth--;
    if (!J.err && J.kind==2) J.kind=servicePointerType(id);
    referenceResult(addr,deref,pre);
    return;
  }
  if (addr || deref || pre) {
    bad();
    return;
  }
  for (int j = 0; names[j].name; j++)
    if (equal(id, names[j].name)) {
      integer(names[j].value);
      return;
    }
  for (int j = 0; j < 16; j++)
    if (equal(id, colorName(j))) {
      integer(j);
      return;
    }
  if (!aotActive && (equal(id, "PortStep") || equal(id, "PortFault") || equal(id, "PortKernelHook") ||
      (!vectorCall && equal(id, "PortVector")) || equal(id, "PortFunHeader") || equal(id, "PortHelpLine") ||
      (!moduleCall && (equal(id,"PortBodySize") || equal(id,"PortBootExport") || equal(id,"PortProject"))))) {
    bad();
    return;
  }
  // A timer-driven procedure can suspend inside the original ScanChar
  // until the corresponding key-up. The legacy frame poll has no stack
  // for nested waits and continues to read the frame flag.
  if (!aotActive && J.ask && equal(id, "ScanChar")) {
    int scan = findNative(id);
    if (scan < 0) bad();
    else nativeCall(scan);
    return;
  }
compilerBuiltin:
  for (int j = 0; built[j].name; j++)
    if (equal(id, built[j].name)) {
      int windowService = windowCall && (built[j].id == PORT_WINDOW_STACK ||
          (built[j].id == PORT_SCREEN && K == '(' && J.i+1 < J.nt &&
           J.t[J.i+1].k == TK_I64 && J.t[J.i+1].v == 9));
      int inputService=(messageCall && built[j].id==INPUT_LINE) ||
          (configCall && built[j].id==PORT_STREAM) ||
          (keyboardCall && (built[j].id==PORT_INPUT || built[j].id==PORT_KEY_CHAR ||
                            built[j].id==PORT_KEY_HOOK)) ||
          (mouseCall && (built[j].id==PORT_INPUT ||
            (built[j].id==PORT_SCREEN && K=='(' && J.i+1<J.nt && J.t[J.i+1].k==TK_I64 &&
             J.t[J.i+1].v>=6 && J.t[J.i+1].v<=8)));
      int jobService=jobCall && (built[j].id==PORT_JOB_WAKE || built[j].id==PORT_JOB_CALL ||
                                 built[j].id==PORT_DISPATCH);
      // The mounted display can write checked glyph cells and request
      // repaint. No other startup action belongs to this source unit.
      int displayService=displayCall && (built[j].id==PORT_RAW_CELL ||
          (built[j].id==PORT_BOOT && K=='(' && J.i+2<J.nt &&
           J.t[J.i+1].k==TK_I64 && J.t[J.i+1].v==5 && J.t[J.i+2].k==')'));
      // The project can request only its original startup phases. The
      // running kernel still rejects a second initialization on the page.
      int mainService=mainCall && built[j].id==PORT_BOOT && K=='(' &&
          J.i+2<J.nt && J.t[J.i+1].k==TK_I64 && J.t[J.i+2].k==')' &&
          ((U64)J.t[J.i+1].v<=4 || J.t[J.i+1].v==7);
      if (!aotActive && !mainService && !compilerCall && !windowService && !inputService && !jobService && !displayService &&
          ((built[j].id > PORT_TASK_END && built[j].id <= PORT_WINDOW_STACK) ||
                         built[j].id == PORT_INPUT || built[j].id == PORT_HEAP_LOG || built[j].id == PORT_SCREEN || (built[j].id == PORT_AC && !completionCall) || built[j].id == PORT_PLOT || (built[j].id >= CLOCK_PAUSE && built[j].id <= PORT_TONE))) {
        bad();
        return;
      }
      if (aotActive && built[j].id == UNAVAILABLE) {
        bad();
        return;
      }
      // Conversion is an identity when its operand already has the
      // requested type. Passing through the opposite type loses precision.
      if ((built[j].id == 820 || built[j].id == 821) && K == '(') {
        need('(');
        exprAs(built[j].id == 820 ? 2 : REAL_T);
        need(')');
        return;
      }
      int idnum = built[j].id;
      if (((idnum>=PORT_ELEVATE && idnum<=PORT_SLOPE) || idnum==PORT_TERRAIN_STRIP) && !J.terrainTables) { bad(); return; }
      if ((idnum==PORT_WASM_SCALAR || idnum==3916 || idnum==3927 || idnum==3928) && !aotActive) { bad(); return; }
      // A separately compiled unit can have its own Lex or other
      // local procedure shadowing a command-line library declaration.
      if (aotActive && nativeDecls[aotSymbol].scope && !nativeDecls[aotSymbol].core) {
        int target=findNative(id);
        if (target>=0 && nativeDecls[target].scope==nativeDecls[aotSymbol].scope) {
          nativeCall(target);
          return;
        }
      }
      // The ISO initializes DocNew's queues before publishing the
      // signature. DocDel similarly clears the signature before it
      // tears the queues down. Use the linked internal routines during
      // both transitions. Public DocRst requires an already live queue.
      if (aotActive && idnum==1163 &&
          (equal(nativeDecls[aotSymbol].name,"DocNew") ||
           equal(nativeDecls[aotSymbol].name,"DocDel"))) {
        int target=findNative(id);
        if (target<0) bad(); else nativeCall(target);
        return;
      }
      // Within CMain, keep RunFile -> ExeFile -> ExePutS on the linked
      // source path. Prompt builtins retain their bootstrap fallback.
      if (aotActive && (idnum == 1310 || idnum == 1312) &&
          equal(nativeDecls[aotSymbol].file, "Compiler/CMain.HC")) {
        int target = findNative(id);
        if (target < 0) bad(); else nativeCall(target);
        return;
      }
      // DocTop on DocRst's empty queue needs no resumable layout.
      // Select the same V5.03 top pass used by GDocRst, without
      // offering it as a general operation on uninitialized records.
      int resetting = (idnum==1160 || idnum==1170) &&
          (aotActive ? equal(nativeDecls[aotSymbol].name,"DocRst") :
           J.scope && equal(J.functions[J.scope-1].name,"DocRst"));
      // A verified private NumBible peer releases only the queue's
      // front entry. The DocRst operation validates both neighbors.
      if(idnum==1170 && !aotActive && jitDepth==1 && suiteUser==Fs &&
         Fs->task_num==suiteId && J.scope &&
         equal(J.functions[J.scope-1].name,"NumBible"))resetting=1;
      // A prompt or mounted HolyC unit can now call the complete V5.03
      // layout routine, including user callbacks and recursive tag edits.
      if (idnum==3792 || idnum==3793 || (idnum==1183 && motionLayout()) ||
          (!aotActive && !resetting && (idnum==1160 || idnum==1161))) {
        int target=findNative(id);
        if(target<0)bad(); else nativeCall(target);
        return;
      }
      if (idnum == 610 || idnum == 612 || idnum == 613 ||
          (idnum >= 615 && idnum <= 618) || idnum == 1362) {
        // The linked text and thin 3D point primitives own the transform
        // and result. The text functions also handle variadic arguments
        // and optional border widths.
        int target=findNative(id);
        if(target<0)bad(); else nativeCall(target);
        return;
      }
      if ((idnum == PRINT || idnum == 1150 || idnum == 1151 || (idnum >= 1050 && idnum <= 1054)) &&
          K == '(' && longFormatCall(1)) {
        need('(');
        int n = extraArguments(1, 0);
        need(')');
        vectorFormatCall(idnum, n);
        J.kind = built[j].noval ? 0 : 2;
        return;
      }
      if (idnum>=GUEST_INDIRECT && idnum<=GUEST_BY_NUMBER) {
        // V5.03 KUtils takes an address, name or index followed by raw
        // eight-byte words. Never coerce a floating-point argument to I64.
        int wide=callExceeds(1,5);
        if (!wide) integer(idnum);
        need('(');
        int n=extraArguments(1,0);
        need(')');
        if (!n || J.err || (!wide && n>5)) { bad(); return; }
        if (wide) {
          packArguments(n,0,0,GUEST_VECTOR);
          integer(n-1);
          integer(idnum);
          service(3);
          releaseArguments();
        } else {
          // Keep normal calls and heap hooks allocation-free.
          for (int k=n;k<5;k++) integer(0);
          integer(n-1);
          service(6);
        }
        propagateException();
        J.kind=2;
        return;
      }
      integer(!resetting ? idnum :
              idnum==1160 ? PORT_DOC_RESET_TOP : PORT_DOC_RESET_ENTRY);
      int mask = built[j].floatMask;
      if (idnum == 404)
        mask = 2;
      if (idnum == 405)
        mask = 4;
      if (idnum == 600)
        mask = 32;
      int n =
          typedArguments(mask, (idnum >= 1310 && idnum <= 1321) || idnum == PRINT ||
                              idnum == 612 || idnum == 613 || idnum == 615 || idnum == 616 ||
                              idnum == 1101 || idnum == 1150 ||
                              idnum == 1151 || (idnum >= 1050 && idnum <= 1056), id);

      if (n == 1 && equal(id, "Wrap")) {
        integer(realBits(-REAL_PI));
        n++;
      }
      if (n == 3 && equal(id, "LowPass1")) {
        integer(realBits(1));
        n++;
      }
      if (n < built[j].min || n > built[j].max)
        bad();
      if (!n && (built[j].id == CD || built[j].id == LIST)) {
        integer(-1);
        n++;
      }
      if (idnum == TYPE && n == 1) {
        integer(1); // DocFile.HC Type(filename,trailing_new_lines=1)
        n++;
      }
      if (idnum == 3772 && n == 2) {
        integer(1); // IsInHeapCtrl(a,hc,lock=TRUE)
        n++;
      }
      if (idnum == FILL && n == 2) {
        // The omitted DCFill color is transparent, while an explicit
        // BLACK is numerically zero, just like an unused ABI argument.
        integer(1);
        n++;
      }
      if (idnum == 1438 && n == 2) {
        integer(255); // DCColorChg(...,dst_color=TRANSPARENT)
        n++;
      }
      if (n == 2 && built[j].id == WRITE) {
        integer(-1);
        n++;
      }
      if (built[j].id == BLOCK_READ || built[j].id == BLOCK_WRITE) {
        if (n == 2) {
          integer(FFB_NEXT_BLK);
          n++;
        }
        if (n == 3) {
          integer(1);
          n++;
        }
      }
      if (n == 1 && built[j].id == 224) {
        integer(4);
        n++;
      }
      if(idnum==3767&&!n){integer(1);n++;}
      if (idnum == 1313) {
        int count = n > 2 ? n - 2 : 0;
        while (n < 5) {
          integer(0);
          n++;
        }
        integer(count);
        n++;
      }
#include "guestdrivedefaults.inc"
      if (idnum == 1474 || idnum == 1475) {
        if (n == 1) {
          integer(128);
          n++;
        }
        if (n == 2 && idnum == 1474) {
          integer(1);
          n++;
        }
      }
#include "stringlibdefaults.inc"
#include "containersdefaults.inc"
      service(n);
      if (idnum==PORT_PLOT && J.visitorArg) suspendReturn();
      if (idnum==1462) {
        if (J.loadCalls) {
          if (!J.ask) bad();
          suspendReturn();
        }
        propagateException();
      }
      if (idnum == 3770 && K == TK_ARROW) {
        Sym hc = {.id = 127, .type = nativeType("CHeapCtrl") + PTR};
        reference(&hc,0,0,0);
        return;
      }
      if (idnum == FILE_OPEN && K == TK_ARROW) {
        Sym file = {.id=127,.type=nativeType("CFile")+PTR};
        reference(&file,0,0,0);
        return;
      }
      if ((idnum >= 1155 && idnum <= 1157) && K == TK_ARROW) {
        Sym doc = {.id = 127, .type = nativeType("CDoc") + PTR};
        reference(&doc, 0, 0, 0);
        return;
      }
      // JobRunOne catches callback failures before it links the result.
      // The service boundary must unwind to that handler immediately.
      if (idnum == PORT_JOB_CALL || idnum == PORT_JOB_WAKE || idnum == PORT_TASK_END || idnum == 1382 || idnum == 3911 || (idnum >= 1310 && idnum <= 1313) || idnum == 1316 || (idnum >= 1319 && idnum <= 1321))
        propagateException();
      // User, WinFocus and SettingsPush return source-level pointers.
      // A window service has the same return type as its ISO declaration.
      // Keep the receiver on the Wasm stack for -> and lastclass.
      if (idnum==1101 || idnum==1105 || idnum==647) {
        int idx=findNative(id);
        if (idx<0) { bad(); return; }
        J.kind=nativeDecls[idx].kind;
        sourceClass(J.kind);
        return;
      }
      // Preserve the V5.03 return class across the bridged Doc calls.
      // e.g. &(DocPut)->flags needs a CDoc pointer.
      J.kind = idnum == 1152 || (idnum >= 1155 && idnum <= 1157) || idnum == 1167
                   ? PTR + nativeType("CDoc")
               : idnum == DRAW || idnum == 1172 || idnum == 1173 || idnum == 1180
                   ? PTR + nativeType("CDocEntry")
               : idnum == 3770 ? PTR + nativeType("CHeapCtrl")
               : idnum == FILE_OPEN ? PTR + nativeType("CFile")
               : built[j].noval                        ? 0
               : built[j].floatResult || idnum == 401 ? RT_F64
               : built[j].id == RAND64                ? UINT64
               : built[j].id == READ                  ? 3
               : K=='[' || K==TK_ARROW                ? servicePointerType(id)
                                                      : 2;
      return;
    }
  // KernelA.HH represents transcendental constants as exact F64 bit
  // patterns. The expression and full statement compilers share the list.
  for (int j = 0; scalarDefines[j].name; j++)
    if (scalarDefines[j].type == RT_F64 && equal(id, scalarDefines[j].name)) {
      integer(scalarDefines[j].value);
      J.kind = RT_F64;
      sourceClass(REAL_T);
      return;
    }
  if (J.trackCarry && equal(id, "Carry")) {
    if (accept('(')) need(')');
    local(127);
    J.kind = 2;
    return;
  }
  I64 c;
  if (findConstant(id, &c)) {
    integer(c);
    return;
  }
  int symbolIndex = findNative(equal(id, "PortPromptWrite") ? "DocWrite" : equal(id, "PortLinkEdit") ? "Ed" : id);
  if (symbolIndex >= 0) {
    nativeCall(symbolIndex);
    return;
  }
  // Type-check a call to an unlinked kernel declaration on a path
  // statically excluded by the number of CPUs. Emit no call to it.
  if (J.cpuExcluded && !aotActive) {
    for (int j = 0; j < ITEMS(nativeDecls); ++j) {
      const NativeDecl *d = &nativeDecls[j];
      if (d->core && d->params >= 0 && equal(d->name, id)) {
        int pos = J.offset;
        nativeCall(j);
        J.offset = pos;
        emit(0); // Wasm unreachable, including on an invalid nonlocal jump
        return;
      }
    }
  }
  bad();
}
static void expression(int max) {
  if (J.err)
    return;
  if (++J.depth > 80) {
    bad();
    return;
  }
  J.classEnd = -1;
  atom();
  if (!J.err && J.kind >= PTR && (K == TK_ARROW || K == '[')) {
    Sym computed = {.id = 127, .type = J.kind};
    reference(&computed, 0, 0, 0);
  }
  while (!J.err && castAhead()) {
    int dest = castType();
    sourceClass(dest);
    J.kind = resultType(dest);
    narrow(dest);
    if (K == TK_ARROW || K == '[') {
      Sym computed = {.id = 127, .type = dest};
      reference(&computed, 0, 0, 0);
    }
  }
  while (!J.err) {
    U32 entry = cmp.binary_ops[K], prec = (entry >> 16) & ~3, op = entry & 65535;
    if (!entry || prec > max)
      break;
    int left = J.kind;
    J.i++;
    // PrsExpression2 tests IST_CMP, which CInit assigns to all six
    // comparisons. Equality chains retain their separate precedence.
    if (prec == PREC_CMP || prec == PREC_CMP2) {
      // Hold the middle operand once, skipping later links on failure.
      int count = 0;
      while (!J.err) {
        expression(prec - 1);
        U32 next = cmp.binary_ops[K];
        U32 nextPrec = (next >> 16) & ~3;
        if (nextPrec > max || (nextPrec != PREC_CMP && nextPrec != PREC_CMP2)) {
          typedBin(op, left, J.kind);
          break;
        }
        if (++count > 90) {
          bad();
          break;
        }
        emit(34);
        emit(121);
        int middle = J.kind;
        typedBin(op, left, middle);
        left = middle;
        asBool();
        emit(4);
        emit(126);
        J.expressionBlocks++;
        local(121);
        prec = nextPrec;
        op = next & 65535;
        J.i++;
      }
      while (count-- > 0) {
        J.expressionBlocks--;
        emit(5);
        integer(0);
        emit(11);
      }
    } else if (op == IC_AND_AND || op == IC_OR_OR) {
      truth();
      emit(4);
      emit(126);
      J.expressionBlocks++;
      if (op == IC_OR_OR) {
        integer(1);
        emit(5);
      }
      expression(prec - 1);
      truth();
      emit(173);
      J.expressionBlocks--;
      if (op == IC_AND_AND) {
        emit(5);
        integer(0);
      }
      emit(11);
    } else if (op == IC_XOR_XOR) {
      truth();
      emit(173);
      expression(prec - 1);
      truth();
      emit(173);
      bin(op);
    } else {
      expression(op == IC_POWER ? prec : prec - 1);
      int right = J.kind;
      if ((op == IC_ADD || op == IC_SUB) && left >= PTR && right < PTR) {
        integer(width(left - PTR));
        emit(126);
        bin(op);
        J.kind = left;
      } else if (op == IC_SUB && left >= PTR && right == left) {
        bin(op);
        if (!width(left-PTR)) { bad(); break; }
        integer(width(left - PTR));
        emit(127);
        J.kind = 2;
      } else
        typedBin(op, left, right);
    }
    J.classEnd = -1;
  }
  J.depth--;
}
static void statement();
static void declarationList(int ty, char *name, int shared) {
  do {
    // A static is a hidden global with a lexical name, as in PrsVarInit2.
    // The function's local alias shares the slot with all its activations.
    // Emit its initialization in the outer Wasm body before the call.
    int owner = J.scope, locals = J.local, at = J.offset, record = J.recordCalls;
    int ask = J.ask, kind = J.kind, existing = 0;
    char key[32] = {1};
    if (shared) {
      if (!owner || locals >= 110 || aotActive || !env) { bad();return; }
      key[1] = J.included ? 'A' + jitDepth : 'P';
      // Include windows restart J.i. Keep the entire procedure number
      // and absolute token position so 1 and 257 never share a static.
      digits(key+2,owner,8,16);
      digits(key+10,J.tokenBase+J.i,8,16);
      existing = lookup(env->vars,env->count,key) != NULL;
      J.scope = J.local = J.recordCalls = J.ask = 0;
      J.offset = J.mainpos;
      J.out = J.main;
      if (J.included) {
        integer(CONTINUE_FRAME);
        service(0);
        emit(80);emit(4);emit(64);
      }
      if (J.mainWait) {
        local(122);
        integer(tokenPC(J.i));
        emit(83); // i64.lt_s, skip declarations passed before suspension
        emit(4);emit(64);
      }
    }
    int id = symbol(shared ? key : name, ty);
    if (J.err)
      return;
    Sym *s = J.scope ? J.locals + J.local - 1 : env->vars + id - 256;
    s->count = arrayLength(ty, &s->shape);
    if (!s->count && classBase(ty))
      s->boxed = 1;
    if (J.err) return;
    int bytes = width(ty) * (s->count ? s->count : 1);
    if (J.scope && !s->count && !nativeRecord(ty) && !isClass(ty) && !isRecord(ty) &&
        !vectorType(ty)) {
      for (int j = J.i; j + 1 < J.nt; j++)
        if ((J.t[j].k == '&' && J.t[j + 1].k == TK_NAME && equal(name, J.t[j + 1].s)) ||
            (J.t[j + 1].k == '.' && J.t[j].k == TK_NAME && equal(name, J.t[j].s))) {
          s->boxed = 1;
          break;
        }
    }
    int object = s->count || nativeRecord(ty) || isClass(ty) || isRecord(ty) ||
                 vectorType(ty) || s->boxed;
    if (object) {
      if (bytes < 1 || bytes > MAX_ARRAY_BYTES) {
        bad();
        return;
      }
      int slot = !s->count && (s->boxed || vectorType(ty)) ? J.local - 1 : -1;
      newLocal(bytes, J.scope || J.included, slot);
      storevar(id);
    }
    if (accept('=')) {
      if (s->count && !(s->shape.rank==1 && byteString(ty))) {
        arrayValues(s, 0, 0);
      } else if (object) {
        if (!s->count && K=='{' && aggregate(ty)) {
          classValues(id,ty,0);
        } else if (s->boxed) {
          integer(MEM_UPDATE);
          loadvar(id);
          integer(signedWidth(ty));
          exprAs(ty);
          integer('=');
          service(4);
          drop();
        } else if (s->shape.rank == 1 && byteString(ty)) {
          arrayString(s, 0, s->count);
        } else
          bad();
      } else {
        exprAs(ty);
        storevar(id);
      }
    }
    if (shared) {
      if (J.mainWait) emit(11);
      if (J.included) emit(11);
      // A new terminal command reparses older procedure definitions. Do
      // not re-run their initializers or reset their persistent objects.
      if (!existing) J.mainpos = J.offset;
      J.scope = owner;
      J.ask = ask;
      J.kind = kind;
      J.recordCalls = record;
      J.out = J.body;
      J.offset = at;
      J.local = locals;
      J.locals[J.local] = *s;
      StrCpy(J.locals[J.local++].name, name);
    }
    if (!accept(',') || K==';')
      break;
    localHints();
    ty = pointerType(ty & (PTR - 1));
    name = TOK.s;
    need(TK_NAME);
  } while (!J.err);
  need(';');
}
static void declare(int ty, char *name) { declarationList(ty, name, 0); }
static void guard() {
  integer(STOP);
  service(0);
  emit(80);
  emit(4);
  emit(64);
  emit(0);
  emit(11);
}
// Lower a switch to nested Wasm blocks. The dispatch jumps to the
// matching end label. Consecutive cases and fallthrough need no extra code.
static void branch(int op, int depth) {
  if (depth < 0) {
    bad();
    return;
  }
  emit(op);
  while (depth >= 128) {
    emit(128 | (depth & 127));
    depth >>= 7;
  }
  emit(depth);
}
#include "labels.h"
#include "switch.h"
#include "graphicsloop.h"
static int waitToken(int j) {
  if (J.t[j].k != TK_NAME) return 0;
  Sym *f = lookup(J.functions, J.nfunc, J.t[j].s);
  return suspendingFormal(j) || waitingDefault(J.t[j].s) || (J.visitorArg && equal(J.t[j].s,"PortPlot")) ||
         (!aotActive && J.ask && equal(J.t[j].s, "ScanChar")) ||
         inputFunction(J.t[j].s) || mayPause(J.t[j].s) || timerFunction(J.t[j].s) || equal(J.t[j].s, "YorN") ||
         (f && J.waits[f->id]);
}
static void inputSites(void) {
  if (!J.ask) return;
  for (int j = J.i; j < J.nt && J.t[j].k != ';' && J.t[j].k != '{'; j++) {
    if (!waitToken(j)) continue;
    integer(INPUT_BEGIN);
    integer(J.scope);
    integer(J.statementStart);
    local(122);
    rawService(3);
    drop();
    J.recordCalls = 1;
    break;
  }
}
// A resumed branch must enter its original arm even when the condition
// changes a counter or consumes an event. Compare the saved statement
// offset with the first token after the then-arm.
static void insideStatement(void) {
  local(122);
  integer(J.statementStart);
  emit(85); // i64.gt_s
}
// Exclude unreachable calls only if an arm is unreachable for every
// supported topology. The count may change after compilation.
// Both arms still pass through statement() for syntax and type checking.
static int processorGuard(void) {
  if (aotActive || J.i+3 >= J.nt || !is("mp_cnt") ||
      J.t[J.i+2].k != TK_I64 || J.t[J.i+3].k != ')' ||
      lookup(J.locals, J.local, "mp_cnt") || lookup(env->vars, env->count, "mp_cnt"))
    return -1;
  I64 v = J.t[J.i+2].v;
  switch (J.t[J.i+1].k) {
    case '<': return v<=1 ? 0 : v>SETH_CPUS ? 1 : -1;
    case '>': return v>=SETH_CPUS ? 0 : v<1 ? 1 : -1;
    case TK_LESS_EQU: return v<1 ? 0 : v>=SETH_CPUS ? 1 : -1;
    case TK_GREATER_EQU: return v>SETH_CPUS ? 0 : v<=1 ? 1 : -1;
    case TK_EQU_EQU: return v<1 || v>SETH_CPUS ? 0 : -1;
    case TK_NOT_EQU: return v<1 || v>SETH_CPUS ? 1 : -1;
    default: return -1;
  }
}
// A counted for-loop begins with an assignment and compares its own
// control variable. A wall-clock limit is already a scheduling boundary.
static int countedFor(int i) {
  if (i+6 >= J.nt || J.t[i+1].k != '(' || J.t[i+2].k != TK_NAME ||
      J.t[i+3].k != '=') return 0;
  int first = i+2;
  for (i += 4; i + 2 < J.nt && J.t[i].k != ';'; ++i)
    if (J.t[i].k == '{' || J.t[i].k == '}') return 0;
  return i+2 < J.nt && J.t[i+1].k == TK_NAME &&
         equal(J.t[first].s,J.t[i+1].s);
}
// A positive statement offset fits three signed LEB bytes. The stream
// limit and the final token window together remain below 2^20.
static void patchCursor(int patch) {
  int end=tokenPC(J.i);
  J.out[patch] = 128 | (end & 127);
  J.out[patch+1] = 128 | ((end >> 7) & 127);
  J.out[patch+2] = end >> 14;
}
// Opt-in statement boundaries for loaded, resumable functions only.
// No debug dispatch is emitted into ordinary interactive programs.
static int debugArmed, debugStepping;
enum { DEBUG_POINT = 3917, DEBUG_STOP = -30 };
static void statement() {
  if (++J.level > 100 || J.err) {
    bad();
    return;
  }
  // Each active function records the statement containing the wait.
  // Compare with the end of this token range, which is known only after
  // emitting the complete statement. Use fixed-width signed LEB here.
  int prevRecord = J.recordCalls, prevSite = J.site;
  J.recordCalls = J.site = 0;
  int prevStart = J.statementStart;
  J.statementStart = tokenPC(J.i);
  int routed = J.ask || J.route;
  int wrapped = routed && K != '{';
  int patch = 0;
  if (wrapped) {
    local(122);
    emit(0x42);
    patch = J.offset;
    emit(128);
    emit(128);
    emit(0);
    emit(83);
    emit(4);
    emit(64);
    labelDepth(1);
    if (debugArmed && !aotActive && !jitDepth && J.loadedFrom &&
        J.scope>=J.loadedFrom && J.ask && K!=';') {
      integer(DEBUG_POINT);
      integer(J.scope);
      integer(J.statementStart);
      local(122);
      integer(J.local);
      rawService(4);
      emit(0xa7);
      emit(4);emit(64);
      integer(0);emit(15);
      emit(11);
    }
    if (!is("do") && !is("while") && !is("for") && !is("try"))
      inputSites();
  }
  if (accept(';')) {
  } else if (nameis("no_warn")) {
    // PrsNoWarn accepts only in-scope local variables. The bootstrap
    // compiler does not issue unused-local warnings.
    while (K==TK_NAME && !J.err) {
      if (!lookup(J.locals,J.local,TOK.s)) {bad();break;}
      J.i++;
      if (!accept(',')) break;
    }
    need(';');
  } else if (nameis("lock")) {
    // No other worker runs between non-suspending Wasm read/modify/write
    // operations. Reject an explicit suspension inside the locked statement.
    int first = J.i;
    statement();
    for (int i=first;i<J.i && !J.err;i++)
      if (waitToken(i) || (J.t[i].k==TK_NAME && equal(J.t[i].s,"Yield"))) bad();
  } else if (nameis("goto"))
    goToLabel();
  else if (nameis("switch"))
    selection();
  else if (nameis("break")) {
    need(';');
    leaveHandlers(J.labelDepth - J.brk);
    branch(12, J.brk - 1);
  } else if (nameis("continue")) {
    need(';');
    leaveHandlers(J.labelDepth - J.cont);
    branch(12, J.cont - 1);
  } else if (K == '{')
    block();
  else if (nameis("if")) {
    int arm = 0;
    if (routed) {
      insideStatement();
      emit(4);
      emit(127); // if (result i32)
      local(122);
      emit(0x42);
      arm = J.offset;
      emit(128);
      emit(128);
      emit(0);
      emit(83);
      emit(5);
      J.expressionBlocks++;
    }
    need('(');
    int armValue = J.route ? -1 : processorGuard(), outerExcluded = J.cpuExcluded;
    expression(255);
    need(')');
    truth();
    if (routed) {
      J.expressionBlocks--;
      emit(11);
      J.recordCalls = 0;
    }
    emit(4);
    emit(64);
    labelDepth(1);
    J.cpuExcluded = outerExcluded || armValue == 0;
    statement();
    if (arm && !J.err)
      patchCursor(arm);
    if (nameis("else")) {
      emit(5);
      J.cpuExcluded = outerExcluded || armValue == 1;
      statement();
    }
    J.cpuExcluded = outerExcluded;
    labelDepth(-1);
    emit(11);
  } else if (nameis("do")) {
    if (J.suspend) {
      bad();
      return;
    }
    int outer = J.brk, outerCont = J.cont;
    J.brk = 3;
    J.cont = 1;
    emit(2);
    emit(64);
    emit(3);
    emit(64);
    guard();
    emit(2);
    emit(64);
    J.labelDepth += 3;
    statement();
    J.labelDepth -= 3;
    emit(11);
    // Give the post-test its own offset so a key wait in the condition
    // resumes after the loop body, including any effects it had.
    if (routed) {
      J.statementStart = tokenPC(J.i);
      inputSites();
    }
    J.expressionBlocks += 2;
    if (!nameis("while"))
      bad();
    need('(');
    expression(255);
    need(')');
    need(';');
    truth();
    if (routed) {
      J.recordCalls = 0;
      integer(-1);
      setlocal(122);
    }
    branch(13, 0);
    J.expressionBlocks -= 2;
    emit(11);
    emit(11);
    J.brk = outer;
    J.cont = outerCont;
  } else if (graphicsFrameLoop() || graphicsCharStatement()) {
  } else if (nameis("try")) {
    // A normal path exits both blocks. Exceptions branch to the inner
    // block's end. Keep the task queue in sync on both exits.
    if (J.suspend) {
      bad();
      return;
    }
    int outer = J.handlerDepth;
    emit(2);
    emit(64);
    emit(2);
    emit(64);
    labelDepth(2);
    J.handlerDepth = J.labelDepth;
    // A resumable statement can replay its prologue more than once.
    // Those statements continue to use the structured blocks alone.
    int track = !J.ask && !J.route;
    if (track) pushHandler();
    statement();
    if (track) leaveHandlers(J.labelDepth-1);
    branch(12, 1);
    emit(11);
    if (track) {
      leaveHandlers(J.labelDepth-1);
      --J.handlerCount;
    }
    labelDepth(-1);
    J.handlerDepth = outer;
    if (!nameis("catch")) {
      bad();
      return;
    }
    integer(EXCEPT_ENTER);
    service(0);
    // A task termination unwinds through a try block without entering
    // its exception handler or continuing with the next statement.
    emit(0xa7);
    emit(4);
    emit(64);
    integer(0);
    leaveHandlers(0);
    releaseLocals();
    emit(15);
    emit(11);
    int outerCatch=J.catching;
    J.catching=J.labelDepth;
    statement();
    J.catching=outerCatch;
    integer(EXCEPT_LEAVE);
    service(0);
    drop();
    propagateException();
    emit(11);
    labelDepth(-1);
  } else if (is("while") || is("for")) {
    if (J.prologue && !J.keywait) {
      emit(11);
      J.prologue = 0;
    }
    int isfor = is("for");
    J.i++;
    need('(');
    if (isfor) {
      if (routed) {
        // Support waits in the loop body. The three for-header
        // expressions do not yet have separate resume offsets.
        int depth = 1;
        for (int j=J.i; depth && j<J.nt; j++) {
          depth += (J.t[j].k=='(') - (J.t[j].k==')');
          if (waitToken(j)) bad();
        }
        insideStatement();
        emit(69);
        emit(4);
        emit(64);
        J.expressionBlocks++;
      }
      if (K != ';') {
        do {
          expression(255);
          drop();
        } while (accept(','));
      }
      need(';');
      if (routed) {
        J.expressionBlocks--;
        emit(11);
      }
    }
    emit(2);
    emit(64);
    emit(3);
    emit(64);
    guard();
    J.expressionBlocks += 2;
    if (routed) {
      insideStatement();
      emit(4);
      emit(126);
      integer(1);
      emit(5);
      J.expressionBlocks++;
      if (!isfor) inputSites();
    }
    if (K != ';') {
      expression(255);
      truth();
      emit(173);
    } else
      integer(1);
    if (routed) {
      J.recordCalls = 0;
      J.expressionBlocks--;
      emit(11);
    }
    emit(80);
    emit(13);
    emit(1);
    J.expressionBlocks -= 2;
    if (isfor && J.tableLoop && J.ask && countedFor(J.statementStart-tokenPC(0))) {
      // After a successful test and before the body: on resume the
      // header is already inside this statement, so neither initializer
      // nor test can run twice, even when they have side effects.
      integer(LOOP_SLICE);
      integer(J.scope);
      integer(J.statementStart + 1);
      local(122);
      service(3);
      emit(0xa7);
      emit(4); emit(64);
      integer(0); emit(15);
      emit(11);
    }
    int inc = -1;
    if (isfor) {
      need(';');
      inc = J.i;
      int nesting = 0;
      while (!J.err && K && (K != ')' || nesting)) {
        if (K == '(')
          nesting++;
        if (K == ')')
          nesting--;
        J.i++;
      }
    }
    need(')');
    int outer = J.brk, outerCont = J.cont;
    J.brk = 3;
    J.cont = 1;
    emit(2);
    emit(64);
    J.labelDepth += 3;
    statement();
    J.labelDepth -= 3;
    emit(11);
    J.brk = outer;
    J.cont = outerCont;
    if (routed) {
      integer(-1);
      setlocal(122);
    }
    if (inc >= 0 && !J.err) {
      J.expressionBlocks += 2;
      int save = J.i;
      J.i = inc;
      if (K != ')') {
        do {
          expression(255);
          drop();
        } while (accept(','));
      }
      need(')');
      J.i = save;
      J.expressionBlocks -= 2;
    }
    emit(12);
    emit(0);
    emit(11);
    emit(11);
  } else if (!J.ask && peerNoEchoKey(J.i)) {
    J.i+=5;
    graphicsWaitKey();
  } else if (!aotActive && !J.ask && nameis("PressAKey")) {
    graphicsWaitKey();
  } else if (J.retryDrawing && !J.ask && !J.suspend && nameis("Yield")) {
    need(';');
    integer(0);
    emit(15);
  } else if (J.ask && !J.suspend && nameis("Yield")) {
    if (accept('(')) need(')');
    need(';');
    int index = findNative("Sleep");
    if (index < 0) { bad(); return; }
    integer(NATIVE_ID + index);
    integer(0);
    service(1);
    drop();
    suspendReturn();
  } else if ((is("Sleep") && !J.ask) || is("Yield") || (!aotActive && !J.ask && is("Refresh"))) {
    J.i++;
    if (!J.suspend || J.prologue) {
      bad();
      return;
    }
    integer(SUSPEND);
    int args = arguments();
    need(';');
    service(args);
    emit(15);
  } else if (nameis("return")) {
    if (K == ';')
      integer(0);
    else
      exprAs(J.returnType[J.scope]);
    need(';');
    leaveHandlers(0);
    releaseLocals();
    emit(15);
  } else if (J.scope && nameis("static")) {
    int ty = consumeType();
    char *name = declarator(&ty);
    if (!J.err)
      declarationList(ty, name, 1);
  } else if ((K == TK_NAME && type(TOK.s)) || (J.scope && (is("reg") || is("noreg")))) {
    int ty = consumeType();
    char *name = declarator(&ty);
    if (!J.err)
      declare(ty, name);
  } else if (K == TK_I64 && TOK.literalLen < 0) {
    // PrsStmt invokes PrsFunCall for a leading character literal. An
    // empty literal consumes the following expression as the argument.
    integer(PRINTCHAR);
    if (!TOK.v)
      J.i++;
    exprAs(2);
    need(';');
    // Keep the expression value available to prompt callers (e.g. a
    // character macro followed by arithmetic), without printing an ans.
    int yieldValue = J.level == 1 && !J.scope && !J.included && !jitDepth && !K;
    if (yieldValue) {
      setlocal(119);
      local(119);
    }
    service(1);
    drop();
    if (yieldValue) {
      local(119);
      emit(15);
    }
  } else if (K == TK_STR) {
    int packed = longFormatCall(0);
    if (!packed)
      integer(PRINT);
    if (TOK.literalLen == 1) {
      J.i++;
      expression(255);
    } else {
      integer(TOK.v);
      J.i++;
    }
    int n = 1;
    while (accept(',')) {
      expression(255);
      n++;
    }
    need(';');
    if (packed)
      vectorFormatCall(PRINT, n);
    else
      service(n);
    drop();
  } else {
    J.kind = 2;
    expression(255);
    while (accept(',')) {
      drop();
      expression(255);
    }
    need(';');
    // A final expression used as an unbraced loop body must fall through
    // to the increment and branch. Only a top-level value exits the module.
    if (!J.prefix && J.level == 1 && !J.scope && K == 0 && J.kind && !(jitDepth && nestedArgs[jitDepth] >= 0)) {
      J.result = J.kind == UINT64 || J.kind >= PTR ? 2 : J.kind;
      emit(15);
    } else
      drop();
  }
  if (wrapped && !J.err) {
    patchCursor(patch);
    labelDepth(-1);
    emit(11);
  }
  J.recordCalls = prevRecord;
  J.site = prevSite;
  J.statementStart = prevStart;
  J.level--;
}
// An extern class reserves its type number immediately. References through
// pointers can precede the definition, but an incomplete class has no width.
static int classSlot(int forward) {
  if (K != TK_NAME) {
    bad();
    return -1;
  }
  int i = J.ns - 1;
  while (i >= 0 && !equal(J.structs[i].name, TOK.s))
    i--;
  // A later complete class hides the old name. Keep its old slot alive
  // for earlier declarations, which still refer to the old layout.
  if (i < 0 || (!forward && J.structs[i].first >= 0)) {
    i = J.ns;
    if (J.ns >= ITEMS(J.structs)) {
      bad();
      return -1;
    }
    J.structs[i] = (Structure){.first = -1, .last = -1};
    StrCpy(J.structs[i].name, TOK.s);
    J.ns++;
  }
  J.i++;
  return i;
}
// Declaration assertions are evaluated in source order. The cursor and
// earlier class layouts are not available while the lexer reads the file.
static int layoutExpression(Structure *s,I64 *value) {
  J.layoutActive=s!=NULL;
  J.layoutOffset=s ? s->n : 0;
  int ok=extentExpr(255,value,0);
  J.layoutActive=0;
  return ok;
}
static void layoutAssertion(Structure *s) {
  I64 value;
  if (++J.layoutChecks>256 || !layoutExpression(s,&value)) bad();
  else if (!value) J.warnings++;
}
static void structure(int base,int wholeUnion) {
  int slot = classSlot(0);
  if (slot < 0) return;
  Structure *s = &J.structs[slot];
  s->base = base;
  // Class inheritance places the entire packed parent before the new
  // members. A scalar storage qualifier uses the separate base field.
  if (accept(':')) {
    int parent = K == TK_NAME ? type(TOK.s) : 0;
    if ((!isClass(parent) && !nativeRecord(parent)) ||
        parent == slot + CLASS_T || width(parent) <= 0) {
      bad();
      return;
    }
    s->parent = parent;
    J.i++;
  }
  need('{');
  s->n = s->parent ? width(s->parent) : 0;
  s->first = J.nf;
  // Anonymous union members share an offset and are visible through the
  // enclosing class. The largest packed member determines the next offset.
  int shared = wholeUnion, largest = s->n;
  while (!J.err && (K != '}' || (shared && !wholeUnion))) {
    if (accept(';')) continue;
    if (accept(LX_DECL_ASSERT)) {
      layoutAssertion(s);
      continue;
    }
    // V5.03 PrsVarLst sets the signed cursor. PrsClass adds the
    // largest prefix to the final size without rebasing member offsets.
    if (accept('$')) {
      need('=');
      I64 position;
      if (shared || !layoutExpression(s,&position) ||
          position < -16777216 || position > 16777216) {
        bad();
        return;
      }
      need(';');
      s->n = position;
      if (-s->n > s->negative) s->negative = -s->n;
      continue;
    }
    if (nameis("union")) {
      if (shared) { bad(); return; }
      need('{');
      shared = 1;
      largest = s->n;
      continue;
    }
    if (accept('}')) {
      accept(';'); // Anonymous union terminators are optional.
      s->n = largest;
      shared = 0;
      continue;
    }
    int ty = consumeType();
    do {
      if (J.nf >= ITEMS(J.fields) || (K != TK_NAME && K != '(')) {
        bad();
        return;
      }
      Field *f = &J.fields[J.nf++];
      char *fieldName = declarator(&ty);
      if (J.err)
        return;
      f->type = ty;
      f->offset = s->n;
      f->name = fieldName;
      // A U0 label names the current byte position. A trailing [0]
      // field decays to that address but contributes no inline storage.
      if (ty==1 && K=='[') { bad(); return; }
      if (ty!=1 && K=='[' && J.i+3<J.nt && J.t[J.i+1].k==TK_I64 &&
          !J.t[J.i+1].v && J.t[J.i+2].k==']') {
        if (J.t[J.i+3].k!=';' || J.i+4>=J.nt || J.t[J.i+4].k!='}' ||
            !width(ty)) { bad(); return; }
        J.i+=3;
        f->shape.rank=0;
        f->count=-1;
      } else f->count = arrayLength(ty, &f->shape);
      f->format = 0;
      if (nameis("format")) {
        f->format = TOK.v;
        need(TK_STR);
      }
      if (J.err) return;
      I64 n = (I64)width(ty) * (f->count ? f->count : 1);
      if (ty==1 || f->count<0) n=0;
      else if (n <= 0 || n > 16777216 - s->n - s->negative) {
        bad();
        return;
      }
      if (!shared)
        s->n += n;
      else if (s->n + n > largest)
        largest = s->n + n;
      if (!accept(','))
        break;
      ty = pointerType(ty & (PTR - 1));
    } while (!J.err);
    need(';');
  }
  need('}');
  s->last = J.nf;
  if (wholeUnion) s->n=largest;
  s->n += s->negative;
  if (s->n > 16777216 || (base && s->n != width(base))) {
    bad();
    return;
  }
  if (!J.err && !accept(';')) {
    // Adjacent top-level class definitions may omit the separator.
    if (is("class") || is("union")) return;
    if (J.included) {
      // "class C {...} obj;" is also the file-level declaration
      // "C obj;". Feed the type back into the usual declaration path so
      // resuming a read or timer never reallocates the shared object.
      J.i--;
      TOK.k = TK_NAME;
      TOK.s = s->name;
      return;
    }
    int ty = pointerType(slot + CLASS_T);
    char *name = TOK.s;
    need(TK_NAME);
    if (!J.err)
      declare(ty, name);
  }
}
// WinMgr invokes draw_it synchronously. A contended spin lock must give
// control back to the owner so the next frame can retry. Limit this to
// void, callback-only draw routines. A worker or any normally callable
// procedure keeps regular Yield, including its continuation and locals.
static int onlyDrawTarget(char *name, int start) {
  int target = 0;
  for (int j = start; j < J.nt; j++)
    if (J.t[j].k == TK_NAME && equal(J.t[j].s, name)) {
      if (j < 3 || J.t[j-1].k != '&' || J.t[j-2].k != '=' ||
          J.t[j-3].k != TK_NAME || !equal(J.t[j-3].s, "draw_it"))
        return 0;
      target = 1;
    }
  return target;
}
static int drawLockYield(int j, int submitted) {
  if (J.t[j+1].k != ';' || J.t[j-1].k != ')') return 0;
  // A CPU-zero JobQue callback runs synchronously. Keep testing its
  // completion flag in guest code. If still set, return to WinMgr just
  // as for a contended lock, instead of blocking the screen update.
  if (submitted && j>=4 && J.t[j-2].k==TK_NAME) {
    // The completion flag may be local or a field of a shared job
    // record. Only accept a read of a member chain here. Calls and
    // other expressions still require a resumable task.
    int k=j-2;
    while (k>=2 && (J.t[k-1].k==TK_ARROW || J.t[k-1].k=='.') &&
           J.t[k-2].k==TK_NAME) k-=2;
    if (k>=2 && J.t[k-1].k=='(' && J.t[k-2].k==TK_NAME &&
        equal(J.t[k-2].s,"while")) return 1;
  }
  int depth = 1, k = j-1;
  while (--k > 0 && depth) {
    depth += (J.t[k].k == ')') - (J.t[k].k == '(');
    if (!depth)
      return J.t[k-1].k == TK_NAME && equal(J.t[k-1].s, "while") &&
             J.t[k+1].k == TK_NAME && equal(J.t[k+1].s, "LBts") &&
             J.t[k+2].k == '(' && J.t[j-2].k == ')';
  }
  return 0;
}
static int deferredTarget(int j) {
  if (editorCallback(j) || leftActionAddress(j)) return 1;
  if(j>=5 && J.t[j-1].k=='&' && J.t[j-2].k==',' && J.t[j-4].k=='(' &&
     J.t[j-5].k==TK_NAME && equal(J.t[j-5].s,"CtrlAltCBSet"))return 1;
  return j >= 3 && J.t[j-1].k == '&' && J.t[j-2].k == '(' &&
         J.t[j-3].k == TK_NAME &&
         (equal(J.t[j-3].s, "Spawn") || equal(J.t[j-3].s, "SpawnQue"));
}
// Calls emitted before a definition need to know whether to save their
// statement cursor. The body may call a local helper whose own wait flag
// has not been computed yet. Index the remaining top-level procedures in
// this token window, then walk only the bodies reachable from the forward
// declaration. Use a bounded work list for mutually recursive procedures.
static int forwardWait(char *name) {
  int start=localBodyAt(name);
  if (!start) return 0;
  enum { BUCKETS = 1024 };
  struct { U16 ident, start, prior, visited; } body[JIT_SLOTS];
  U16 head[BUCKETS]={0}, work[JIT_SLOTS];
  _Static_assert(TOKEN_SLOTS < 65536 && JIT_SLOTS < 65536, "forward token indices");
  int n=0, depth=0, count=1;
  work[0]=start;
  for (int j=J.i;j<J.nt;j++) {
    if (J.t[j].k=='}' && depth) depth--;
    if (J.t[j].k!='{' || depth++ || j<3 || J.t[j-1].k!=')') continue;
    // Skip balanced parameter lists, including callback types.
    int k=j-2, nested=1;
    for (;k>=J.i && nested;k--)
      nested+=(J.t[k].k==')')-(J.t[k].k=='(');
    if (k<=0 || k<J.i || J.t[k].k!=TK_NAME || j==start ||
        (J.t[k-1].k!=TK_NAME && J.t[k-1].k!='*')) continue;
    if (++n==JIT_SLOTS) return 0;
    char *s=J.t[k].s;
    U32 bucket=((U8)s[0]*31+(U8)s[1])&(BUCKETS-1);
    body[n].ident=k;
    body[n].start=j;
    body[n].prior=head[bucket];
    body[n].visited=0;
    head[bucket]=n;
  }
  for (int i=0;i<count;i++) {
    depth=1;
    for (int j=work[i]+1;j<J.nt && depth;j++) {
      int k=J.t[j].k;
      depth+=(k=='{')-(k=='}');
      if (k!=TK_NAME || deferredTarget(j)) continue;
      if (waitToken(j) || equal(J.t[j].s,"Yield")) return 1;
      // A member or field named like a local is not a call to it.
      if (J.t[j-1].k==TK_ARROW || J.t[j-1].k=='.') continue;
      char *s=J.t[j].s;
      U32 bucket=((U8)s[0]*31+(U8)s[1])&(BUCKETS-1);
      for (int b=head[bucket];b;b=body[b].prior)
        if (equal(s,J.t[body[b].ident].s)) {
          if (!body[b].visited) {
            body[b].visited=1;
            work[count++]=body[b].start;
          }
          break;
        }
    }
  }
  return 0;
}
// An explicit prototype reserves the Wasm table index. Subsequent calls
// and function pointers use it even before the implementation is emitted.
// Keep J.scope as the actual body id, independent of the last reservation.
// An extern in a previous lexical window may have had only its linked
// definition available. If its source appears here, bind calls in this
// window to that definition, including calls preceding the body. Earlier
// windows are already lowered and retain the linked calling convention.
static void restoreLocalPrototypes(void) {
  if (J.err || !J.tokenBase || !J.nExtern || J.i || J.afterDefines ||
      aotActive || jitDepth || !J.included) return;
  // Avoid scanning the token stream once per declaration. Only look up
  // names followed by a balanced parameter list and a body.
  int depth=0;
  for (int i=1;i<J.nt && !J.err;i++) {
    if (J.t[i].k=='}' && depth) depth--;
    if (J.t[i].k!='{' || depth++ || i<4 || J.t[i-1].k!=')') continue;
    int j=i-2,n=1;
    for (;j>0 && n;j--) n+=(J.t[j].k==')')-(J.t[j].k=='(');
    if (j<=0 || J.t[j].k!=TK_NAME ||
        (J.t[j-1].k!=TK_NAME && J.t[j-1].k!='*')) continue;
    char *name=J.t[j].s;
    BoundExtern *b=boundExtern(name);
    if (!b || !b->result || lookup(J.functions,J.nfunc,name)) continue;
    // A procedure already reached in declaration order needs no change.
    // Retain existing typed extern addresses for persistent callbacks
    // such as the two editor actions installed by DocTerm.
    int call=0;
    for (int k=1;k<j;k++) {
      if (J.t[k].k!=TK_NAME || J.t[k+1].k!='(' || !equal(J.t[k].s,name)) continue;
      int before=J.t[k-1].k;
      if (before=='.' || before==TK_ARROW || before=='&' ||
          (before==TK_NAME && !equal(J.t[k-1].s,"return"))) continue;
      call=1;
      break;
    }
    if (!call) continue;
    if (J.nfunc>=JIT_SLOTS-1) { bad(); return; }
    Sym *f=J.functions+J.nfunc++;
    int slot=f->id=J.nfunc;
    StrCpy(f->name,name);
    f->type=b->signature;
    J.returnType[slot]=b->result;
    J.defaultMask[slot]=b->mask;
    J.fieldMask[slot]=b->fieldMask;
    J.lastClassMask[slot]=b->lastClass;
    memcpy(J.paramType[slot],b->params,sizeof b->params);
    memcpy(J.defaults[slot],b->values,sizeof b->values);
    if (forwardWait(name)) J.waits[slot]=1;
  }
}
static void procedure(char *name, int ty, int external) {
  int origin=J.i>=2 ? J.t[J.i-2].literalLen : 0;
  Sym *f = lookup(J.functions, J.nfunc, name);
  int forward = f && !J.length[f->id];
  if (forward) {
    if (!localPrototypeType(J.returnType[f->id],ty) &&
        !samePackedType(J.returnType[f->id],ty)) {
      bad();
      return;
    }
    J.returnType[f->id]=ty;
  } else {
    if (J.nfunc >= JIT_SLOTS-1) {
      bad();
      return;
    }
    f = &J.functions[J.nfunc++];
    StrCpy(f->name, name);
    f->id = J.nfunc;
    J.returnType[f->id] = ty;
  }
  J.scope = f->id;
  J.ask = 0;
  J.local = 0;
  int variadic = 0;
  if (K != ')')
    do {
      if (K == TK_RANGE && TOK.v == 3) {
        J.i++;
        variadic = ARG_VARIADIC;
        break;
      }
      int t = consumeType();
      if (J.local >= 16) {
        bad();
        return;
      }
      // HolyC accepts unnamed formal parameters, including callback arguments.
      char *arg = K == ',' || K == ')' ? "" : declarator(&t);
      if (J.err)
        return;
      if (forward && !localPrototypeType(J.paramType[f->id][J.local],t) &&
          !samePackedType(J.paramType[f->id][J.local],t)) {
        bad();
        return;
      }
      J.paramType[f->id][J.local] = t;
      symbol(arg, t);
      if (J.local)
        J.locals[J.local - 1].id = J.local - 1;
      if (accept('='))
        defaultArgument(f->id, J.local - 1);
    } while (accept(',') || accept(';'));
  need(')');
  int signature = J.local | (ty == 1 ? ARG_VOID : 0) | variadic;
  if (forward && f->type != signature) {
    bad();
    return;
  }
  f->type = signature;
  if (!external && J.nImports) {
    SourceImport *decl=sourceImport(name);
    if (decl && !decl->target && decl->native>=0 &&
        externParameters(f,nativeDecls+decl->native)!=1) { bad(); return; }
  }
  if (external || K == ';') {
    need(';');
    if (!J.err && external && !forward && !aotActive)
      bindExtern(f);
    if (!J.err && f->id && !forward && !aotActive && !jitDepth && forwardWait(name))
      J.waits[f->id]=1;
    J.scope = J.local = 0;
    J.ask = J.mainWait;
    return;
  }
  // Preserve the identity of each compiled definition even when lexing
  // later includes reuses the original token and source storage.
  for (int k=0;k<ITEMS(startupHooks);k++)
    if (origin==-startupHooks[k].owner && equal(name,startupHooks[k].name))
      J.startupHookSlots[k]=f->id;
  if (variadic) {
    if (lookup(J.locals, J.local, "argc") || lookup(J.locals, J.local, "argv")) {
      bad();
      return;
    }
    symbol("argc", 2);
    J.locals[J.local - 1].id = J.local - 1;
    symbol("argv", PTR + 2);
    J.locals[J.local - 1].id = J.local - 1;
  }
  J.mainpos = J.offset;
  J.offset = J.funpos;
  J.out = J.body;
  J.start[f->id] = J.offset;
  if(probeIncludes && J.included && !aotActive)traceProcedure(f->name,TOK.start);
  if (needsVector(f->type))
    unpackArguments(f->type);
  // A frame procedure keeps its locals in the per-compilation store.
  J.retryDrawing = !aotActive && ty == 1 && J.local == 2 && onlyDrawTarget(name, J.i);
  int whileLoop = 0, earlyRefresh = 0, spawned = 0, submitted = 0;
  int largeTable = 0, nFor = 0;
  int depth = 0, timer = 0, frameLoop = 0, scans = 0, yields = 0, forLoop = 0, protectedBlock = 0;
  for (int j = J.i; j < J.nt; j++) {
    if (J.t[j].k == '{')
      depth++;
    if (J.t[j].k == '}' && !--depth)
      break;
    if (J.t[j].k == TK_NAME) {
      // GrMath delegates to the caller's plotting callback. Only the
      // caller knows whether that callback can suspend. Record which
      // formal is passed to the plotting boundary, not an assumed ABI.
      if (aotActive && equal(J.t[j].s,"PortPlot") && j+3<J.nt &&
          J.t[j+1].k=='(' && J.t[j+2].k==TK_NAME && J.t[j+3].k==',') {
        Sym *arg=lookup(J.locals,J.local,J.t[j+2].s);
        if (arg && callbackType(arg->type) && (arg->type&7)==4)
          J.visitorArg=arg->id+1;
      }
      if (peerNoEchoKey(j)) { J.suspend = J.keywait = 1; continue; }
      if (equal(J.t[j].s, "try")) protectedBlock = 1;
      if (equal(J.t[j].s, "ScanChar")) scans = 1;
      if (equal(J.t[j].s, "for")) {
        forLoop = 1;
        nFor += countedFor(j);
      }
      if (!aotActive && !jitDepth && J.included && ty == 1 && !largeTable &&
          j+1 < J.nt && J.t[j+1].k == '[') {
        Sym *table = lookup(env->vars, env->count, J.t[j].s);
        if (table && table->shape.rank > 1 && table->count >= 262144)
          largeTable = 1;
      }
      if (equal(J.t[j].s, "while")) whileLoop = 1;
      // A refresh before a later traversal cannot reuse the traversal
      // as the graphics frame loop. Run the regular saved continuation
      // to let the linked Refresh finish before drawing any points.
      if (!whileLoop && equal(J.t[j].s, "Refresh")) earlyRefresh = 1;
      if (equal(J.t[j].s, "JobQue") && J.t[j+1].k == '(') submitted = 1;
      if (!aotActive && !forward && ty==1 && submitted && equal(J.t[j].s,"JobResGet")) {
        // A paint-only helper can join an already completed CPU zero
        // submission. The service verifies JOBf_DONE before dispatch.
        if (!J.retryDrawing) J.retryDrawing=graphicsDrawHelper(name);
        if (J.retryDrawing) continue;
      }
      if (equal(J.t[j].s, "Yield") && drawLockYield(j,submitted)) {
        if (!aotActive && ty == 1 && !forward && !J.retryDrawing)
          J.retryDrawing = graphicsDrawHelper(name);
        if (J.retryDrawing)
          continue;
      }
      if (equal(J.t[j].s, "Yield")) yields = 1;
      if (timerFunction(J.t[j].s) || equal(J.t[j].s, "Yield")) timer = 1;
      if (!aotActive && (equal(J.t[j].s, "ScanChar") || equal(J.t[j].s, "Refresh")))
        frameLoop = J.suspend = 1;
      if (!aotActive && equal(J.t[j].s, "PressAKey")) {
        if(compilingPeerInput)J.ask=1;
        else J.suspend = J.keywait = 1;
      }
    }
    if (J.t[j].k == TK_NAME && !deferredTarget(j)) {
      Sym *callee = lookup(J.functions, J.nfunc, J.t[j].s);
      // A nested compile must dispatch to its completed local procedure.
      // A waiting linked homonym (e.g. interactive KCfgAddDev) does not
      // impose its continuation on a synchronous, locally compiled body.
      if (jitDepth && callee && J.length[callee->id]) {
        if (J.waits[callee->id]) J.ask=1;
        continue;
      }
      if (suspendingFormal(j) || waitingDefault(J.t[j].s) || equal(J.t[j].s, "YorN") || (inputFunction(J.t[j].s) || mayPause(J.t[j].s)) ||
          (callee && J.waits[callee->id]))
        J.ask = 1;
    }
  }
  // Message and line reads use the ordinary continuation. A trailing
  // PressAKey can use the same protocol through its linked GetChar call.
  // Reserve the graphics-specific frame loop for drawing-only procedures.
  // When a frame loop calls a blocking procedure, let the normal
  // continuation run the linked WinMgr.Refresh and its Sleep(1) calls.
  // A single frame prologue cannot resume several nested loops.
  // Sleep mixed with Refresh, finite loops and Yield need their
  // statement cursor restored (including the loop update and cleanup).
  // A worker owns its own continuation. It cannot use the foreground
  // frame-loop state. Refresh outside a loop is also an ordinary wait.
  // Carry nested large-table traversals in the ordinary resumable
  // calling convention. Tiny loops and drawing callbacks remain direct.
  J.tableLoop = largeTable && nFor > 1 && !J.retryDrawing && !frameLoop;
  if (J.tableLoop) J.ask = 1;
  if (frameLoop && !J.keywait)
    for (int j = 3; j < J.nt && !spawned; j++)
      spawned = deferredTarget(j) && J.t[j].k == TK_NAME && equal(J.t[j].s, name);
  if (frameLoop && !J.keywait && (spawned || (!scans && (forLoop || timer || earlyRefresh || !whileLoop)) || (scans && timer && !whileLoop) || yields))
    J.ask = 1;
  if (J.ask && frameLoop && !J.keywait)
    J.suspend = 0;
  if (!aotActive && protectedBlock && J.keywait && !frameLoop) J.ask = 1;
  if (J.ask && J.keywait && !frameLoop)
    J.suspend = J.keywait = 0;
  if (timer && !J.suspend) J.ask = 1;
  if (aotActive) {
    if (suspends(aotSymbol)) J.ask=1;
    if (J.ask) J.visitorArg=0;
    if (J.visitorArg) J.ask=1;
    // These primitive operations already save a partially entered line,
    // forward a pending key read or book the wakeup at the service boundary.
    if (inputFunction(name) || timerFunction(name)) J.ask=0;
  }
  // A body outside the prototype's token window cannot retroactively
  // add resume sites. Reject a missed wait before instantiating Wasm.
  if (forward && (J.suspend || (J.ask && !J.waits[f->id]))) {
    bad();
    return;
  }
  if (forward && J.waits[f->id]) J.ask=1;
  J.keyWaits[f->id] = J.keywait;
  if ((aotActive || (jitDepth && !(jitDepth==1 && compilingPeerFrame))) && J.suspend) {
    bad();
    return;
  }
  if (J.ask) {
    J.waits[f->id] = 1;
    memset(J.pausedLocals[f->id],0,sizeof J.pausedLocals[f->id]);
    if (J.suspend) {
      bad();
      return;
    }
    integer(INPUT_PC);
    integer(f->id);
    service(1);
    setlocal(122);
    // Formal values may be modified before the wait. Restore the live
    // parameter slots on resume instead of overwriting them with arguments.
    local(122);
    integer(-1);
    emit(81);
    emit(4);
    emit(64);
    for(int j=0; j<J.local; j++) {
      J.locals[j].id = 8192 + J.scope*120+j;
      local(j);
      storevar(J.locals[j].id);
    }
  }
  // Parameters whose address is taken need an addressable guest slot.
  // Save the incoming value in its original type before replacing the local.
  // Initialize these only on first entry, like the other saved arguments.
  for (int j = 0; j < J.local && !J.suspend; j++) {
    Sym *param = J.locals + j;
    int nested = 0;
    for (int k = J.i; k + 1 < J.nt; k++) {
      if (J.t[k].k == '{')
        nested++;
      if (J.t[k].k == '}' && !--nested)
        break;
      if ((J.t[k].k == '&' && J.t[k + 1].k == TK_NAME && equal(J.t[k + 1].s, param->name)) ||
          (J.t[k + 1].k == '.' && J.t[k].k == TK_NAME && equal(J.t[k].s, param->name))) {
        int w = width(param->type);
        if (!w || w > 8) {
          bad();
          return;
        }
        param->boxed = 1;
        newLocal(w, 1, j);
        setlocal(120);
        integer(MEM_UPDATE);
        local(120);
        integer(signedWidth(param->type));
        local(j);
        integer('=');
        service(4);
        drop();
        local(120);
        storevar(param->id);
        break;
      }
    }
  }
  if (J.ask)
    emit(11);
  guard();
  if (J.suspend) {
    integer(CONTINUE_FRAME);
    service(0);
    emit(80);
    emit(4);
    emit(64);
    J.prologue = 1;
  }
  beginRoutes();
  block();
  endRoutes();
  if (J.prologue)
    bad();
  releaseLocals();
  J.tableLoop = J.retryDrawing = J.suspend = J.ask = J.keywait = 0;
  integer(0);
  emit(11);
  J.length[f->id] = J.offset - J.funpos;
  // The two primitive input reads request a browser event and return.
  // A local caller needs the same suspension check as an AOT caller.
  if (origin==-MESSAGE_UNIT && (equal(name,"GetKey") || equal(name,"GetMsg")))
    J.waits[f->id]=1;
  J.funpos = J.offset;
  J.offset = J.mainpos;
  J.out = J.main;
  J.scope = 0;
  J.ask = J.mainWait;
  J.local = 0;
}
static void bytes(U8 *s, int n) {
  memcpy(code + pos, s, n);
  pos += n;
}
static void lenfix(int at) {
  int n = pos - at - 5;
  for (int k = 0; k < 5; k++, n >>= 7)
    code[at + k] = (n & 127) | (k < 4 ? 128 : 0);
}
static void part(int n) {
  code[pos++] = n;
  pos += 5;
}
static int body(U8 *p, int n) {
  int at = pos;
  pos += 5;
  code[pos++] = 1;
  code[pos++] = 120 + J.trackCarry;
  code[pos++] = 126;
  if (p == J.main && !J.objectModule) {
    int prefix = callbackPrelude();
    if (prefix)
      bytes(J.body + J.funpos, prefix);
  }
  // AOT locations are fixed by link.cjs after call indices are widened.
  for (int i = 0; !aotActive && i < J.siteCount; i++) {
    U32 delta = (U32)J.sites[i].addr - (U32)p;
    if (n < 6 || delta > (U32)n - 6) continue;
    U8 *ins = p + delta;
    if (ins[0] != 0x42 || ins[1] != 0x80 || ins[2] != 0x80 ||
        ins[3] != 0x80 || ins[4] != 0x80 || ins[5] != 0) continue;
    U32 address = pos + delta;
    for (int b = 1; b <= 4; b++, address >>= 7)
      ins[b] = 128 | (address & 127);
    ins[5] = address;
  }
  int first=pos;
  bytes(p, n);
  lenfix(at);
  return first;
}
#include "registrydecl.h"
static int compilingFile;
static int pfLoadClasses(Environment *);
// Reset state for each distinct compiler activation. IR emission takes
// its operands from CIntermediateCode, so it does not need the lexer's
// token arena. Clear the lookahead sentinel even in that case. Bytecode
// and resumed rows are written before use, including every new row in
// procedure(). Clear slot zero for the module entry.
static void resetProgram(int withTokens) {
  int first=withTokens ? 0 : __builtin_offsetof(__typeof__(J),spellingSlots);
  int end=__builtin_offsetof(__typeof__(J),pausedLocals)+sizeof J.pausedLocals[0];
  int tail=__builtin_offsetof(__typeof__(J),out);
  if (!withTokens) memset(J.t,0,16*sizeof *J.t);
  memset((U8 *)&J+first,0,end-first);
  memset((U8 *)&J+tail,0,sizeof J-tail);
}
static void beginProgram(char *src) {
  if (compilerSealed) __builtin_trap();
  compilerBegins++;
  resetProgram(1);
  memset(J.cursor, 255, sizeof J.cursor);
  J.out = J.main;
  U32 *d = cmp.binary_ops;
#include "operators.inc"
  d[96] = cmp.lex_ops[96];
  J.definitionsOnly = 1;
  J.included = compilingFile;
  J.fileBase = J.included && env ? env->count : 0;
  // A source include must establish its own complete AOT dependencies.
  if (!aotActive && !J.included && env) {
    J.libraryUnits = env->libraryUnits;
    if (!pfLoadClasses(env)) bad();
  }
  tokens(src);
}
static int profileRunning;
#include "reportcompile.h"
static int programModule(void);
static void recordDefinitions(int first,int end,char *name);
static int dimensionBoundary(int start);
static int definitionBoundary(int first);
static void resolveDefinitions(void);
static void lowerStatements(void) {
  // Select one index layout before any code is emitted, including a
  // streamed prefix. Keep short commands, object files, AOT bodies and
  // extended callers in their existing layout. A header-only first
  // window may precede all of MakeGr. Reserve short adapters at the
  // first streamed boundary, before any indices become observable.
  if (!J.err && !aotActive && !J.objectModule && !jitDepth && J.included &&
      !J.tokenBase && !J.afterDefines && !J.loadedFrom && !J.nfunc &&
      !J.offset && J.sourceEnd>=65536 && J.nt>=4096) {
    int loops=0;
    for(int i=0;i<J.nt;i++)
      if (J.t[i].k==TK_NAME &&
          (equal(J.t[i].s,"for") || equal(J.t[i].s,"while"))) loops++;
    if(J.prefix || loops>=4)J.serviceAdapters=ADAPT_COUNT;
  }
  if (!J.err && !J.afterDefines) preprocess();
  if (!J.err && !J.afterDefines) foldLayoutAssertions();
  if (!J.err && !J.afterDefines) reportCalls();
  if (!J.err && !J.afterDefines) graphicsTopLevel();
  restoreLocalPrototypes();
  if (!J.err && streamReady && !jitDepth && !aotActive) resolveDefinitions();
  J.afterDefines=0;
  // Source-loaded procedures can wait for input even when the caller
  // has not yet selected a file. Reserve its continuation at compile time.
  if (!J.err && streamReady && !jitDepth && !aotActive) {
    int load=0, invoke=0;
    for (int i=0;i<J.nt;i++) if (J.t[i].k==TK_NAME) {
      if (equal(J.t[i].s,"ExeFile")) load=1;
      if (equal(J.t[i].s,"Call")) invoke=1;
    }
    J.loadCalls|=load && invoke;
  }
  if (!J.err)
    for (int i = 0; i < J.nt; i++)
      if (J.t[i].k == TK_NAME && equal(J.t[i].s, "Carry")) {
        J.trackCarry = 1;
        break;
      }
  if (!J.err && !aotActive && (!jitDepth || (jitDepth==1 && (compilingPeerInput || compilingPeerFrame==2))) && !J.suspend && !J.mainWait) {
    int frameLoop = 0, yields = 0, refresh = 0, forLoop = 0, whileLoop = 0;
    for (int i = 0; i < J.nt; i++)
      if (J.t[i].k == TK_NAME) {
        if (equal(J.t[i].s, "ScanChar")) frameLoop = 1;
        if (equal(J.t[i].s, "Yield")) yields = 1;
        if (equal(J.t[i].s, "Refresh")) refresh = 1;
        if (equal(J.t[i].s, "for")) forLoop = 1;
        if (equal(J.t[i].s, "while")) whileLoop = 1;
      }
    for (int i = 0; i < J.nt; i++) {
      if (J.t[i].k == TK_NAME && !deferredTarget(i) && (yields || (!frameLoop && (timerFunction(J.t[i].s) || (refresh && (forLoop || !whileLoop)))) || inputFunction(J.t[i].s) || mayPause(J.t[i].s) || equal(J.t[i].s, "YorN") || equal(J.t[i].s, "PressAKey"))) {
        J.mainWait = J.ask = 1;
        break;
      }
    }
  }
  // Fetch the destructive resume cursor once. If an early window has
  // no waits, skip it as a whole on return from a later window's wait.
  // A deferred-definition stage starts a new main body even if it
  // inherits procedure code lowered in previous token windows.
  if ((!J.tokenBase || J.stages) && (J.prefix || J.mainWait)) {
    integer(INPUT_PC);
    integer(0);
    service(1);
    setlocal(122);
  }
  int oncePrefix=J.prefix && !J.mainWait;
  if (oncePrefix) {
    local(122);
    integer(J.tokenBase+J.prefix);
    emit(83);
    emit(4);
    emit(64);
  }
  int segment=J.i;
  while (!J.err && K) {
    if (J.i>segment && dimensionBoundary(J.i)) {
      J.afterDefines=1;
      break;
    }
    if (!aotActive && J.included && is("RegExe")) registryDeclarations();
    nameis("public");
    if (is("argpop") && J.t[J.i+1].literalLen==-2) J.i++;
    if (parseImport()) continue;
    int external = nameis("extern");
    if (external && nameis("class")) {
      classSlot(1);
      need(';');
      continue;
    }
    if (external && !(K == TK_NAME && type(TOK.s))) {
      bad();
      break;
    }
    if (accept(LX_DECL_ASSERT))
      layoutAssertion(NULL);
    else if (is("class") || is("union")) {
      int wholeUnion=is("union");
      J.i++;
      structure(0,wholeUnion);
    } else if (K == TK_NAME && J.t[J.i + 1].k == TK_NAME &&
               (equal(J.t[J.i + 1].s, "class") || equal(J.t[J.i + 1].s, "union"))) {
      int base = consumeType();
      if (base != 2 && (base < UINT8 || base > UINT64)) {
        bad();
        break;
      }
      int wholeUnion=is("union");
      need(TK_NAME);
      structure(base,wholeUnion);
    } else if (K == TK_NAME && type(TOK.s)) {
      int declarationStart = J.i;
      int ty = consumeType();
      char *name = declarator(&ty);
      if (J.err)
        break;
      if (accept('(')) {
        procedure(name, ty, external);
        if (streamReady && !aotActive && !jitDepth && !J.err)
          recordDefinitions(declarationStart,J.i,name);
      } else if (external) {
        // Plain extern records resolve to actual guest storage. Do not
        // introduce an unallocated variable or coerce mismatched layouts.
        int rec=findGuestRecord(name);
        if (rec<0 || guestRecords[rec].count || !externMatch(ty,guestRecords[rec].type))
          bad();
        need(';');
      } else {
        J.definitionsOnly = 0;
        // The top-level entry is also the frame continuation. Included
        // globals and their initializers belong to the first invocation.
        int once = J.included && !J.prologue && !aotActive && !jitDepth;
        if (once) {
          integer(CONTINUE_FRAME);
          service(0);
          emit(80);
          emit(4);
          emit(64);
        }
        if (J.mainWait) {
          J.i = declarationStart;
          statement();
        } else
          declare(ty, name);
        if (once)
          emit(11);
      }
    } else {
      J.definitionsOnly = 0;
      int start=J.i;
      statement();
      if (definitionBoundary(start)) {
        J.afterDefines=1;
        break;
      }
    }
  }
  if (oncePrefix) emit(11);
}

// Compile an immutable prefix while retaining the unfinished leaf. No
// program is linked or run here. Names, literal bytes, procedure bodies,
// extern bindings, globals and locations stay in the same activation.
static void lowerPrefix(int count) {
  int tail=J.nt-count;
  if (count<=0 || tail<0 || J.tokenBase+count>524288 || J.i || J.afterDefines) {
    bad();
    return;
  }
  Token look[16];
  memcpy(look,J.t+count,sizeof look);
  memset(J.t+count,0,sizeof look);
  J.t[count].start=look[0].start;
  J.nt=J.prefix=count;
  lowerStatements();
  // Deferred definitions refer back to token spans. Refuse to reclaim
  // one, or to interrupt an animation control block before its close.
  if (!J.err && (J.afterDefines || J.suspend || J.i!=J.nt)) bad();
  for (int j=1;j<=J.nfunc && !J.err;j++)
    for (int w=0;w<ITEMS(J.defineCalls[j].bits);w++)
      if (J.defineCalls[j].bits[w]) bad();
  if (J.err) return;
  memcpy(J.t+count,look,sizeof look);
  for (int j=0;j<tail;j++) J.t[j]=J.t[count+j];
  memset(J.t+tail,0,(count+16)*sizeof(Token));
  memset(J.resolved,0,sizeof J.resolved);
  J.tokenBase+=count;
  J.nt=tail;
  J.prefix=J.i=0;
}

static int finishProgram(void) {
  if (compilerSealed) __builtin_trap();
  compilerFinishes++;
  lowerStatements();
  // No unresolved prototypes may become empty Wasm bodies.
  for (int j = 1; j <= J.nfunc && !J.err; j++)
    if (!J.length[j]) {
      char *name=J.functions[j-1].name;
      SourceImport *decl=sourceImport(name);
      if (decl && !decl->target && decl->native>=0) {
        printColor(4,"Unavailable or incompatible HolyC import ");
        printColor(4,name);
        RawPutChar(10);
      }
      bad();
    }
  if (J.err)
    return 0;
  if (jitDepth && nestedArgs[jitDepth] >= 0) {
    if (!J.nfunc) {
      bad();
      return 0;
    }
    Sym *last = J.functions + J.nfunc - 1;
    int count = nestedArgs[jitDepth], n = last->type & ARG_COUNT_MASK;
    int variadic = last->type & ARG_VARIADIC;
    if ((count > n && !variadic) || J.waits[last->id]) {
      bad();
      return 0;
    }
    for (int j = 0; j < n; j++) {
      if (j < count)
        integer(nestedValues[jitDepth][j]);
      else if (J.defaultMask[last->id] & (1 << j))
        emitDefault(J.defaults[last->id][j],J.fieldMask[last->id]&(1<<j));
      else {
        bad();
        return 0;
      }
    }
    if (needsVector(last->type)) {
      for (int j = n; j < count; j++)
        integer(nestedValues[jitDepth][j]);
      packArguments(n, variadic, count > n ? count - n : 0, 0);
      n = 1;
    }
    while (n++ < 7)
      integer(0);
    call(last->id);
    if (needsVector(last->type))
      releaseArguments();
    J.result = J.returnType[last->id] == REAL_T ? RT_F64 : last->type & ARG_VOID ? 0 : 2;
  } else
    integer(0);
  emit(11);
  return programModule();
}
static void unitGlobals(void);
static void unitOffset(int i,int first);
static U32 unitPrefixBytes;
static U8 unitPrefix[64];
// The remaining 32 KiB cover sections, table, exports, locals, and
// fixed-width body lengths, including object-module metadata.
_Static_assert(sizeof code>=sizeof jitFrames[0].body+sizeof jitFrames[0].main+
               32*1024,"module assembly space");
static void moduleIndex(U32 i) { leb(i,0); }
// All imports still use (seven i64) -> i64. Each short adapter takes
// the service number and its live arguments, pads once with zeroes, and
// forwards to that import. Type 0 remains the public module signature.
static void adapterTypes(U8 *hdr,int length) {
  int count=ADAPT_ARGS;
  bytes(hdr,8);
  int at=pos+1;
  part(1);
  code[pos++]=count+1;
  bytes(hdr+11,11);
  for (int n=1;n<=count;n++) {
    code[pos++]=0x60;
    code[pos++]=n;
    for(int j=0;j<n;j++)code[pos++]=0x7e;
    code[pos++]=1;
    code[pos++]=0x7e;
  }
  lenfix(at);
  bytes(hdr+22,length-22);
}
static int adapterType(int i) {
  if (i<=ADAPT_ARGS)return i;
  if (i==ADAPT_SET)return 2;
  if (i==ADAPT_UPDATE || i==ADAPT_INDEX)return 4;
  if (i==ADAPT_STEP)return 5;
  return 1; // GET and width-specific reads
}
static void adapterBodies(void) {
  if (!J.serviceAdapters)return;
  for(int n=1;n<=ADAPT_ARGS;n++) {
    code[pos++]=18;
    code[pos++]=0;
    for (int j=0;j<7;j++) {
      code[pos++]=j<n ? 0x20 : 0x42; // local.get or i64.const
      code[pos++]=j<n ? j : 0;
    }
    code[pos++]=0x10;code[pos++]=0;
    code[pos++]=0x0b;
  }
  for(int i=ADAPT_GET;i<=J.serviceAdapters;i++) {
    int at=pos++, n=adapterType(i);
    code[pos++]=0;
    code[pos++]=0x42;
    leb(i==ADAPT_GET ? GET : i==ADAPT_SET ? SET : i==ADAPT_INDEX ? MEM_INDEX :
        i>=ADAPT_READ ? MEM_READ : MEM_UPDATE,1);
    for(int j=0;j<n;j++) {
      code[pos++]=0x20;
      code[pos++]=i==ADAPT_SET ? 1-j : j;
    }
    if (i>=ADAPT_READ) {
      code[pos++]=0x42;
      leb(readWidths[i-ADAPT_READ],1);
      n++;
    }
    while(n++<6) {
      code[pos++]=0x42;
      code[pos++]=0;
    }
    code[pos++]=0x10;code[pos++]=0;
    code[pos++]=0x0b;
    code[at]=pos-at-1;
  }
}
static int programModule(void) {
  U8 hdr[] = {0,   97,  115, 109, 1,   0, 0, 0, 1, 12,  1, 96,  7,   126, 126, 126, 126,
              126, 126, 126, 1,   126, 2, 9, 1, 1, 'h', 3, 's', 'v', 'c', 0,   0};
  pos = 0;
  if (J.objectModule) {
    if (unitPrefixBytes != sizeof hdr) return 0;
    bytes(unitPrefix, unitPrefixBytes);
  } else if (J.serviceAdapters)adapterTypes(hdr,sizeof hdr);
  else bytes(hdr, sizeof hdr);
  int at = pos + 1;
  int entry=J.nfunc+J.serviceAdapters+1;
  part(3);
  moduleIndex(entry);
  for(int i=1;i<=J.serviceAdapters;i++) code[pos++]=adapterType(i);
  for (int j = 0; j <= J.nfunc; j++)
    code[pos++] = 0;
  lenfix(at);
  if (!aotActive && !J.objectModule && J.nfunc) {
    U8 table[] = {4, 4+(J.nfunc>=127), 1, 0x70, 0};
    bytes(table, sizeof table);
    moduleIndex(J.nfunc+1);
  }
  if (J.objectModule) {
    unitGlobals();
    // CmpBuf exports each HolyC routine by name alongside the common
    // entry point. Its calls are direct, so no callback table is needed.
    at = pos+1;
    part(7);
    int count=1;
    for (int i=1;i<=J.nfunc;i++)
      if (J.functions[i].name[0] && !equal(J.functions[i].name,"f")) count++;
    moduleIndex(count);
    code[pos++] = 1; code[pos++] = 'f'; code[pos++] = 0; moduleIndex(J.nfunc+1);
    for (int i=1; i<=J.nfunc; i++) {
      char *name = J.functions[i].name;
      if (!*name || equal(name,"f")) continue;
      int n = StrLen(name);
      code[pos++] = n;
      bytes((U8 *)name,n);
      code[pos++] = 0;
      moduleIndex(i);
    }
    lenfix(at);
  } else {
    U8 ex[] = {7, 5+(entry>=128), 1, 1, 'f', 0};
    bytes(ex, sizeof ex);
    moduleIndex(entry);
  }
  if (!aotActive && !J.objectModule && J.nfunc) {
    // One active segment at offset 1. The vector count and every
    // index >=128 require a second byte, including the length itself
    // once the segment grows beyond 127 bytes.
    code[pos++] = 9;
    int high=entry>128 ? entry-128 : 0;
    moduleIndex(6+J.nfunc+(J.nfunc>=128)+high);
    U8 elements[] = {1, 0, 0x41, 1, 0x0b};
    bytes(elements,sizeof elements);
    moduleIndex(J.nfunc);
    for (int i=1;i<=J.nfunc;i++) moduleIndex(i+J.serviceAdapters);
  }
  at = pos + 1;
  part(10);
  moduleIndex(entry);
  adapterBodies();
  for (int j = 1; j <= J.nfunc; j++) {
    int first=body(J.body + J.start[j], J.length[j]);
    if (J.objectModule) unitOffset(j,first);
  }
  body(J.main, J.offset);
  lenfix(at);
  return J.err ? 0 : pos;
}
// The V5.03 CKCfg is a packed record with five owning pointers followed
// by ten option bytes and six byte fields. A project may span several
// #exe blocks. Its last block normally calls KCfgDel. Reclaim an intact
// record if an earlier include failed instead.
enum { KCFG_POINTER_BYTES=5*8, KCFG_BYTES=KCFG_POINTER_BYTES+10+6 };
typedef struct { U8 *ptr; U8 allocations[KCFG_POINTER_BYTES]; } ProjectConfig;
static ProjectConfig projectConfig[COMPILER_LEVELS];
static void releaseProjectConfig(ProjectConfig *cfg) {
  U8 *p=cfg->ptr;
  cfg->ptr=NULL;
  if (!p || MSize(p)!=KCFG_BYTES) return;
  for (int i=0;i<sizeof cfg->allocations;i++)
    if (p[i]!=cfg->allocations[i]) return;
  isoRoutine("KCfgDel",(U32)p,0,0,0,0,0);
}
static int programCompile(char *src) {
  beginProgram(src);
  int size=finishProgram();
  releaseProjectConfig(projectConfig+jitDepth);
  return size;
}
