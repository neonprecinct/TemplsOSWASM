// HolyC keeps packed records and 8-byte pointer fields. Each pointer level
// adds PTR to a base type. The low word describes the final object.
enum {
  PTR = 65536,
  UINT8 = 20,
  INT8,
  UINT16,
  INT16,
  UINT32,
  INT32,
  UINT64,
  BOOL8,
  DC_T,
  REAL_T = 37,
  VEC2_T,
  VEC3_T,
  VEC3I_T,
  VEC2I_T,
  VEC3L_T,
  VEC2L_T,
  DATE64_T = 44,
  COLOR32_T,
  COLOR16_T,
  RECORD_T = 30
};
static int isClass(int ty) { return (U32)(ty-CLASS_T) < CLASS_SLOTS; }
static int isRecord(int ty) { return ty >= RECORD_T && ty < RECORD_T + 6; }
static int vectorType(int t) { return t >= VEC2_T && t <= VEC2L_T; }
static int vectorItem(int t) { return t <= VEC3_T ? REAL_T : t <= VEC2I_T ? INT32 : 2; }
static int vectorCount(int t) { return t == VEC2_T || t == VEC2I_T || t == VEC2L_T ? 2 : 3; }
static int type(char *s) {
  if (equal(s, "F64"))
    return REAL_T;
  if (equal(s, "Complex") || equal(s, "CD2"))
    return VEC2_T;
  if (equal(s, "CD3"))
    return VEC3_T;
  if (equal(s, "CD3I32"))
    return VEC3I_T;
  if (equal(s, "CD2I32"))
    return VEC2I_T;
  if (equal(s, "CD3I64"))
    return VEC3L_T;
  if (equal(s, "CD2I64"))
    return VEC2L_T;
  if (equal(s, "CDate"))
    return DATE64_T;
  if (equal(s, "CColorROPU32"))
    return COLOR32_T;
  if (equal(s, "CColorROPU16"))
    return COLOR16_T;
  if (equal(s, "I0"))
    return 1;

  if (equal(s, "U0"))
    return 1;
  if (equal(s, "I64") || equal(s,"I64i"))
    return 2;
  // A complete ISO CDC declaration gives this source ordinary packed
  // records. Bare forward declarations still use the compositor ABI.
  if (!aotActive && equal(s,"CDC"))
    for (int j=J.ns-1;j>=0;j--)
      if (J.structs[j].first>=0 && equal(s,J.structs[j].name)) return CLASS_T+j;
  const char *t[] = {"U8", "I8", "U16", "I16", "U32", "I32", "U64", "Bool", "CDC"};
  for (int i = 0; i < ITEMS(t); i++)
    if (equal(s, t[i]))
      return UINT8 + i;
  // The raw scalar bases of the subinteger unions in KernelA.HH.
  if ((s[0]=='U' || s[0]=='I') && s[1]>='0' && s[1]<='9') {
    const char *raw[]={"U8i","I8i","U16i","I16i","U32i","I32i","U64i"};
    for (int i=0;i<ITEMS(raw);i++)
      if (equal(s,raw[i])) return UINT8+i;
  }
  for (int i = J.ns - 1; i >= 0; i--)
    if (equal(s, J.structs[i].name))
      return i + CLASS_T;
  for (int i = 0; i < 6; i++)
    if (equal(s, records[i].name))
      return RECORD_T + i;
  return nativeType(s);
}
static int width(int ty) {
  if (ty == COLOR16_T)
    return 2;
  if (ty == COLOR32_T)
    return 4;
  if (nativeRecord(ty))
    return nativeClasses[ty - 256].size;
  if (vectorType(ty))
    return vectorCount(ty) * width(vectorItem(ty));
  if (isClass(ty))
    return ty - CLASS_T < J.ns ? J.structs[ty - CLASS_T].n : 0;
  if (isRecord(ty))
    return records[ty - RECORD_T].size;
  if (ty == BOOL8)
    return 1;
  if (ty >= UINT8 && ty < UINT64)
    return 1 << ((ty - UINT8) / 2);
  return 8;
}
static int classBase(int ty) {
  if (nativeRecord(ty))
    return nativeClasses[ty - 256].base;
  if (isClass(ty) && ty - CLASS_T < J.ns)
    return J.structs[ty - CLASS_T].base;
  return 0;
}
static int aggregate(int ty) {
  return ((isClass(ty) || nativeRecord(ty)) && !classBase(ty)) || isRecord(ty) ||
         vectorType(ty);
}
static int signedWidth(int ty) {
  int base = classBase(ty);
  if (base)
    ty = base;
  return (ty == INT8 || ty == INT16 || ty == INT32) ? -width(ty) : width(ty);
}
static int pointerType(int ty) {
  while (accept('*'))
    ty += PTR;
  return ty;
}
static void narrow(int ty) {
  int bits = width(ty) * 8;
  if (bits >= 64 || bits <= 0)
    return;
  if (signedWidth(ty) < 0) {
    integer(64 - bits);
    emit(134);
    integer(64 - bits);
    emit(135);
  } else {
    integer((1LL << bits) - 1);
    emit(131);
  }
}
static int constant(I64 *value) {
  if (nameis("mp_cnt")) {
    *value = aotActive ? 1 : sethCount;
    return 1;
  }
  if (K == TK_I64) {
    *value = TOK.v;
    J.i++;
    return 1;
  }
  for (int i = 0; names[i].name; i++)
    if (nameis(names[i].name)) {
      *value = names[i].value;
      return 1;
    }
  for (int i = 0; i < 16; i++)
    if (nameis(colorName(i))) {
      *value = i;
      return 1;
    }
  if (K == TK_NAME && findConstant(TOK.s, value)) {
    J.i++;
    return 1;
  }
  return 0;
}
// A first preprocessor pass for numeric and string object-like macros.
// Keep source offsets for diagnostics and leave unsupported directives intact.
static void preprocess() {
  int n = J.numMacros, out = 0;
  for (int i = 0; i < J.nt && !J.err; i++) {
    Token *t = &J.t[i];
    if (t->k == TK_STR)
      t->v = (aotActive ? aotLiteral : (U32)J.str) + t->v;
    if (t->k == '#' && i + 3 < J.nt && equal(t[1].s, "define") && t[2].k == TK_NAME &&
        (t[3].k == TK_I64 || t[3].k == TK_F64 || t[3].k == TK_STR)) {
      if (n == 128) {
        J.i = i;
        bad();
        return;
      }
      // Store the definition outside of the compacted output.
      J.macros[n] = t[2];
      J.macros[n].k = t[3].k;
      J.macros[n].v =
          t[3].k == TK_STR ? (aotActive ? aotLiteral : (U32)J.str) + t[3].v : t[3].v;
      n++;
      i += 3;
      continue;
    }
    if (t->k == TK_NAME)
      for (int j = n - 1; j >= 0; j--)
        if (equal(t->s, J.macros[j].s)) {
          t->k = J.macros[j].k;
          t->v = J.macros[j].v;
          break;
        }
    J.t[out++] = *t;
  }
  J.numMacros = n;
  J.t[out] = J.t[J.nt];
  J.nt = out;
}
