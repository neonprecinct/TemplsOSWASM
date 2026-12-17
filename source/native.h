// Source declarations, record layouts, and the address range filled by the
// AOT linker. The index table at the start of nativeData maps each ISO
// declaration to a Wasm table slot. Literal bytes follow the table.
typedef struct {
  const char *name, *file;
  int core, scope, params, realMask, defaults, kind;
  const I64 *value;
  int textMask, classMask, variadic;
  const U32 *prototype;
} NativeDecl;
static const char *const nativeDefaultText[] = {
#include "sysdefaults.inc"
};
static const I64 nativeDefaultBits[] = {
#include "sysdefaultbits.inc"
};
static const NativeDecl nativeDecls[] = {
#include "syssignatures.inc"
};

// One byte per source identity. A set byte means the Wasm table call
// itself returned, possibly for a cooperative yield. ABI requests that
// failed validation or took a fast path never reach these stores.
// The report is local to this Wasm instance and contains no guest data.
static U8 linkedReturns[sizeof nativeDecls / sizeof nativeDecls[0]];
API U32 aotReturnMap(void) { return (U32)linkedReturns; }
API U32 aotReturnCount(void) { return sizeof linkedReturns; }
typedef struct {
  const char *name;
  int size, begin, end, scope, base;
} NativeClass;
typedef struct {
  const char *name;
  int type, offset, count;
} NativeField;
static const NativeClass nativeClasses[] = {
#include "sysclasses.inc"
};
static const NativeField nativeFields[] = {
#include "sysfields.inc"
};
static const struct {
  const char *name;
  I64 value;
} nativeConstants[] = {
#include "sysconstants.inc"
};
#define ITEMS(x) (sizeof(x) / sizeof(x[0]))
#define NATIVE_ID 4096
#define LITERAL_START 45056
#define WAIT_TABLE 16384
#define VISITOR_ARG 20480
#define WAIT_PREFIX 24576
#define MODULE_LENGTH (WAIT_PREFIX + 2048)
static U8 nativeData[2 << 20] __attribute__((aligned(8)));
static U8 listingData[3 << 20];
static int aotActive, aotSymbol, aotLiteral, reentry;
static U32 aotCalls[32768], aotDeps[8192];
static int nCalls, nDeps;
static U32 tableSlot(int i) { return ((U32 *)nativeData)[i]; }
static int suspends(int i) { return i>=0 && nativeData[WAIT_TABLE+i]; }
static const struct { int unit, prior; const char *only; } nativeIncludes[] = {
#include "sysincludes.inc"
};
#include "prelinked.h"
static int findNative(char *name) {
  if (aotActive) {
    static const struct { const char *alias; int index; } bindings[] = {
#include "sysbindings.inc"
    };
    for (int i=0; i<ITEMS(bindings); ++i)
      if (equal(name,bindings[i].alias)) return bindings[i].index;
  }
  int match = -1, sibling = -1, order = -1;
  for (int j = 0; j < ITEMS(nativeDecls); j++) {
    const NativeDecl *f = nativeDecls + j;
    if (f->params < 0 || (!aotActive && ((!f->core && !J.libraryUnits) || !tableSlot(j))) ||
        !equal(f->name, name))
      continue;
    if (!aotActive && loadedScope(f->scope))
      return j;
    if (aotActive && equal(nativeDecls[aotSymbol].file, f->file))
      return j;
    if (aotActive && f->scope && nativeDecls[aotSymbol].scope)
      for (int k = ITEMS(nativeIncludes) - 1; k > order; k--)
        if (nativeIncludes[k].unit == nativeDecls[aotSymbol].scope &&
            nativeIncludes[k].prior == f->scope &&
            (!nativeIncludes[k].only || equal(nativeIncludes[k].only, name))) {
          sibling = j;
          order = k;
          break;
        }
    if (f->core && (aotActive || tableSlot(j)))
      match = j;
  }
  return sibling >= 0 ? sibling : match;
}
static const struct {
  const char *name;
  int scope;
  I64 value;
} nativeLocal[] = {
#include "syslocal.inc"
};
static int nativeType(char *name) {
  int scope = aotActive ? nativeDecls[aotSymbol].scope : 0;
  if (scope)
    for (int j = ITEMS(nativeClasses) - 1; j >= 0 && nativeClasses[j].scope; j--)
      if (nativeClasses[j].scope == scope && equal(name, nativeClasses[j].name))
        return 256 + j;
  // A verified standalone library supplies the full record layout in
  // place of any forward declaration (e.g. CComm in the ISO headers).
  if (!aotActive && J.libraryUnits)
    for (int i = ITEMS(libraries) - 1; i >= 0; --i)
      if (loadedStandalone(i))
        for (int j = ITEMS(nativeClasses) - 1; j >= 0 && nativeClasses[j].scope; --j)
          if (nativeClasses[j].scope == libraries[i].scope && equal(name, nativeClasses[j].name))
            return 256 + j;
  for (int j = 0; j < ITEMS(nativeClasses) && !nativeClasses[j].scope; j++)
    if (equal(nativeClasses[j].name, name))
      return j + 256;
  return 0;
}
static int nativeRecord(int t) { return (U32)(t - 256) < ITEMS(nativeClasses); }
// Resolve a V5.03 member without advancing either compiler's token stream.
static int nativeMember(int ty, char *name, int *offset, int *count) {
  if (nativeRecord(ty)) {
    const NativeClass *rec = nativeClasses + ty - 256;
    for (int i = rec->begin; i < rec->end; i++) {
      const NativeField *f = nativeFields + i;
      if (equal(name, f->name)) {
        *offset = f->offset;
        *count = f->count;
        return f->type;
      }
    }
  }
  return 0;
}
// These ISO classes also have scalar or handle value representations.
// Their declarations describe sizeof and offset, never host storage.
static const struct {
  const char *name;
  int type,size,first,end;
} layoutViews[]={
#include "sysviews.inc"
};
static int layoutType(char *name) {
  for (int i=0;i<ITEMS(layoutViews);i++)
    if (equal(name,layoutViews[i].name)) return layoutViews[i].type;
  return nativeType(name);
}
static int layoutWidth(int ty) {
  if (ty==1) return 0;
  for (int i=0;i<ITEMS(layoutViews);i++)
    if (ty==layoutViews[i].type) return layoutViews[i].size;
  return width(ty);
}
static int layoutMember(int ty,char *name,int *off,int *count) {
  if (nativeRecord(ty)) return nativeMember(ty,name,off,count);
  for (int i=0;i<ITEMS(layoutViews);i++)
    if (ty==layoutViews[i].type) {
      for (int j=layoutViews[i].first;j<layoutViews[i].end;j++) {
        const NativeField *field=nativeFields+j;
        if (equal(name,field->name)) {
          *off=field->offset;
          *count=field->count;
          return field->type;
        }
      }
      break;
    }
  return 0;
}
static int dataExport(char *id,I64 *v);
// The immutable V5.03 numeric definitions do not depend on a
// prompt's private declarations, loaded libraries, or active exports.
static int headerConstant(char *id,I64 *v) {
  int lo = 0, hi = ITEMS(nativeConstants);
  while (lo < hi) {
    int i = (lo + hi) / 2;
    int cmp = StrCmp((U8 *)id, (U8 *)nativeConstants[i].name);
    if (!cmp) {
      *v = nativeConstants[i].value;
      return 1;
    }
    if (cmp > 0)
      lo = i + 1;
    else
      hi = i;
  }
  return 0;
}
static int findConstant(char *id, I64 *v) {
  if (aotActive && nativeDecls[aotSymbol].scope) {
    int scope = nativeDecls[aotSymbol].scope;
    for (int j = 0; j < ITEMS(nativeLocal); j++)
      if (nativeLocal[j].scope == scope && equal(id, nativeLocal[j].name)) {
        *v = nativeLocal[j].value;
        return 1;
      }
  }
  // A verified include installs the numeric definitions from its own
  // scope alongside its procedures. Keep unopened units invisible.
  if (!aotActive && J.libraryUnits)
    for (int j = ITEMS(nativeLocal)-1; j >= 0; --j)
      if (equal(id, nativeLocal[j].name) && loadedScope(nativeLocal[j].scope)) {
        *v = nativeLocal[j].value;
        return 1;
      }
  if (headerConstant(id,v)) return 1;
  return !aotActive && dataExport(id,v);
}
typedef I64 (*StaticCall)(I64, I64, I64, I64, I64, I64, I64);
