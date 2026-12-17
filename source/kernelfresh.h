// One fresh Wasm object per V5.03 source project. The build
// stores the ported HolyC definitions in original include/line order.
// The compiler gives us the relocation sites. No opcode scan is involved.
typedef struct { int id; const char *text; } ProjectEntry;
static const ProjectEntry kernelEntries[]={
#include "kernelfresh.inc"
};
static const ProjectEntry compilerEntries[]={
#include "compilerfresh.inc"
};
// Mounted Compiler.PRJ installs into the compiler slots of a running
// instance. It does not call the pre-boot projectBegin builder.
static const ProjectEntry *projectEntries=compilerEntries;
static int projectCount=ITEMS(compilerEntries);
static U8 kernelImage[1<<20];
static int freshCount, freshSize, freshSection, freshTop=1<<20;
API int projectBegin(int compiler) {
  if (started || bootStage || mountStartup || warmStart || (U32)compiler>1 ||
      (freshCount && freshCount!=projectCount)) return 0;
  // Preserve all previous literals. A previous generation can remain
  // callable until a complete new object has validated and linked.
  freshCount=freshSize=0;
  projectEntries=compiler?compilerEntries:kernelEntries;
  projectCount=compiler?ITEMS(compilerEntries):ITEMS(kernelEntries);
  return projectCount;
}
API int kernelProjectSize(void) { return projectCount; }
API int kernelProjectSlot(int i) {
  if ((U32)i>=projectCount) return 0;
  return tableSlot(projectEntries[i].id);
}
API U32 kernelProjectCode(void) { return (U32)kernelImage; }
API int kernelProjectBuilt(void) { return freshCount; }

static void kData(const U8 *p,int len) {
  if (freshSize<0 || len<0 || len>sizeof kernelImage-freshSize) { freshSize=-1; return; }
  memcpy(kernelImage+freshSize,p,len);
  freshSize+=len;
}
static void kIndex(U32 n) {
  do {
    U8 b=(n&127) | (n>=128?128:0);
    kData(&b,1);
    n>>=7;
  } while(n);
}
static int kMark(void) {
  int pos=freshSize;
  U8 pad[5]={0};
  kData(pad,5);
  return pos;
}
static void kFix(int pos) {
  if (pos<0 || freshSize<pos+5) { freshSize=-1; return; }
  U32 n=freshSize-pos-5;
  for (int j=0;j<5;j++,n>>=7)
    kernelImage[pos+j]=(n&127) | (j<4?128:0);
}
static void kHeader(void) {
  // Same seven-word ABI and h.svc import as programCompile.
  static const U8 head[]={0,97,115,109,1,0,0,0,1,12,1,96,7,126,126,126,126,126,126,126,1,126,
                          2,9,1,1,'h',3,'s','v','c',0,0};
  kData(head,sizeof head);
  int count=kernelProjectSize();
  kIndex(3);
  int pos=kMark();kIndex(count);
  for (int i=0;i<count;i++) kIndex(0);
  kFix(pos);
  kIndex(7);
  pos=kMark();kIndex(count);
  for (int i=0;i<count;i++) {
    const char *name=nativeDecls[projectEntries[i].id].name;
    int n=StrLen(name);
    kIndex(n);kData((const U8 *)name,n);kIndex(0);kIndex(i+1);
  }
  kFix(pos);
  kIndex(10);
  freshSection=kMark();kIndex(count);
}
static int kBody(int index) {
  int mark=kMark(), start=0;
  kIndex(1);kIndex(120+J.trackCarry);kIndex(126);
  for (int j=0;j<nCalls;j++) {
    int at=aotCalls[j];
    if (at<start || at>=J.funpos || J.body[at]>1) return 0;
    kData(J.body+start,at-start);
    kIndex(J.body[at]?index:0);
    start=at+1;
  }
  kData(J.body+start,J.funpos-start);
  kFix(mark);
  // Resolve each $$ marker only after its preceding calls are widened.
  for (int j=0;j<J.siteCount;j++) {
    U32 bit=(U32)J.sites[j].addr-(U32)J.body;
    if (bit+6>J.funpos || bit>J.funpos || freshSize<0) return 0;
    U32 pos=mark+8+bit;
    if (index>=128)
      for (int k=0;k<nCalls && aotCalls[k]<bit;k++) pos+=!!J.body[aotCalls[k]];
    if (pos+6>freshSize) return 0;
    U32 off=pos;
    for(int k=1;k<=4;k++,off>>=7) kernelImage[pos+k]=(off&127)|128;
    kernelImage[pos+5]=off;
  }
  return freshSize>0;
}
API int kernelProjectBuild(int i) {
  if (started || bootStage || warmStart || mountStartup || (U32)i>=projectCount ||
      freshCount!=i || !kernelProjectSlot(i)) return 0;
  if (!i) kHeader();
  const char *src=projectEntries[i].text;
  if (StrLen(src)>=sizeof sourceText) return 0;
  StrCpy(sourceText,(char *)src);
  CTask *saved=Fs;
  int size=aotBuild(projectEntries[i].id,freshTop);
  Fs=saved;
  if (size<=0 || memoryFault || trap || J.warnings || !kBody(i+1)) return size<0?size:0;
  memcpy(nativeData+freshTop,J.str,J.sl);
  freshTop+=J.sl;
  freshCount++;
  if (freshCount==kernelProjectSize()) kFix(freshSection);
  return freshSize;
}
// Run the installed compiler on one complete normalized source unit. No
// calls to programCompile, aotBuild or prelinked fallbacks on this path.
API int guestCompilerBody(int i) {
  if (!started || bootStage!=5 || question || anim || guestCompilerPass ||
      projectEntries!=compilerEntries || freshCount!=projectCount ||
      (U32)i>=projectCount) return -1;
  const char *text=compilerEntries[i].text;
  static const struct { const char *prefix; int skip; } headers[]={
#include "compilerheaders.inc"
  };
  _Static_assert(ITEMS(headers)==ITEMS(compilerEntries),"compiler project inputs");
  const char *prefix=headers[i].prefix;
  int n=StrLen(text), m=StrLen(prefix), skip=headers[i].skip;
  if(n<1 || skip<0 || skip>=n || m<0 || n+m>=65500)return -2;
  fuel=2000000;
  U8 *src=CAlloc(n+m+1,NULL);
  if(!src)return -3;
  StrCpy((char *)src,(char *)prefix);
  StrCpy((char *)src+m,(char *)text+skip);
  U32 begins=compilerBegins, finishes=compilerFinishes, builds=compilerAot;
  guestCompilerPass=i+1;
  U64 obj=isoRoutine("CmpBuf",(U32)src,0,0,0,0,0);
  guestCompilerPass=0;
  Free(src);
  if(memoryFault || trap || exceptionPending)return -4;
  if (compilerBegins!=begins || compilerFinishes!=finishes || compilerAot!=builds)
    return -7;
  if(!obj)return 0;
  U8 *o=checked(obj,104,0);
  if(!o)return -5;
  U64 bytes=getWorld(o+40,8),data=getWorld(o+16,8);
  if(bytes<8 || bytes>sizeof kernelImage || !checked(data,bytes,0))return -6;
  memcpy(kernelImage,(U8 *)(U32)data,bytes);
  Free((U8 *)(U32)data);
  isoRoutine("QueDel",obj+72,0,0,0,0,0);
  Free(o);
  return bytes;
}
