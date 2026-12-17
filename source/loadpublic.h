// A loader such as TimeClock/Load.HC combines library units and startup
// code. Retain self-contained public class/procedure units in the calling
// terminal. Test a candidate in a separate compiler level without running
// its statements. A top-level initializer or action disqualifies the unit.
static int publicCandidate(char *file) {
  int exports = 0;
  for (char *s = file; *s; ++s) {
    // This subset does not relocate source-dependent special names.
    if (*s == '_' && (match(s, "__DIR__") || match(s, "__FILE__") || match(s, "__LINE__")))
      return 0;
    if (s != file && s[-1] != '\n')
      continue;
    char *line = s;
    while (*line == ' ' || *line == '\t')
      ++line;
    if (*line == '#' && !match(line, "#define") && !match(line, "#help_index") &&
        !match(line, "#help_file"))
      return 0;
    if (match(line, "public ") || match(line, "public\t"))
      exports = 1;
  }
  return exports;
}
static void retainPublicUnits(Environment *live) {
  // Commit checked libraries only after a successful foreground include.
  // In particular Load.HC installs its procedures for subsequent commands.
  if (!jitDepth && J.included && J.libraryUnits)
    for (int i=0; i<ITEMS(libraries); ++i)
      if ((*libraries[i].loader || libraries[i].standalone) && (J.libraryUnits & (1ULL<<i)))
        live->libraryUnits |= 1ULL<<i;
  if (jitDepth || J.hasAttachment || !J.included || !J.nfunc || anim)
    return;
  int offset=J.scannedSource ? J.scannedSource : StrLen(sourceText)+1;
  int pending=0;
  while (pending<J.pendingBytes || offset<J.sourceEnd) {
    int saved=pending<J.pendingBytes;
    char *unit=saved ? J.pendingPublic+pending : sourceText+offset;
    int len = StrLen(unit), n = StrLen(live->definitions);
    if (saved) pending+=len+1;
    else offset+=len+1;
    if (!publicCandidate(unit) || n + len + 2 > sizeof live->definitions)
      continue;
    // Only skip a consecutive reload. A later variant can shadow an
    // older procedure, including when the author reverts an edit.
    if (n > len && match(live->definitions + n - len - 1, unit))
      continue;
    Environment *outer = env;
    int wasFile = compilingFile;
    ++jitDepth;
    nestedArgs[jitDepth] = -1;
    compilingFile = 0;
    env = beforeCompile + jitDepth;
    *env = *live;
    memcpy(sourceText, live->definitions, n);
    memcpy(sourceText + n, unit, len);
    StrCpy(sourceText + n + len, "\n");
    if (programCompile(sourceText) && J.definitionsOnly)
      StrCpy(live->definitions, sourceText);
    env = outer;
    compilingFile = wasFile;
    --jitDepth;
  }
}
