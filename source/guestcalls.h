// KUtils.HC _CALL, _CALL_IND, _CALLEXTSTR and _CALLEXTNUM. All addresses
// here are logical Wasm handles or buffers owned by the source compiler.
// Never treat a guest integer as a raw host address or service selector.
static int guestPublicService(int i) {
  int id=built[i].id;
  char *s=built[i].name;
  return id!=UNAVAILABLE && id!=1462 && !match(s,"Port") && !equal(s,"HashTableChanged") &&
         !timerFunction(s) && !inputFunction(s) &&
         !(id>=GUEST_INDIRECT && id<=GUEST_BY_NUMBER);
}

// Search the active source scope, then the task's own hash chain and its
// shared parent. Keep function exports distinct from the value of a data
// export. Only guestDirect can resolve a value to an executable object.
static U64 guestNamed(char *name) {
  if (!name || !*name || memoryFault) return 0;
  for (int i=J.nfunc;i>0;--i)
    if (equal(name,runtimeName(i))) return i;
  GHash *entry=guestHashLookup((U8*)name,(GTable*)guestHashTable(),
                               HTT_FUN|HTT_EXPORT_SYS_SYM,1,FALSE,NULL);
  if (entry) {
    if (entry->type&HTT_FUN) {
      PackedSignature *sig=pfLookup((U32)entry);
      if (sig) return sig->module;
      // Intrinsic descriptors use the same field for an intermediate-code
      // opcode. Only accept a matching procedure from the linked table.
      if (MSize((U8*)entry)>=SYMBOL_SIZE) {
        U64 a=getWorld((U8*)entry+SYMBOL_exe_addr,8);
        if (a-NATIVE_ID<ITEMS(nativeDecls) && symbolFor(a)==(U32)entry) return a;
      }
    } else if ((entry->type&HTT_EXPORT_SYS_SYM) &&
               MSize((U8*)entry)>=__builtin_offsetof(GHash,sub_idx))
      return entry->data;
    else return 0;
  }
  for (int i=0;built[i].name;i++)
    if (equal(name,built[i].name) && guestPublicService(i)) return CB_BUILTIN+built[i].id;
  return 0;
}

static I64 guestDirect(U64 addr, U8 *raw, int count) {
  if (!addr || reentry>128 || trap || memoryFault || (U32)count>=ARG_LIMIT) return 0;
  I64 args[6]={0};
  if (count && count<=6) memcpy(args,raw,count*8);
  if (addr-CB_LOADED<JIT_SLOTS)
    return count ? 0 : callLoaded(addr-CB_LOADED);
  if (addr>=CB_CALL) {
    ExpressionModule *m=expressionAt(addr);
    if (!m) return 0;
    if (!m->routine) return count ? 0 : callExpression(addr);
    addr=CB_PACKED+(m-guestExpressions);
  }
  if (addr-CB_PACKED<ITEMS(guestExpressions)) {
    PackedSignature *sig=packedSignatures+(addr-CB_PACKED);
    if (count!=sig->argc || !sig->record || pfLookup(sig->record)!=sig) return 0;
    return invokePackedFunction(sig->module,args);
  }
  int vector=0;
  if (addr-NATIVE_ID<ITEMS(nativeDecls)) {
    int i=addr-NATIVE_ID;
    const NativeDecl *d=&nativeDecls[i];
    if (!tableSlot(i) || suspends(i) || d->variadic || d->params!=count) return 0;
    vector=count>6;
  } else if (addr>=CB_BUILTIN) {
    int i=0;
    while (built[i].name && built[i].id!=addr-CB_BUILTIN) ++i;
    if (!built[i].name || !guestPublicService(i) || count>6 ||
        count<built[i].min || count>built[i].max) return 0;
  } else if (addr<=J.nfunc) {
    int type=runtimeType(addr);
    if (runtimeWait(addr) || (type&ARG_VARIADIC) || count!=(type&ARG_COUNT_MASK)) return 0;
    vector=needsVector(type);
  } else return 0;
  if (vector) args[0]=(U32)raw;
  return svc(CB_CALL+addr,args[0],args[1],args[2],args[3],args[4],args[5]);
}

static I64 guestCallWords(int op, U8 *p, U64 count) {
  U64 addr=getWorld(p,8);
  if (op==GUEST_BY_NAME) addr=guestNamed(literal(addr));
  else if (op==GUEST_BY_NUMBER) {
    if (addr>=ITEMS(world.extern_slots)) return 0;
    addr=getWorld(world.extern_slots[addr],8);
  }
  return guestDirect(addr,p+8,count);
}

static I64 guestCallVector(int op, U64 vector, U64 count) {
  if (!vector || vector>0xffffffffU || count>=ARG_LIMIT ||
      MSize((U8*)(U32)vector)!=8*(count+1)) return 0;
  U8 *p=(U8*)(U32)vector;
  return guestCallWords(op,p,count);
}
