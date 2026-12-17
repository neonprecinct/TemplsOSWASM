// Explicit source builds use the mounted drive. The target-specific
// transformations are defined only for the verified V5.03 sources.
static int requestProjectBuild(int compiler) {
  typedef struct { const char *path,*text; int size; } ProjectFile;
  static const ProjectFile kernelFiles[]={
#include "kernelproject.inc"
  };
  static const ProjectFile compilerFiles[]={
#include "compilerproject.inc"
  };
  if (!started || bootStage!=5 || bootPending || question || anim) return 0;
  const ProjectFile *files=compiler?compilerFiles:kernelFiles;
  int count=compiler?ITEMS(compilerFiles):ITEMS(kernelFiles);
  for (int i=0;i<count;i++) {
    U8 *data=fileIO((char *)files[i].path,NULL);
    if (!data || readSize!=files[i].size || MemCmp(data,(U8 *)files[i].text,readSize)) {
      message("Project source differs from V5.03");
      message((char *)files[i].path);
      return 0;
    }
  }
  bootPending=compiler?3:2;
  return 1;
}
