static Bool copyPath(char *input, char *path) {
  if (!input || !*input || !fileNameAbs(input, path))
    return FALSE;
  return !StrOcc(path, '*') && !StrOcc(path, '?') && !StrOcc(path, ';');
}

// Expanded ISO paths and newly written .Z files share a logical name.
// Copying a file onto its own alias must never truncate the source.
static Bool copySame(char *a, char *b) {
  I64 n = StrLen(a), m = StrLen(b);
  if (n > 2 && equal(a + n - 2, ".Z"))
    n -= 2;
  if (m > 2 && equal(b + m - 2, ".Z"))
    m -= 2;
  if (n != m)
    return FALSE;
  for (I64 i = 0; i < n; i++)
    if (a[i] != b[i])
      return FALSE;
  return TRUE;
}
static Bool copyInfo(char *path, CDirEntry *out) {
  char dir[512], part[512];
  return readContext(path, dir, part) >= 0 &&
         diskLookup(pathDrive(dir),readDirectory(dir), part, out, FUF_JUST_FILES);
}
static Bool copyChild(char *path, char *dir, char *name) {
  if (StrLen(dir) + StrLen(name) > 508)
    return FALSE;
  StrCpy(path, dir);
  pathAppendSlash(path);
  StrCpy(path + StrLen(path), name);
  return TRUE;
}

// Zip and Unzip call Move to change the physical spelling of one file.
// Require the exact source (not FileRead's alternate name). Refuse to
// overwrite another live entry or turn a directory into an archive.
static Bool recodeSource(char *from, char *to, CDirEntry *old) {
  char dir[512], target[512], first[512], last[512];
  if (readContext(from, dir, first) < 0 || readContext(to, target, last) < 0 ||
      !equal(dir, target) || !FileNameChk((U8 *)last) ||
      IsDotZ(first) == IsDotZ(last))
    return FALSE;
  CDrv *dv=pathDrive(dir);
  int b = readDirectory(dir);
  CDirEntry other;
  return b && RedSeaFileFind(dv, b, (U8 *)first, old, FUF_JUST_FILES) &&
         !RedSeaFileFind(dv, b, (U8 *)last, &other, 0);
}

// Commit exact byte count and original date before closing the handle.
// The handle's validation checks these fields against the directory entry.
static Bool copyFinish(I64 in, I64 out) {
  CFile *src = openFileByToken(in), *dst = openFileByToken(out);
  if (!src || !dst)
    return FALSE;
  dst->dv->dir = dst->directory;
  if (!canWrite(dst->dv, dst->de.name))
    return FALSE;
  dst->flags |= FF_USE_OLD_DATETIME;
  dst->de.date = src->de.date;
  dst->de.size = src->de.size;
  *slot = dst->de;
  return TRUE;
}
#include "fileutils.inc"
