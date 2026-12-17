// Prompt extension. Ask the same mounted-drive search and sort as Dir.
// These are filenames, never word-hash entries. Keep the Bible table intact.
static struct {
  int active, first, count, common, wildcard;
  char item[AC_FILLINS_NUM][40];
} pathAC;

static int pathArg(char *line, int quote) {
  int end = quote;
  while (end && line[end - 1] == ' ')
    end--;
  int call = end && line[end - 1] == '(';
  if (call) {
    end--;
    while (end && line[end - 1] == ' ')
      end--;
  }
  int start = end;
  while (start && alpha(line[start - 1]))
    start--;
  if (!call)
    return start && line[start - 1] == '#' && end - start == 7 &&
           !MemCmp((U8 *)line + start, (U8 *)"include", 7);
  static char *const names[] = {
    "Cd", "Dir", "DirMk", "DirTree", "DirExists", "Ed", "EdLite", "EdFile",
    "FileRead", "FileWrite", "FileFind", "FileNameAbs", "FilesFind", "FOpen",
    "DocRead", "ExeFile", "Copy", "CopySingle", "CopyTree", "Move", "Del",
    "DelTree", "Type", "Size", "Zip", "Unzip", "Merge", "Diff", "NewFiles"
  };
  for (int i = 0; i < ITEMS(names); i++)
    if (StrLen(names[i]) == end - start &&
        !MemCmp((U8 *)line + start, (U8 *)names[i], end - start))
      return i == 0 ? 2 : 1; // Cd offers only folders.
  return 0;
}

static int pathMatches(CTask *t) {
  char *line = t->line, parent[512], dir[512], mask[512];
  int quote = -1, delim = 0;
  for (int i = 0; i < t->caret; i++) {
    if (delim && line[i] == '\\')
      i++;
    else if (delim && line[i] == delim)
      delim = 0;
    else if (!delim && (line[i] == '"' || line[i] == '\'')) {
      quote = i;
      delim = line[i];
    }
  }
  if (delim != '"')
    return 0;
  int arg = pathArg(line, quote), start = quote + 1;
  int first = start;
  for (int i = start; i < t->caret; i++) {
    if (line[i] == '/')
      first = i + 1;
    if (line[i] == '\\' || line[i] == ';')
      return 0;
  }
  // Outside a recognized first path argument, require a path-like
  // directory component. Leave prose and other quoted text to ACTask.
  if (!arg && (first == start || line[start] == ' '))
    return 0;
  if (first == start && t->caret >= start + 2 &&
      (match(line + start, "::") || match(line + start, "T:") || match(line + start, "M:") || match(line + start, "A:")))
    first += 2;
  pathAC.first = first;
  pathAC.count = pathAC.common = pathAC.wildcard = 0;
  int n = first - start, m = t->caret - first;
  memcpy(parent, line + start, n);
  parent[n] = 0;
  memcpy(mask, line + first, m);
  mask[m] = 0;
  if (t->dir[0]=='M' || t->dir[0]=='A' || match(parent,"A:") || match(parent,"a:") || match(parent,"M:") || match(parent,"m:")) {
    char absolute[512];
    if (!dirNameAbs(parent,absolute) || !readDirectory(absolute))
      return 1;
    StrCpy(dir,absolute+(*absolute=='T'?2:0));
  } else if (!resolve(dir, parent))
    return 1;
  pathAC.wildcard = StrOcc(mask, '*') || StrOcc(mask, '?');
  if (!pathAC.wildcard) {
    mask[m++] = '*';
    mask[m] = 0;
  }
  DdFile *list = FilesFind2(mask, 0, dir);
  for (DdFile *f = list; f; f = f->next) {
    int folder = f->attr & RS_ATTR_DIR;
    if (f->name[0] == '.' || ((arg == 2 || line[t->caret] == '/') && !folder))
      continue;
    // Insert only bytes which round-trip in a HolyC quoted literal.
    int len = 0;
    while (f->name[len] >= 32 && f->name[len] <= 126 &&
           f->name[len] != '"' && f->name[len] != '\\')
      len++;
    if (f->name[len] || !len)
      continue;
    char name[40];
    StrCpy(name, f->name);
    if (folder)
      name[len++] = '/';
    name[len] = 0;
    if (!pathAC.count)
      pathAC.common = len;
    else {
      int i = 0;
      while (i < pathAC.common && pathAC.item[0][i] == name[i])
        i++;
      pathAC.common = i;
    }
    if (pathAC.count < AC_FILLINS_NUM)
      StrCpy(pathAC.item[pathAC.count], name);
    pathAC.count++;
  }
  DirTreeDel(list);
  return 1;
}

static void choosePath(int index) {
  // The task may have changed or a background job may have moved a file.
  if (!pathMatches(Fs) || !pathAC.count)
    return;
  int tab = index < 0;
  if (tab)
    index = 0;
  if (index >= pathAC.count || index >= AC_FILLINS_NUM)
    return;
  char *name = pathAC.item[index];
  int n = StrLen(name), first = pathAC.first;
  if (tab && pathAC.count > 1) {
    if (pathAC.wildcard || pathAC.common <= Fs->caret - first)
      return;
    n = pathAC.common;
  }
  int end = Fs->caret;
  // Leave later components and any closing quote, arguments and semicolon.
  while (end < Fs->used && Fs->line[end] != '"' && Fs->line[end] != '/')
    end++;
  if (Fs->line[end] == '/') {
    if (!n || name[n - 1] != '/')
      return;
    end++;
  }
  if (Fs->used + n - (end - first) > 500)
    return;
  char tail[512];
  StrCpy(tail, Fs->line + end);
  memcpy(Fs->line + first, name, n);
  Fs->caret = first + n;
  StrCpy(Fs->line + Fs->caret, tail);
  Fs->used = Fs->caret + StrLen(tail);
}
