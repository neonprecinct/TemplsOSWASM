// Included in svc. The active argument vector is stacked over synchronous
// Wasm re-entry, including a callback that invokes another callback.
if (id == CB_ARGUMENT) {
  if (c == PACKED_ARGUMENT)
    return packedArgsLive[jitDepth] && (U64)a < PF_ARGS ? packedArgs[jitDepth][a] : b;
  return activeCallback && (U64)a < 7 ? activeCallback[(U32)a] : 0;
}
if (id >= CB_CALL && id < CB_RESUMABLE_CALL + CB_CALL) {
  // The desktop can reposition a control after its command module has
  // gone away. CtrlsUpdate still computes all four screen coordinates.
  if (desktopControlGeometry) return 0;
  int resumable = id >= CB_RESUMABLE_CALL;
  int fp = id - (resumable ? CB_RESUMABLE_CALL : CB_CALL);
  if (reentry > 128) {
    memoryFault = 1;
    return 0;
  }
  // A waitable default argument keeps the same procedure-local cursor it
  // would have through a direct call. It cannot block an AOT service.
  int waiting=waitIndex(fp,CB_WAIT_PROC,CB_WAIT_MORE);
  if (waiting>=0) {
    fp=waiting;
    if (!resumable || !fp || fp>J.nfunc || !runtimeWait(fp) || reentry || activeCallback) {
      memoryFault=1;
      return 0;
    }
    I64 values[]={a,b,c,d,e,f,fp}, *saved=activeCallback;
    activeCallback=values;
    I64 result=resume();
    activeCallback=saved;
    return result;
  }
  if ((U32)fp-CB_DOC_NATIVE<ITEMS(nativeDecls)) {
    int idx=fp-CB_DOC_NATIVE;
    if (!resumable || reentry || activeCallback || !tableSlot(idx) ||
        (!equal(nativeDecls[idx].name,"EdLeftClickLink") &&
         !equal(nativeDecls[idx].name,"TermRightClickLink"))) {
      memoryFault=1;
      return 0;
    }
    return svc(NATIVE_ID+idx,a,b,0,0,0,0);
  }
  if (fp >= CB_PACKED && fp < CB_PACKED + ITEMS(guestExpressions)) {
    PackedSignature *sig = packedSignatures + (fp - CB_PACKED);
    if (sig->record && pfLookup(sig->record) == sig) {
      I64 packed[PF_ARGS] = {a,b,c,d,e};
      return invokePackedFunction(sig->module,packed);
    }
    memoryFault = 1;
    return 0;
  }
  if (fp >= CB_BUILTIN) {
    int slot = fp - CB_BUILTIN;
    for (int k = 0; built[k].name; k++)
      if (built[k].id == slot && slot != UNAVAILABLE)
        return svc(slot, a, b, c, d, e, f);
  } else if (fp >= NATIVE_ID && fp < NATIVE_ID + ITEMS(nativeDecls)) {
    return svc(fp, a, b, c, d, e, f);
  } else if (fp > 0 && fp <= J.nfunc) {
    I64 values[] = {a, b, c, d, e, f, fp}, *save = activeCallback;
    activeCallback = values;
    reentry++;
    I64 result = resume();
    reentry--;
    activeCallback = save;
    return result;
  }
  memoryFault = 1;
  return 0;
}
