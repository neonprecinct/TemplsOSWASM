// Backend for V5.03 U() and Un() listings. The only input is an address
// token for this compilation's HolyC procedures, never guest machine code.
// Positions are byte offsets into the emitted Wasm instruction stream.
static const char *const wasmNames[] = {
    [0]="unreachable","nop","block","loop","if","else",
    [11]="end","br","br_if","br_table",[15]="return","call",
    [26]="drop","select",[32]="local.get","local.set","local.tee","global.get","global.set",
    [65]="i32.const","i64.const",[69]="i32.eqz","i32.eq","i32.ne","i32.lt_s","i32.lt_u",
    "i32.gt_s","i32.gt_u","i32.le_s","i32.le_u","i32.ge_s","i32.ge_u",
    [80]="i64.eqz","i64.eq","i64.ne","i64.lt_s","i64.lt_u","i64.gt_s",
    "i64.gt_u","i64.le_s","i64.le_u","i64.ge_s","i64.ge_u",
    [97]="f64.eq","f64.ne","f64.lt","f64.gt","f64.le","f64.ge",
    [103]="i32.clz","i32.ctz","i32.popcnt","i32.add","i32.sub","i32.mul",
    "i32.div_s","i32.div_u","i32.rem_s","i32.rem_u","i32.and","i32.or",
    "i32.xor","i32.shl","i32.shr_s","i32.shr_u","i32.rotl","i32.rotr",
    [121]="i64.clz","i64.ctz","i64.popcnt","i64.add","i64.sub","i64.mul",
    "i64.div_s","i64.div_u","i64.rem_s","i64.rem_u","i64.and","i64.or",
    "i64.xor","i64.shl","i64.shr_s","i64.shr_u","i64.rotl","i64.rotr",
    [153]="f64.abs","f64.neg","f64.ceil","f64.floor","f64.trunc","f64.nearest",
    "f64.sqrt","f64.add","f64.sub","f64.mul","f64.div","f64.min","f64.max",
    "f64.copysign","i32.wrap_i64",[172]="i64.extend_i32_s","i64.extend_i32_u",
    [185]="f64.convert_i64_s","f64.convert_i64_u",[189]="i64.reinterpret_f64",
    [191]="f64.reinterpret_i64"
  };
