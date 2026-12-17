// CmpJoin uses a private compiler symbol table. Keep Wasm bodies by
// function index until the last statement is compiled. No guest pointers,
// per-session callback IDs or dynamic compiler slots go into the file.
static struct {
  U32 cc, output;
  struct UnitSource { U32 start, line, base, count; } where[512], current;
  int first[512], map, traceIndex;
  U32 rows[65536], usedRows, traceRow, traceAt;
  U8 *debug[512];
  int count, used, length[512];
  // CmpJoin owns one active unit. Keep its nested provisional call
  // signatures here rather than reserving stack space in every JIT.
  PackedSignature pending[16];
  int deferred;
  struct UnitCall { U32 record, offset; int caller, argc, variadic; U64 types[ARG_LIMIT+1]; } reloc[4096];
  PackedSignature signature[512];
  char name[512][48];
  U8 bodies[sizeof expressionImages[0]];
  int siteCount;
  U32 sites[ITEMS(J.sites)];
  int cells, depthSlot;
  struct { U32 record; int type; I64 initial; U32 data, bytes; } cell[96];
  int init, start[512], strings, textUsed;
  U8 text[8192];
  struct { U32 dst; int start,n; } string[512];
} unit;
static void pfReleaseVariable(U8 *);
// All seven Wasm parameters carry user data on a seven-argument call.
// Reserve one private global only in projects needing this form. The
// caller writes the guard depth immediately before the direct call and
// the callee consumes it before it can perform any nested operation.
static int unitDepthSlot(void) {
  if (unit.depthSlot) return unit.depthSlot;
  if (unit.cells==ITEMS(unit.cell)) return 0;
  memset(&unit.cell[unit.cells],0,sizeof unit.cell[0]);
  return unit.depthSlot=++unit.cells;
}
static int unitCell(U32 record,int ty,U64 data,int aggregate) {
  for (int i=0; i<unit.cells; i++)
    if (unit.cell[i].record==record) return i+1;
  int i=unit.cells;
  if (i==ITEMS(unit.cell) || ty>=PTR || !data || data>0xffffffffU) return 0;
  int n=MSize((U8 *)(U32)data);
  if (aggregate ? (!unit.init || n<=0 || n>=8192) : (n!=width(ty) || n>8)) return 0;
  unit.cell[i].record=record;
  unit.cell[i].type=ty;
  unit.cell[i].data=data;
  unit.cell[i].bytes=aggregate ? n : 0;
  unit.cell[i].initial=aggregate ? 0 : extend(getWorld((U8 *)(U32)data,n),signedWidth(ty));
  return ++unit.cells;
}
// One mutable i64 per referenced scalar. Each new WebAssembly.Instance
// owns independent cells, initialized from PrsVarInit's packed data.
static void unitGlobals(void) {
  if (!unit.cells) return;
  int at=pos+1;
  part(6); leb(unit.cells,0);
  for (int i=0; i<unit.cells; i++) {
    code[pos++]=0x7e; code[pos++]=1;
    code[pos++]=0x42; leb(unit.cell[i].initial,1); code[pos++]=11;
  }
  lenfix(at);
}
static PackedSignature *unitLookup(U64 record) {
  for (int i=1; i<=unit.count; i++)
    if (record && unit.signature[i].record == record) return unit.signature+i;
  return NULL;
}
// A project extern is a CHashFun shared by its declaration and later
// PrsFunJoin definition. Snapshot the raw classes before PrsFunJoin
// frees the old argument list. Packed type indices are emitter-local,
// so comparing their numeric values across functions would be unsafe.
static int unitTypes(U32 address,int argc,U64 *types,int declared,int variadic) {
  U8 *f=(U8 *)address;
  if (argc<0 || argc>ARG_LIMIT || MSize(f)!=LA_FUN_SIZE*(PTR_STARS_NUM+1) ||
      (getWorld(f+LA_FUN_type,4)&(HTG_TYPE_MASK|HTF_IMPORT))!=HTT_FUN ||
      (getWorld(f+LA_FUN_flags,2)&(GUEST_INTRINSIC_FLAG|GUEST_EXTERN_FLAG|GUEST_VARARGS_FLAG))!=
         ((declared ? GUEST_EXTERN_FLAG : 0)|(variadic ? GUEST_VARARGS_FLAG : 0)) ||
      getWorld(f+LA_FUN_arg_cnt,4)!=argc) return 0;
  types[0]=getWorld(f+LA_FUN_return_class,8);
  U64 link=getWorld(f+LA_FUN_member_lst_and_root,8);
  for (int j=0;j<argc;j++) {
    U8 *m=(U8 *)(U32)link;
    if (!link || link>0xffffffffU || MSize(m)!=sizeof world.member_records[0] ||
        getWorld(m+OFF_meta_mm_fun_ptr,8) || getWorld(m+OFF_meta_mm_dim+OFF_meta_dim_next,8))
      return 0;
    types[1+j]=getWorld(m+OFF_meta_mm_member_class,8);
    link=getWorld(m+OFF_meta_mm_next,8);
  }
  if (variadic && !laVarargMembers(&link,argc)) return 0;
  return !declared || !link;
}
static int unitDeferCall(PackedSignature *target) {
  // Bind forward references only after the target signature is known.
  // Reserve a two-byte unsigned LEB, including for small callers, so a
  // later definition above 127 cannot invalidate line and branch offsets.
  int caller=unit.count+1;
  int start=J.offset-1-(caller>=128);
  if (unit.deferred==ITEMS(unit.reloc) || start<=0 || J.offset>=sizeof J.main ||
      J.main[start-1]!=0x10 || J.main[start]!=(caller<128 ? caller : (caller&127)+128) ||
      (caller>=128 && J.main[start+1]!=(caller>>7))) return 0;
  if (caller<128) {
    J.main[start]|=128;
    emit(0);
  }
  struct UnitCall *r=unit.reloc+unit.deferred;
  if (!unitTypes(target->record,target->argc,r->types,1,target->variadic)) return 0;
  r->record=target->record;
  r->argc=target->argc;
  r->variadic=target->variadic;
  r->caller=unit.count+1;
  r->offset=unit.used+start;
  unit.deferred++;
  return 1;
}
static int unitResolveCalls(void) {
  for (int i=0;i<unit.deferred;i++) {
    struct UnitCall *r=unit.reloc+i;
    PackedSignature *target=unitLookup(r->record);
    U64 types[ARG_LIMIT+1];
    if (!target || target->argc!=r->argc || target->variadic!=r->variadic || target->module<=r->caller ||
        target->module>unit.count || !unitTypes(r->record,r->argc,types,0,r->variadic) ||
        r->offset<=unit.start[r->caller] ||
        r->offset+1>=unit.start[r->caller]+unit.length[r->caller] ||
        unit.bodies[r->offset-1]!=0x10 ||
        unit.bodies[r->offset]!=(128|(r->caller&127)) ||
        unit.bodies[r->offset+1]!=(r->caller>>7)) return 0;
    for (int j=0;j<=r->argc;j++) if (types[j]!=r->types[j]) return 0;
    unit.bodies[r->offset]=128|(target->module&127);
    unit.bodies[r->offset+1]=target->module>>7;
  }
  return 1;
}
static int unitAppend(PackedSignature *fn, int n) {
  int i = unit.count+1;
  if (i>=ITEMS(unit.signature) || n<1 || n>sizeof unit.bodies-unit.used) return 0;
  if (fn->record) {
    if (!packedName(unit.name[i],getWorld((U8 *)fn->record+LA_FUN_str,8))) return 0;
    for (int j=1; j<i; j++)
      if (equal(unit.name[j],unit.name[i])) return 0;
  } else unit.name[i][0] = 0;
  // Packed statement bodies reuse J.main. Retain module-relative
  // relocation slots before the next statement replaces that buffer.
  if (unit.siteCount+J.siteCount>ITEMS(unit.sites)) return 0;
  for (int j=0;j<J.siteCount;j++) {
    U32 delta=(U32)J.sites[j].addr-(U32)J.main;
    if (n<6 || delta>(U32)n-6) return 0;
    unit.sites[unit.siteCount++]=unit.used+delta;
  }
  unit.where[i] = unit.current;
  unit.start[i] = unit.used;
  unit.signature[i] = *fn;
  unit.length[i] = n;
  memcpy(unit.bodies+unit.used,J.main,n);
  unit.used += n;
  return unit.count = i;
}
#include "unitdebug.h"
#include "unitobjects.h"
// Verify the CHashGlblVar recorded by this control, including both
// names and the full extent. Bind ordinary KernelC U32[16] character
// classes and KernelB's _extern U32 status words to live guest data.
static int pfDataImport(LexSession *s,U64 data) {
  int i=0;
  while (i<s->nglobals && s->globals[i]!=data) i++;
  if (i==s->nglobals) return 0;
  U8 *h=(U8 *)(U32)data;
  char name[48], symbol[48];
  I64 table;
  if (MSize(h)!=GUEST_GLOBAL_SIZE ||
      (getWorld(h+OFF_meta_gv_type,4)&(HTG_TYPE_MASK|HTF_IMPORT))!=(HTT_GLBL_VAR|HTF_IMPORT) ||
      getWorld(h+OFF_meta_gv_data_addr,8) || getWorld(h+OFF_meta_gv_fun_ptr,8) ||
      !packedName(name,getWorld(h+OFF_meta_gv_str,8)) ||
      !packedName(symbol,getWorld(h+OFF_meta_gv_import_name,8))) return 0;
  U64 cls=getWorld(h+OFF_meta_gv_var_class,8);
  U8 *dim=h+OFF_meta_gv_dim;
  U64 count=getWorld(dim+OFF_meta_dim_total_cnt,8);
  int elements;
  ArrayShape shape={0};
  U64 flags=getWorld(h+OFF_meta_gv_flags,8),size=getWorld(h+OFF_meta_gv_size,8);
  // Compiler/Lex.HC reads the current temporary file name when the
  // caller did not provide one. Resolve the ISO record by type and
  // member layout, then fetch it from the active instance on every call.
  if (guestCompilerPass && (equal(name,"cmp") || equal(name,"uasm"))) {
    int rec=findGuestRecord(name);
    const char *label=equal(name,"cmp")?"CCmpGlbls":"CUAsmGlbls";
    if (!equal(symbol,name) || flags!=GUEST_GLOBAL_IMPORT || count!=1 ||
        size!=(equal(name,"cmp")?sizeof world.cmp[0]:sizeof world.uasm[0]) ||
        getWorld(dim+OFF_meta_dim_next,8) || (U32)rec>=CORE_RECORDS ||
        guestRecords[rec].type!=nativeType((char *)label)) return 0;
    U32 off=guestClassLookup((char *)label)-(U32)world.class_records;
    if(off>=sizeof world.class_records || off%sizeof world.class_records[0] ||
       !laFieldType(cls,off/sizeof world.class_records[0],0,1,0))return 0;
    return GLOBAL_START+rec;
  }
  if (guestCompilerPass && equal(name,"intermediate_code_table")) {
    int rec=findGuestRecord(name);
    if (!equal(symbol,name) || flags!=(GUEST_GLOBAL_IMPORT|GUEST_GLOBAL_ARRAY) ||
        count!=ITEMS(world.intermediate_code_table) || size!=sizeof world.intermediate_code_table ||
        !packedShape(dim,count,1,&elements,&shape) || shape.rank!=1 || (U32)rec>=CORE_RECORDS ||
        guestRecords[rec].type!=nativeType("CIntermediateStruct") ||
        guestRecords[rec].count!=count || cls!=guestClassLookup("CIntermediateStruct")) return 0;
    return GLOBAL_START+rec;
  }
  if (guestCompilerPass && (equal(name,"lex_zeros") || equal(name,"sys_run_level") ||
      equal(name,"sys_var_init_flag") || equal(name,"sys_var_init_val") ||
      equal(name,"cmp_type_flags_src_code"))) {
    int rec=findGuestRecord(name), array=equal(name,"cmp_type_flags_src_code");
    int ty=array ? 2 : equal(name,"sys_var_init_flag") || equal(name,"sys_var_init_val") ? UINT8 : UINT32;
    if (!equal(symbol,name) || flags!=(GUEST_GLOBAL_IMPORT|(array?GUEST_GLOBAL_ARRAY:0)) ||
        count!=1 || size!=width(ty) || (U32)rec>=CORE_RECORDS ||
        guestRecords[rec].type!=ty || guestRecords[rec].count!=array ||
        cls!=guestClassLookup(array?"I64":ty==UINT8?"U8":"U32") ||
        !packedShape(dim,count,array,&elements,&shape) || shape.rank!=array) return 0;
    return GLOBAL_START+rec;
  }
  if (equal(name,"blkdev")) {
    if (!equal(symbol,name) || flags!=GUEST_GLOBAL_IMPORT || count!=1 ||
        size!=sizeof world.blkdev[0] || getWorld(dim+OFF_meta_dim_next,8)) return 0;
    int rec=findGuestRecord(name);
    if ((U32)rec>=CORE_RECORDS || guestRecords[rec].address!=world.blkdev[0] ||
        guestRecords[rec].type!=nativeType("CBlkDevGlbls") || guestRecords[rec].count) return 0;
    U32 off=guestClassLookup("CBlkDevGlbls")-(U32)world.class_records;
    if (off>=sizeof world.class_records || off%sizeof world.class_records[0] ||
        !laFieldType(cls,off/sizeof world.class_records[0],0,1,0)) return 0;
    return GLOBAL_START+rec;
  }
  // Re-resolve user globals at every access. The owner is the current
  // task's HolyC hash entry, so destroying an importing module cannot
  // invalidate a pointer still held by another one.
  if (flags==GUEST_GLOBAL_IMPORT && count==1 && size==8 &&
      !getWorld(dim+OFF_meta_dim_next,8) && equal(symbol,name) &&
      cls==guestClassLookup("I64")) {
    Sym binding;
    if (packedGlobal(name,&binding) && binding.type==2 && !binding.shape.rank)
      return PACKED_SHARED;
    return 0;
  }
  if (cls>0xffffffffU) return 0;
  if (flags==GUEST_GLOBAL_IMPORT && count==1 && !getWorld(dim+OFF_meta_dim_next,8)) {
    // KernelB.HH declares U8 variable fill settings and U32 status
    // words. Check their exact storage, type and _extern label before
    // binding. Every generated read uses the live guest setting.
    int rec=findGuestRecord(name);
    if ((U32)rec>=CORE_RECORDS || guestRecords[rec].count) return 0;
    U8 *address=guestRecords[rec].address;
    int byte=address==world.guest_sys_var_init_flag || address==world.guest_sys_var_init_val;
    if (!byte && address!=world.sys_run_level && address!=world.sys_boot_src &&
        address!=world.mem_boot_base) return 0;
    char *type=byte ? "U8" : "U32";
    U32 expected=guestClassLookup(type);
    if (guestRecords[rec].type!=(byte ? UINT8:UINT32) || size!=(byte ? 1:4) || !expected ||
        (cls!=expected && packedScalarForward(cls)!=expected)) return 0;
    for (int j=0;j<ITEMS(importMap);j++) {
      const SystemImport *d=importMap+j;
      if (d->argc<0 && equal(d->symbol,symbol) && equal(d->target,name) &&
          equal(d->types[0],type)) return GLOBAL_START+rec;
    }
    return 0;
  }
  U32 expected=guestClassLookup("U32");
  if (!expected || (cls!=expected && packedScalarForward(cls)!=expected)) return 0;
  if (flags!=(GUEST_GLOBAL_IMPORT|GUEST_GLOBAL_ARRAY) || size!=sizeof strMaps[0] ||
      !equal(symbol,name) || !bitmapDefault(name,&table) ||
      count!=ITEMS(strMaps[0]) || !packedShape(dim,count,1,&elements,&shape) ||
      shape.rank!=1 || shape.dims[0].cnt!=count) return 0;
  for (int j=0;built[j].name;j++)
    if (!built[j].max && equal(name,built[j].name)) return built[j].id;
  return 0;
}
#include "savedunit.h"
static I64 wasmJoin(I64 address, I64 phase, U64 header, U64 size) {
  if (jitDepth+1>=COMPILER_LEVELS) return 0;
  LexSession *s = statementSession(address);
  if (!s) s=savedProjectSession(address,phase);
  if (!s) return 0;
  if (!phase) {
    if (unit.cc) return 0;
    unit.cc = address;
    unit.map = !!header;
    unit.usedRows=0;
    unit.current = (struct UnitSource){0};
    unit.init=unit.strings=unit.textUsed=0;
    unit.count = unit.used = unit.cells = unit.depthSlot = unit.siteCount = unit.deferred = 0;
    return 1;
  }
  if (phase==3 && unit.output==address)
    return unitTrace(s,header);
  if (phase==4 && unit.output==address) {
    unitCleanup();
    return 1;
  }
  if (unit.cc != address) return 0;
  if (phase==5) return unitReserveObjects();
  if (phase==6) return unitStringField(header,size);
  if (phase==7) return pfDataImport(s,header);
  if (phase==2) {
    unitLocation(s);
    return 1;
  }
  // Resolve checked calls before the private symbol table is released.
  // A failed link still needs the normal CmpJoin cleanup.
  if (phase==1 && !unitResolveCalls()) phase=-1;
  if (phase==1 && unit.init) {
    ++jitDepth;
    resetProgram(0);
    J.out=J.main;
    J.objectModule=1;
    if (!unitObjectHelpers()) phase=-1;
    --jitDepth;
  }
  unit.cc = 0;
  // HashTableDel owns the private records and their names. Release
  // auxiliary V5.03 member lists before those symbols leave scope.
  U64 root = getWorld(laCtrl(s)+LA_CC_htc+LA_HTC_glbl_hash_table,8);
  GTable *table = hashTableChecked(root);
  if (!table || table == (GTable *)guestHashTable()) return 0;
  for (int i=0; i<=table->mask; i++) {
    U64 entry = ((U64 *)(U32)table->body)[i];
    ChainWalk walk = {0};
    while (entry && stepChain(&walk,entry)) {
      GHash *h = checkedHash(entry,HASH_BASE);
      if (!h) return 0;
      // The generic table destructor only owns the name and header.
      // Release the ISO import label and any anonymous callback header.
      if ((h->type&HTF_IMPORT) && (h->type&(HTT_FUN|HTT_GLBL_VAR)) &&
          MSize((U8 *)h)>=LA_FUN_import_name+8)
        guestFree(getWorld((U8 *)h+LA_FUN_import_name,8));
      if (h->type&HTT_GLBL_VAR) {
        if (MSize((U8 *)h)==GUEST_GLOBAL_SIZE) {
          U64 fp=getWorld((U8 *)h+OFF_meta_gv_fun_ptr,8);
          if (fp && fp<=0xffffffffU && heapRemaining((U8 *)(U32)fp)>=LA_FUN_SIZE) {
            U64 base=fp-((U8 *)(U32)fp)[LA_FUN_ptr_stars_cnt]*LA_FUN_SIZE;
            if (base<=0xffffffffU && MSize((U8 *)(U32)base)==LA_FUN_SIZE*(PTR_STARS_NUM+1) &&
                !getWorld((U8 *)(U32)base+LA_FUN_str,8)) {
              isoRoutine("ClassMemberLstDel",base,0,0,0,0,0);
              guestFree(base);
            }
          }
        }
        pfReleaseVariable((U8 *)h);
      }
      if ((h->type&HTT_CLASS) && MSize((U8 *)h)==sizeof world.class_records[0])
        isoRoutine("ClassMemberLstDel",entry,0,0,0,0,0);
      if ((h->type & HTT_FUN) && MSize((U8 *)h) == LA_FUN_SIZE*(PTR_STARS_NUM+1))
        isoRoutine("ClassMemberLstDel", entry,0,0,0,0,0);
      entry = h->next;
    }
  }
  if (phase != 1 || s->errors || getWorld(laCtrl(s)+LA_CC_error_cnt,8)) return 0;
  // The original AOT control owns the output bytes. Copy the exact
  // prefix before CmpJoin releases its bin and the compiler changes J.
  if (!header || header>0xffffffffU || !size || size>sizeof unitPrefix ||
      available(header,0)<(int)size) return 0;
  memcpy(unitPrefix,(U8*)(U32)header,size);
  unitPrefixBytes=size;
  ++jitDepth;
  resetProgram(0);
  J.out = J.main;
  J.nfunc = unit.count;
  J.objectModule = 1;
  memcpy(J.body,unit.bodies,unit.used);
  J.siteCount=unit.siteCount;
  for (int i=0;i<J.siteCount;i++) J.sites[i].addr=J.body+unit.sites[i];
  // Top-level statements execute in file order when the caller invokes f.
  // A definition by itself has no side effect.
  int result = 0;
  for (int i=1; i<=unit.count; i++) {
    StrCpy(J.functions[i].name,unit.name[i]);
    J.start[i] = unit.start[i];
    J.length[i] = unit.length[i];
    if (unit.signature[i].record || (unit.init && (i==unit.init || i==unit.init+1))) continue;
    if (result) drop();
    for (int j=0; j<7; j++) integer(0);
    rawCall(i);
    result = unit.signature[i].result;
  }
  if (!result) integer(0);
  emit(11);
  int n = programModule();
  if (n) n=unitNames();
  U32 module = saveModule(n,result == RT_F64 ? RT_F64 : RT_I64,0,-1,0);
  --jitDepth;
  if (module) {
    unit.output=address;
    unit.traceIndex=1;
    unit.traceRow=0;
    if (unit.map) unitDebugMap();
  }
  return module;
}
