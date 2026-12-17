// Install a library unit in the calling terminal only after checking its
// expanded bytes, predecessor units and every exported procedure slot.
// Anything edited in the live drive continues through the ordinary lexer.
static const struct {
  const char *loader, *compressedLoader, *path, *compressed, *source, *actions;
  int size, scope;
  U64 needs;
  int standalone; // source-verified library with no separate loader
} libraries[] = {
#include "sysunits.inc"
};
_Static_assert(ITEMS(libraries) <= 64, "library bitset capacity");

static int loadedScope(int scope) {
  if (!scope || !J.libraryUnits)
    return 0;
  for (int i = 0; i < ITEMS(libraries); i++)
    if ((J.libraryUnits & (1ULL << i)) && libraries[i].scope == scope)
      return 1;
  return 0;
}
static int loadedStandalone(int i) {
  return libraries[i].standalone && (J.libraryUnits & (1ULL << i));
}
// Only mounted drive letters are interchangeable. The remainder
// of the canonical record name, including case and suffix, must match.
// Source verification below always covers the full expanded byte count.
static int isoSourcePath(const char *actual, const char *stock) {
  return equal(actual, stock) ||
         ((*actual == 'M' || *actual == 'A') && *stock == 'T' && stock[1] == ':' &&
          equal(actual + 1, stock + 1));
}
static char *prelinkedUnit(char *parent, char *path, char *data, int size) {
  static const struct {
    const char *path, *compressed, *source, *actions;
    int size;
  } arithmetic[] = {
#include "numberdemos.inc"
  };
  for (int i=0; i<ITEMS(arithmetic); i++) {
    if(size!=arithmetic[i].size ||
        (!isoSourcePath(path,arithmetic[i].path) &&
         !isoSourcePath(path,arithmetic[i].compressed))) continue;
    for (int j=0;j<size;j++)
      if(data[j]!=arithmetic[i].source[j])return NULL;
    return (char *)arithmetic[i].actions;
  }
  for (int i = 0; i < ITEMS(libraries); i++) {
    if (size != libraries[i].size ||
        (!libraries[i].standalone &&
         ((*libraries[i].loader && *parent != *path) ||
          (!isoSourcePath(parent, libraries[i].loader) &&
           !isoSourcePath(parent, libraries[i].compressedLoader)))) ||
        (!isoSourcePath(path, libraries[i].path) &&
         !isoSourcePath(path, libraries[i].compressed)))
      continue;
    if ((J.libraryUnits & libraries[i].needs) != libraries[i].needs)
      return NULL;
    // A DolDoc file can have attached sprite records after its first NUL.
    for (int j = 0; j < size; ++j)
      if (data[j] != libraries[i].source[j])
        return NULL;
    if (!libraries[i].scope) {
      // Declaration-only dependency. Do not enable any new procedure.
      J.libraryUnits |= 1ULL << i;
      return (char *)libraries[i].actions;
    }
    int found = 0;
    for (int k = 0; k < ITEMS(nativeDecls); k++) {
      if (nativeDecls[k].scope != libraries[i].scope)
        continue;
      if (!tableSlot(k))
        return NULL;
      found++;
    }
    if (!found)
      return NULL;
    J.libraryUnits |= 1ULL << i;
    return (char *)libraries[i].actions;
  }
  return NULL;
}