// Wasm branch-table labels are unsigned LEB128 depths. Consume the whole
// vector and the default even when only part of a long row fits on screen.
static int wasmDepth(const U8 *body,U32 length,U32 *next,U32 *value) {
  U32 n=0;
  for (int shift=0;shift<32;shift+=7) {
    if (*next>=length) return 0;
    U32 b=body[(*next)++];
    if (shift==28 && (b&0xf0)) return 0;
    n|=(b&127)<<shift;
    if (!(b&128)) { *value=n; return 1; }
  }
  return 0;
}
static char *wasmDecimal(char *out,U64 value) {
  char digits[20];
  int n=0;
  do { digits[n++]='0'+value%10; value/=10; } while(value);
  while(n)*out++=digits[--n];
  return out;
}
#include "aotlisting.h"
static I64 wasmLine(I64 buffer, I64 cursor, I64 justIns) {
  U8 *line = checked(buffer,128,1), *state = checked(cursor,8,1);
  if (!line || !state) return 0;
  const U64 tag = 0x5741534D00000000ULL;
  const U64 extendedTag = 0x5741534500000000ULL;
  const U64 linkedTag = 0x5741534100000000ULL;
  U64 address = getWorld(state,8);
  U32 id = address, offset = 0;
  if ((address & 0xffffffff00000000ULL) == tag) {
    id = (address >> 24) & 255;
    if (id>=128)id=JIT_SLOTS+(id-128);
    offset = address & 0xffffff;
  } else if ((address & 0xffffffff00000000ULL) == extendedTag) {
    id=(address>>20)&4095;
    if (id<128 || id>=JIT_SLOTS)return 0;
    offset=address&0xfffff;
  } else if ((address & 0xffffffff00000000ULL) == linkedTag) {
    id=NATIVE_ID+((address>>20)&4095);
    offset=address&0xfffff;
  } else if (address > 0xffffffffU) return 0;
  else if (id >= CB_BUILTIN && id < CB_BUILTIN+NATIVE_ID) {
    int idx=listingBuiltin(id-CB_BUILTIN);
    if(idx<0)return 0;
    id=NATIVE_ID+idx;
  } else if (id > J.nfunc && id-NATIVE_ID >= ITEMS(nativeDecls)) {
    // Prompt-created CHashFun records have their own validated modules.
    // Accept either an ordinary callback handle or that exact exe_addr.
    U32 slot = id - CB_PACKED;
    if (slot >= ITEMS(guestExpressions))
      for (slot=0; slot<ITEMS(guestExpressions); ++slot)
        if (packedSignatures[slot].module == id) break;
    if (slot >= ITEMS(guestExpressions)) return 0;
    // An active translation can have more than 127 local procedures.
    // Packed addresses and local IDs remain distinct across Ui calls.
    id = JIT_SLOTS + slot;
  }
  const U8 *body;
  U32 length;
  char name[48];
  if (id && id <= J.nfunc) {
    length = J.length[id];
    body = J.body + J.start[id];
    StrCpy(name, J.functions[id-1].name);
  } else if (id >= JIT_SLOTS && id-JIT_SLOTS < ITEMS(guestExpressions)) {
    PackedSignature *sig = packedSignatures + (id-JIT_SLOTS);
    if (!sig->record || sig != pfLookup(sig->record)) return 0;
    ExpressionModule *m = expressionAt(sig->module);
    if (!m || m != guestExpressions+(id-JIT_SLOTS) ||
        m->instructionBytes < 1 || m->instructionBytes > m->length ||
        !packedName(name, getWorld((U8 *)sig->record+LA_FUN_str,8))) return 0;
    length = m->instructionBytes;
    body = m->image + m->length - length;
  } else if (id-NATIVE_ID<ITEMS(nativeDecls)) {
    U32 idx=id-NATIVE_ID;
    body=aotListing(idx,&length);
    if (!body || StrLen(nativeDecls[idx].name)>=sizeof name)return 0;
    StrCpy(name,nativeDecls[idx].name);
  } else return 0;
  if (offset >= length) return 0;
  U32 next = offset;
  int op = body[next++];
  // Use the same sorted CInst array the V5.03 compiler built at startup.
  // Only consult it for a byte from a known, validated Wasm function.
  // Keep the private module image out of the guest address space. The
  // checked output line provides a single byte of scratch storage.
  *line=op;
  I64 handle=isoRoutine("InstEntryFind",(U32)line,0,64,0,0,0);
  if (!handle) return 0;
  GHash *entry=checkedHash(handle-OFF_opcode_ins,OFF_opcode_ins+16);
  if (!entry) return 0;
  char *mnemonic=literal(entry->str);
  if (memoryFault || StrLen(mnemonic)>24) return 0;
  int operand = getWorld((U8*)entry+OFF_opcode_ins+OFF_inst_modifier,1);
  if (operand>4) return 0;
  int index = operand==1, constant = operand==2;
  U64 value = 0;
  char *result = NULL;
  if (index || constant) {
    U32 shift = 0;
    int byte;
    do {
      if (shift >= 64 || next >= length) return 0;
      byte = body[next++];
      value |= (U64)(byte & 127) << shift;
      shift += 7;
    } while (byte & 128);
    if (constant && shift < 64 && (byte & 64)) value |= ~0ULL << shift;
  } else if (operand==3) {
    if (next >= length) return 0;
    switch (body[next++]) {
      case 0x40: break;
      case 0x7f: result=" (result i32)"; break;
      case 0x7e: result=" (result i64)"; break;
      case 0x7c: result=" (result f64)"; break;
      default: return 0;
    }
  }
  char *out = (char *)line;
  if (!offset && !justIns) {
    StrCpy(out, "Wasm ");
    StrCpy(out+5, name);
    out += StrLen(out);
    *out++ = '\n';
  }
  if (!justIns) {
    out = (char *)StrPrintHex((U8 *)out,offset,5);
    *out++ = ' ';
  }
  StrCpy(out,mnemonic);
  out += StrLen(out);
  if (result) { StrCpy(out,result); out+=StrLen(out); }
  if (operand==4) {
    U32 count,depth;
    if (!wasmDepth(body,length,&next,&count) || count>=length-next) return 0;
    int clipped=0;
    for (U32 i=0;i<count;i++) {
      if (!wasmDepth(body,length,&next,&depth)) return 0;
      if (out-(char *)line<82) {
        *out++=' ';
        out=wasmDecimal(out,depth);
      } else clipped=1;
    }
    if (!wasmDepth(body,length,&next,&depth)) return 0;
    if (clipped) { StrCpy(out," ..."); out+=4; }
    StrCpy(out," default "); out+=9;
    out=wasmDecimal(out,depth);
  } else if (constant || index) {
    *out++ = ' ';
    if ((I64)value < 0) { *out++ = '-'; value = 0 - value; }
    out=wasmDecimal(out,value);
  }
  *out++ = '\n';
  *out = 0;
  if (id>=NATIVE_ID)
    putWorld(state, linkedTag | ((U64)(id-NATIVE_ID)<<20) | next, 8);
  else if (id>=JIT_SLOTS)
    putWorld(state, tag | ((U64)(128+id-JIT_SLOTS)<<24) | next, 8);
  else if (id>=128)
    putWorld(state, extendedTag | ((U64)id<<20) | next, 8);
  else
    putWorld(state, tag | ((U64)id << 24) | next, 8);
  return next - offset;
}
