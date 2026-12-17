// DolDoc binary objects follow the NUL-terminated source. A record has an
// eight-byte BI number, a four-byte length, flags and the literal bytes.
// Never interpret these IDs as Wasm addresses. An external BP link resolves
// through the same RedSea volume as an ordinary source include.
typedef struct {
  U64 key;
  U32 length, flags;
} GraphicRecord;
typedef struct {
  U32 pos, len;
  U64 key;
  char *source; // BI numbers are local to the containing DolDoc file.
} GraphicObject;
enum { GRAPHIC_LIMIT = 64 };
static struct {
  GraphicObject objects[GRAPHIC_LIMIT];
  U8 data[1024 * 1024];
  int count, used;
} attachments[COMPILER_LEVELS];
#define graphicObjects attachments[jitDepth].objects
#define graphicData attachments[jitDepth].data
#define graphicCount attachments[jitDepth].count
#define graphicUsed attachments[jitDepth].used
static int graphicRecords(char *src, int bytes, U64 only, char *source) {
  int pos = StrLen(src) + 1;
  while (pos < bytes) {
    GraphicRecord h;
    if (bytes - pos < sizeof h)
      return 0;
    memcpy(&h, src + pos, sizeof h);
    pos += sizeof h;
    if (!h.key || !h.length || h.length > bytes - pos)
      return 0;
    if (!only || h.key == only) {
      if (graphicCount >= GRAPHIC_LIMIT || h.length > sizeof(graphicData) - graphicUsed)
        return 0;
      GraphicObject *g = graphicObjects + graphicCount++;
      *g = (GraphicObject){graphicUsed, h.length, h.key, source};
      memcpy(graphicData + graphicUsed, src + pos, h.length);
      graphicUsed += h.length;
      if (only)
        return graphicCount;
    }
    pos += h.length;
  }
  return only ? 0 : graphicCount;
}
static int loadBinary(char *src, int bytes, char *source) {
  if (!J.hasAttachment)
    graphicCount = graphicUsed = 0;
  int before = graphicCount;
  return graphicRecords(src, bytes, 0, source) > before;
}
static U32 graphicIndex(char *p) {
  U32 n = 0;
  while (*p >= '0' && *p <= '9' && n < 10000000)
    n = n * 10 + *p++ - '0';
  return n;
}
static int graphicNamedRecord(char *path, char *selector);
static I64 graphicToken(char *tag, char *source, char *base) {
  U32 key = 0;
  char link[384] = {0}, selector[256] = {0};
  int selected = 0;
  for (char *p = tag + 1; *p && *p != '$'; p++) {
    if (match(p, ",BI="))
      key = graphicIndex(p + 4);
    if (match(p, ",BP=\"")) {
      int i = 0;
      p += 5;
      while (*p && *p != '"' && *p != '$' && *p != ',' && i < sizeof(link) - 1)
        link[i++] = *p++;
      if (*p != ',') {
        J.err = J.nt + 1;
        return -1;
      }
      key = graphicIndex(++p);
      if (!key) {
        int n = 0;
        while (*p && *p != '"' && *p != '$' && n + 1 < sizeof selector)
          selector[n++] = *p++;
        if (*p != '"') selector[0] = 0;
      }
      break;
    }
  }
  if (!key && !*selector) {
    J.err = J.nt + 1;
    return -1;
  }
  if (*link) {
    if (!J.hasAttachment) {
      graphicCount = graphicUsed = 0;
      J.hasAttachment = 1;
    }
    char path[512];
    if (lexicalPath(base, link, path, 0)) {
      if (*selector)
        selected = graphicNamedRecord(path, selector);
      else {
        char *b = (char *)fileIO(path, NULL);
        if (b) selected = graphicRecords(b, readSize, key, NULL);
      }
    }
  } else if (J.hasAttachment)
    for (int j = 0; j < graphicCount; j++)
      if (graphicObjects[j].key == key && graphicObjects[j].source == source) {
        selected = j + 1;
        break;
      }
  if (!selected) {
    J.err = J.nt + 1;
    return -1;
  }
  if (tag[2] == 'S')
    return graphicObjects[selected - 1].len;
  return (U32)(graphicData + graphicObjects[selected - 1].pos);
}
