// Collect a snapshot of active HolyC procedures. These are the port's
// procedure handles, never native stack addresses or hardware interrupts.
// Bootstrap procedure numbers are command-local, so retain their names.
#define PROFILE_NAME_BASE 0x100000000ULL
static char sampleNames[256][48];
static U32 sampleNamesUsed, sampleCount;
static U64 sampleFrames[32];
static I64 lastProfileTick;
static U64 snapshotName(const char *name) {
  for (U32 i=0; i<sampleNamesUsed; i++)
    if (equal(name,sampleNames[i])) return PROFILE_NAME_BASE+i;
  if (sampleNamesUsed==ITEMS(sampleNames) || !*name) return 0;
  StrCpy(sampleNames[sampleNamesUsed],name);
  return PROFILE_NAME_BASE+sampleNamesUsed++;
}
static void pollProfile(void) {
  if (sampleCount || memoryFault || trap || exceptionPending ||
      reentry+8>=MAX_NATIVE_FRAMES || !Fs || !world.pf_prof_active[0]) return;
  I64 tick=(I64)clockms();
  if (tick<=lastProfileTick) return;
  lastProfileTick=tick;
  // A packed call can be nested inside ExeCmdLine and in turn call
  // more linked routines. Preserve that order across each Wasm entry.
  int n=0, top=reentry;
  for(int j=jitDepth;j>=0 && n<ITEMS(sampleFrames);j--) {
    int outer=outerProfileFrames[j];
    while (top>outer && n<ITEMS(sampleFrames))
      sampleFrames[n++]=NATIVE_ID+logCallers[--top]-1;
    if (activeExpression[j]) sampleFrames[n++]=activeExpression[j];
    for(int i=jitFrames[j].callDepth-1;i>=0 && n<ITEMS(sampleFrames);i--) {
      int id=jitFrames[j].callerIds[i];
      if (id>0 && id<=jitFrames[j].nfunc) {
        U64 name=snapshotName(jitFrames[j].functions[id-1].name);
        if(name)sampleFrames[n++]=name;
      }
    }
  }
  if (!n) return;
  sampleCount=n;
  // Leave the user's instruction budget unchanged by the bounded sampler.
  int before=fuel;
  fuel=1024;
  isoRoutine("ProfTimerInt",taskPtr(Fs),0,0,0,0,0);
  fuel=before;
  sampleCount=0;
}
