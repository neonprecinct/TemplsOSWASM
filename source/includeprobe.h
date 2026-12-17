// Optional test instrumentation for functions compiled from mounted files.
// The normal browser path emits no probe instructions. Record file ranges
// at include time, before the file loader reuses its transfer buffer.
enum { INCLUDE_PROBE_ID = 3740 };
static int probeIncludes, probeCount;
// The cold include survey follows a whole include tree. An emitted module
// may have consumed a rewritten child even if the root was read verbatim.
// Track that independently of the procedure-entry instrumentation.
static int surveyKinds;
API int includeAdaptations(int reset) {
  int observed=surveyKinds;
  if (reset)surveyKinds=0;
  return observed;
}
static struct {
  int start, end, size, kind;
  U64 hash;
  char file[512];
} includeRanges[128];
// A second, separate pass observes only exact mounted files for which
// criticalSource supplied a reviewed target-specific replacement.
enum { PROBE_SOURCE=1, PROBE_ADAPTED=2 };
API void enableIncludeProbe(int enable) {
  probeCount=0;
  probeIncludes=(enable==PROBE_SOURCE || enable==PROBE_ADAPTED) ? enable : 0;
}
static U64 includeFingerprint(const char *data, int size) {
  U64 hash = 14695981039346656037ULL;
  for (int i = 0; i < size; i++) hash = (hash ^ (U8)data[i]) * 1099511628211ULL;
  return hash;
}
static void includeRange(char *path, char *data, int offset, int n, int size, int kind){
  if(!probeIncludes || probeCount>=ITEMS(includeRanges) || !match(path,"T:/"))return;
  int slot=probeCount++;
  includeRanges[slot].start=offset;
  includeRanges[slot].end=offset+n;
  includeRanges[slot].size=size;
  includeRanges[slot].kind=kind;
  char *file=includeRanges[slot].file;
  StrCpy(file,path+3);
  int len=StrLen(file);
  if(len>2&&equal(file+len-2,".Z"))file[len-2]=0;
  includeRanges[slot].hash=includeFingerprint(data,size);
}
static void traceProcedure(char *name, int offset){
  // Do not attribute a nested compilation to an outer source range.
  if (probeIncludes==PROBE_ADAPTED && jitDepth) return;
  for(int j=0;j<probeCount;j++) {
    if(offset<includeRanges[j].start||offset>=includeRanges[j].end)continue;
    if(includeRanges[j].kind!=probeIncludes) return;
    int id=-1;
    for(int i=0;i<ITEMS(nativeDecls);i++){
      const NativeDecl *decl=nativeDecls+i;
      if(!equal(decl->file,includeRanges[j].file)||!equal(decl->name,name))continue;
      if(id>=0)return; // refuse an ambiguous source location
      id=i;
    }
    if(id<0)return;
    integer(INCLUDE_PROBE_ID);
    integer(id);
    integer(includeRanges[j].hash);
    integer(includeRanges[j].size);
    service(3);
    drop();
    return;
  }
}
