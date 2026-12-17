// Compile Check uses the same include parser and Wasm emitter as the prompt.
// Do not execute the result or enable #exe. Compile as a root module so that
// declarations and calls that can suspend for input are checked normally.
// Slot 0 belongs to the waiting editor. Temporarily save it in the last,
// otherwise idle, compiler slot. No nested execution occurs during the check.
static I64 checkEdSource(GDoc *doc) {
  char *path = (char *)doc->filename.name;
  int n = 0;
  while (n < sizeof doc->filename.name && path[n] && path[n] != '$') n++;
  if (jitDepth || streamReady || !env || trap || memoryFault ||
      n == sizeof doc->filename.name || path[n] || !validSourceName(path))
    return -1;
  enum { slot = COMPILER_LEVELS - 1 };
  static U8 savedCode[sizeof code];
  int wasFile = compilingFile, wasProbe = probeIncludes, savedPos = pos;
  jitFrames[slot] = J;
  beforeCompile[slot] = *env;
  attachments[slot] = attachments[0];
  displayMacros[slot] = displayMacros[0];
  memcpy(jitSources[slot], sourceText, sizeof sourceText);
  memcpy(savedCode, code, sizeof code);

  probeIncludes = 0;
  compilingFile = 1;
  putInclude(sourceText, path);
  int first = StrLen(sourceText) + 1;
  I64 result = 0;
  if (!programCompile(sourceText)) {
    result = -1;
    if (J.sourceEnd > first && J.err > 0 && J.err <= ITEMS(J.t)) {
      Token *t = &J.t[J.err - 1];
      int end = first + StrLen(sourceText + first);
      int at = t->start;
      // EOF of the synthetic #include line points outside the file.
      if (at < first && !t->k) {
        at = end;
        while (at > first && sourceText[at - 1] == '\n') at--;
      }
      if (at >= first && at <= end) {
        result = 1;
        for (int i = first; i < at; i++)
          if (sourceText[i] == '\n') result++;
      }
    }
  }
  memcpy(code, savedCode, sizeof code);
  memcpy(sourceText, jitSources[slot], sizeof sourceText);
  displayMacros[0] = displayMacros[slot];
  attachments[0] = attachments[slot];
  *env = beforeCompile[slot];
  J = jitFrames[slot];
  pos = savedPos;
  compilingFile = wasFile;
  probeIncludes = wasProbe;
  return result;
}
