// Parse a packed object size or field offset without emitting any memory
// accesses. In PrsSizeOf each array contributes its full element count.
static I64 objectMeasure(int offsetMode) {
  need('(');
  if (K != TK_NAME) {
    bad();
    return 0;
  }
  char *item = TOK.s;
  J.i++;
  Sym *v = lookup(J.locals, J.local, item);
  if (!v)
    v = lookup(env->vars, env->count, item);
  int ty = v ? v->type : type(item);
  // A local declaration carries the original layout, including views
  // of scalar storage and types represented by handles in live calls.
  if (!v && !isClass(ty))
    for (int i=J.ns-1;i>=0;i--)
      if (J.structs[i].last>=0 && equal(J.structs[i].name,item)) {
        ty=CLASS_T+i;
        break;
      }
  int count = v ? v->count : 0, axis = 0, offset = 0;
  const ArrayShape *shape = v && v->shape.rank ? &v->shape : NULL;
  if (!ty) {
    int i = findGuestRecord(item);
    if (i >= 0) {
      ty = guestRecords[i].type;
      count = guestRecords[i].count;
      if (guestRecords[i].shape.rank)
        shape = &guestRecords[i].shape;
    }
  }
  Sym packed;
  if (!ty && packedGlobal(item, &packed)) {
    ty = packed.type;
    count = packed.count;
    shape = packed.shape.rank ? &packed.shape : NULL;
  }
  if (offsetMode && K != '.') {
    bad();
    return 0;
  }
  while (!J.err && (K == '.' || (!offsetMode && K == '['))) {
    if (accept('[')) {
      // The operand of sizeof is unevaluated. Require a complete subscript.
      if (K == ']' || (!count && ty < PTR)) {
        bad();
        return 0;
      }
      int level = 1;
      while (K && level) {
        if (K == ';' || K == '{' || K == '}') {
          bad();
          return 0;
        }
        if (K == '[') level++;
        if (K == ']') level--;
        J.i++;
      }
      if (level) bad();
      if (!count)
        ty -= PTR;
      else if (shape && axis + 1 < shape->rank)
        count = shape->dims[axis++].total_cnt;
      else
        count = 0;
    } else {
      need('.');
      int off = 0;
      int member=K==TK_NAME ? layoutMember(ty,TOK.s,&off,&count) : 0;
      if (member) {
        ty=member;
        shape=NULL;
        J.i++;
      } else ty=fieldInfo(ty, &off, &count, &shape);
      offset += off;
      axis = 0;
    }
  }
  int bytes = count<0 ? 0 : layoutWidth(ty);
  if (!offsetMode && accept('*')) {
    while (accept('*')) {}
    bytes = 8;
    count = 0;
  } else if (!ty && !offsetMode) {
    if (equal(item, "CMemUnused"))
      bytes = 16;
    else
      bad();
  }
  need(')');
  return offsetMode ? offset : bytes * (count ? count : 1);
}

// Fold integer extents with the compiler's operator table. No dynamic
// calls, loads, side effects or wrapped products during allocation.
static int extentMultiply(I64 *x, I64 y) {
  U64 ax = *x < 0 ? 0ULL - (U64)*x : (U64)*x;
  U64 ay = y < 0 ? 0ULL - (U64)y : (U64)y;
  U64 limit = (1ULL << 63) - ((*x < 0) == (y < 0));
  if (ax && ay > limit / ax)
    return 0;
  *x *= y;
  return 1;
}
static int activeGlobalSize(char *name,I64 *value);
static int extentExpr(int limit, I64 *out, int depth) {
  return numberExpr(limit,out,depth,NULL);
}

// Defaults may use floating literals and constants. Preserve integer
// subexpressions until a floating operand actually participates. A NULL
// result-kind pointer keeps extents and layout assertions integer-only.
static int numberExpr(int limit,I64 *out,int depth,int *real) {
  if (depth > 40 || J.err)
    return 0;
  I64 x;
  int unary = K,rx=0;
  if (real && (K==TK_F64 || (K==TK_NAME && realConstant(TOK.s,&x)))) {
    if (K==TK_F64) x=TOK.v;
    rx=1;
    J.i++;
  } else if (accept('(')) {
    if (!numberExpr(255,&x,depth+1,real ? &rx : NULL))
      return 0;
    need(')');
  } else if (real && K=='-' && J.i+1<J.nt && J.t[J.i+1].k==TK_I64 &&
             (U64)J.t[J.i+1].v==(1ULL<<63)) {
    // KernelA's I64_MIN spells the magnitude with the high bit set.
    // Consume it as a single negative literal in a typed default. Keep
    // the checked subtraction below for array extents and expressions.
    x=J.t[J.i+1].v;
    J.i+=2;
  } else if (accept('+') || accept('-') || accept('~') || accept('!')) {
    if (!numberExpr(0,&x,depth+1,real ? &rx : NULL)) return 0;
    if (rx) {
      if (unary=='-') x=realBits(-realValue(x));
      if (unary=='!') { x=!realValue(x); rx=0; }
      if (unary=='~') return 0;
    } else {
      if (unary == '-' && __builtin_sub_overflow(0LL, x, &x)) return 0;
      if (unary == '~') x = ~x;
      if (unary == '!') x = !x;
    }
  } else if (J.layoutActive && accept('$')) {
    x=J.layoutOffset;
  } else if (nameis("sizeof"))
    x = objectMeasure(0);
  else if (nameis("offset"))
    x = objectMeasure(1);
  else if (is("MaxI64") || is("MinI64")) {
    int maximum = is("MaxI64");
    J.i++;
    need('(');
    if (!extentExpr(255, &x, depth + 1))
      return 0;
    need(',');
    I64 other;
    if (!extentExpr(255, &other, depth + 1))
      return 0;
    need(')');
    if (maximum ? other > x : other < x)
      x = other;
  } else if (!aotActive && (is("TEXT_COLS") || is("TEXT_ROWS"))) {
    // Freeze the grid used to dimension guest arrays until that compilation
    // ends. A page resize cannot enlarge an existing guest allocation.
    J.layerCols=TEXT_COLS;
    J.layerRows=TEXT_ROWS;
    x=is("TEXT_COLS") ? J.layerCols : J.layerRows;
    J.i++;
  } else if (nameis("mp_cnt"))
    x=aotActive ? SETH_CPUS : sethCount;
  else if (!constant(&x)) {
    if (K!=TK_NAME || !activeGlobalSize(TOK.s,&x)) return 0;
    J.i++;
  }
  // HolyC postfix casts reinterpret the same eight bytes. KernelA
  // encodes pi, exp_1 and finite limits using integer payloads. Change
  // only the operand class here, before unary or infix arithmetic.
  while (real && K=='(' && J.i+2<J.nt && J.t[J.i+1].k==TK_NAME &&
         J.t[J.i+2].k==')') {
    int cast=type(J.t[J.i+1].s);
    if (cast!=REAL_T && cast!=2) break;
    rx=cast==REAL_T;
    J.i+=3;
  }
  int chain = 0, matched = 1;
  while (!J.err) {
    U32 entry = cmp.binary_ops[K], prec = (entry >> 16) & ~3, op = entry & 65535;
    if (!entry || prec > limit)
      break;
    // A run of relational comparisons shares its middle operands.
    if (chain && prec != PREC_CMP && prec != PREC_CMP2) {
      x = matched;
      rx = chain = 0;
    }
    J.i++;
    I64 y;
    int ry=0;
    if (!numberExpr(prec-1,&y,depth+1,real ? &ry : NULL)) return 0;
    if (rx || ry) {
      F64 a=rx ? realValue(x) : (F64)x, b=ry ? realValue(y) : (F64)y;
      rx=1;
      if ((op==IC_DIV || op==IC_MOD) && !b) return 0;
      switch (op) {
      case IC_ADD: x=realBits(a+b); break;
      case IC_SUB: x=realBits(a-b); break;
      case IC_MUL: x=realBits(a*b); break;
      case IC_DIV: x=realBits(a/b); break;
      case IC_MOD: x=realBits(realMod(a,b)); break;
      case IC_SHL: x=(U64)realBits(a)<<(realBits(b)&63); break;
      case IC_SHR: x=(I64)realBits(a)>>(realBits(b)&63); break;
      case IC_EQU_EQU: case IC_NOT_EQU: case IC_LESS: case IC_GREATER:
      case IC_LESS_EQU: case IC_GREATER_EQU:
        if (!chain) matched=1;
        matched &= op==IC_EQU_EQU ? a==b : op==IC_NOT_EQU ? a!=b :
                   op==IC_LESS ? a<b : op==IC_GREATER ? a>b :
                   op==IC_LESS_EQU ? a<=b : a>=b;
        chain=1;
        rx=ry;
        x=y;
        break;
      default: return 0;
      }
      continue;
    }
    switch (op) {
    case IC_ADD:
      if (__builtin_add_overflow(x, y, &x)) return 0;
      break;
    case IC_SUB:
      if (__builtin_sub_overflow(x, y, &x)) return 0;
      break;
    case IC_MUL:
      if (!extentMultiply(&x, y)) return 0;
      break;
    case IC_DIV:
    case IC_MOD:
      if (!y || (x == (I64)(1ULL << 63) && y == -1)) return 0;
      x = op == IC_DIV ? x / y : x % y;
      break;
    case IC_SHL:
      if ((U64)y > 62 || !extentMultiply(&x, 1LL << y)) return 0;
      break;
    case IC_SHR:
      if ((U64)y > 63) return 0;
      x >>= y;
      break;
    case IC_EQU_EQU:
    case IC_NOT_EQU:
    case IC_LESS:
    case IC_GREATER:
    case IC_LESS_EQU:
    case IC_GREATER_EQU:
      if (!chain)
        matched = 1;
      matched &= op == IC_EQU_EQU ? x == y : op == IC_NOT_EQU ? x != y :
                 op == IC_LESS ? x < y : op == IC_GREATER ? x > y :
                 op == IC_LESS_EQU ? x <= y : x >= y;
      chain = 1;
      x = y;
      break;
    case IC_AND: x &= y; break;
    case IC_OR: x |= y; break;
    case IC_XOR: x ^= y; break;
    default: return 0;
    }
  }
  if (real) *real=chain ? 0 : rx;
  *out = chain ? matched : x;
  return !J.err;
}

// KW_ASSERT consumes only the expression and leaves its first lookahead
// for the surrounding parser. Remove no other tokens, including when an
// assertion appears between an if and the statement it controls.
static void foldLayoutAssertions(void) {
  int kept = 0, count = 0;
  while (J.i < J.nt && !J.err) {
    if (accept(LX_LAYOUT_ASSERT)) {
      I64 value;
      if (++count > 256 || !extentExpr(255, &value, 0)) {
        bad();
        return;
      }
      if (!value)
        J.warnings++;
    } else {
      if (kept != J.i)
        J.t[kept] = J.t[J.i];
      kept++;
      J.i++;
    }
  }
  if (kept != J.nt)
    J.t[kept] = J.t[J.nt];
  J.nt = kept;
  J.i = 0;
}

static int byteString(int ty) {
  return (ty == UINT8 || ty == INT8) && K == TK_STR;
}
// Only the leading extent may be inferred. Nested rows are one item each.
static int inferredCount(int ty) {
  if (K != '=' || J.i + 1 >= J.nt)
    return 0;
  if ((ty == UINT8 || ty == INT8) && J.t[J.i+1].k == TK_STR)
    return J.t[J.i+1].literalLen;
  // For [] PrsVarInit2 always uses a closing brace as its sentinel,
  // even if the opening brace was omitted.
  int level = 0, items = 0, item = 0;
  int first=J.i+1+(J.t[J.i+1].k=='{');
  for (int i = first; i < J.nt; i++) {
    int k = J.t[i].k;
    if (!level && k == '}')
      return items + item;
    if (k==';' || level<0) return 0;
    if (!level && k == ',') {
      items += item;
      item = 0;
    } else {
      item = 1;
      if (k == '{' || k == '(' || k == '[') level++;
      if (k == '}' || k == ')' || k == ']') level--;
    }
  }
  return 0;
}
// Accommodate a 1024 by 1024 grid of three F64 components in the
// browser heap. Validate products by division before multiplying.
enum { MAX_ARRAY_BYTES = 24 * 1024 * 1024 };
static int arrayLength(int ty, ArrayShape *shape) {
  int total = 1, bytes = width(ty), infer = 0;
  shape->rank = 0;
  while (accept('[')) {
    I64 count = 1;
    if (K == ']' && !shape->rank)
      infer = 1;
    else if (!extentExpr(255, &count, 0)) {
      bad();
      return 0;
    }
    if (shape->rank == ITEMS(shape->dims) || count < 1 ||
        count > 1048576 / total || bytes <= 0 || count > (MAX_ARRAY_BYTES / bytes) / total) {
      bad();
      return 0;
    }
    need(']');
    if (J.err) return 0;
    for (int i = 0; i < shape->rank; i++)
      shape->dims[i].total_cnt *= count;
    shape->dims[shape->rank].cnt = count;
    shape->dims[shape->rank++].total_cnt = 1;
    total *= count;
  }
  if (infer) {
    int count = inferredCount(ty);
    if (count < 1 || count > 1048576 / total || count > (MAX_ARRAY_BYTES / bytes) / total) {
      bad();
      return 0;
    }
    shape->dims[0].cnt = count;
    total *= count;
  }
  return shape->rank ? total : 0;
}

// Recursive row initializers from the array branch of PrsVarInit2.
// NEW_OBJECT starts zeroed, including the tail of a partly initialized row.
static void arrayString(Sym *s, int start, int capacity) {
  int len = TOK.literalLen;
  if (!len || len - 1 > capacity) {
    bad();
    return;
  }
  integer(MEMCOPY);
  loadvar(s->id);
  integer(start);
  emit(124);
  integer(TOK.v);
  integer(len > capacity ? capacity : len);
  service(3);
  drop();
  J.i++;
}
// PrsVarInit2 uses the same packed member order for a standalone
// record and for each element of a record array. Work only with
// members whose complete layout is known to the source compiler.
static int initializerMember(int ty,int i,Field *field) {
  if (isClass(ty) && ty - CLASS_T<J.ns) {
    const Structure *s=J.structs + (ty - CLASS_T);
    if (s->first<0 || s->parent || s->base || s->first+i>=s->last) return 0;
    *field=J.fields[s->first+i];
  } else if (nativeRecord(ty)) {
    const NativeClass *s=nativeClasses+ty-256;
    if (s->base || s->begin+i>=s->end) return 0;
    const NativeField *f=nativeFields+s->begin+i;
    field->offset=f->offset;
    field->type=f->type;
    field->count=f->count;
    if (f->count) {
      field->shape.rank=1;
      field->shape.dims[0].cnt=f->count;
      field->shape.dims[0].total_cnt=1;
    }
  } else if (vectorType(ty)) {
    if (i>=vectorCount(ty)) return 0;
    field->type=vectorItem(ty);
    field->offset=i*width(field->type);
  } else if (isRecord(ty)) {
    const Record *s=records+ty-RECORD_T;
    if (i>=ITEMS(s->fields) || !s->fields[i]) return 0;
    for (int j=0;j<i;j++) field->offset+=s->widths[j];
    field->type=s->widths[i]==4 ? INT32 : UINT8;
  } else return 0;
  return 1;
}

// A packed byte run is observable only after its literals have been
// assigned. Group adjacent immediate bytes into one checked store. Stop
// before expressions or nested rows, which can read earlier fields.
static int byteRun(int id,int offset,int limit) {
  U64 packed=0;
  int count=0;
  while (count<limit && count<8) {
    int at=J.i+2*count;
    if (at+1>=J.nt || J.t[at].k!=TK_I64) break;
    int next=J.t[at+1].k;
    if (next!=',' && next!='}') break;
    packed|=(U64)(U8)J.t[at].v<<(count*8);
    count++;
    if (next!=',') break;
  }
  if (count<2) return 0;
  int bytes=count>=8 ? 8 : count>=4 ? 4 : 2;
  integer(MEM_UPDATE);
  loadvar(id);
  integer(offset);
  emit(124);
  integer(bytes);
  integer(packed);
  integer('=');
  service(4);
  drop();
  J.i+=2*bytes-1;
  return bytes;
}

// PrsVarInit2 also accepts flat scalar data for a fixed-size class
// member. Only the containing class may consume its closing brace.
enum { ARRAY_BRACED, ARRAY_BARE, ARRAY_MEMBER };
static void arrayAt(Sym *s, int axis, int start, int base, int bare);
static void classValues(int id, int ty, int base) {
  if (++J.depth>64 || width(ty)<=0) { bad(); return; }
  need('{');
  int member=0,end=0;
  while (!J.err && K!='}') {
    Field item={0},*f=&item;
    if (!initializerMember(ty,member++,f) || f->offset!=end || f->count<0) {
      bad(); return;
    }
    if (f->type==1) continue;
    I64 bytes=(I64)width(f->type)*(f->count ? f->count : 1);
    if (bytes<1 || bytes>width(ty)-end) { bad(); return; }
    end+=bytes;
    int field = base + f->offset;
    if (f->count) {
      Sym part = {.id = id, .type = f->type, .count = f->count, .shape = f->shape};
      if (f->shape.rank == 1 && byteString(f->type))
        arrayString(&part, field, f->count);
      else
        arrayAt(&part, 0, 0, field, K=='{' ? ARRAY_BRACED : ARRAY_MEMBER);
    } else if (aggregate(f->type))
      classValues(id, f->type, field);
    else {
      if (width(f->type) > 8) { bad(); return; }
      integer(MEM_UPDATE);
      loadvar(id);
      integer(field);
      emit(124);
      integer(signedWidth(f->type));
      exprAs(f->type);
      integer('=');
      service(4);
      drop();
    }
    if (!accept(',')) break;
  }
  need('}');
  J.depth--;
}
static void arrayAt(Sym *s, int axis, int start, int base, int bare) {
  int stride = s->shape.dims[axis].total_cnt, ty = s->type;
  int end = start + s->shape.dims[axis].cnt * stride, idx = start;
  if (!bare) need('{');
  while (K != '}' && !J.err) {
    if (idx >= end) {
      bad();
      return;
    }
    int packed=width(ty)==1 && !aggregate(ty) && K==TK_I64 ?
        byteRun(s->id,base+idx,end-idx) : 0;
    if (packed) {
      idx+=packed;
    } else if (K == '{' && axis + 1 == s->shape.rank && aggregate(ty)) {
      classValues(s->id, ty, base + idx++ * width(ty));
    } else if (K == '{' || (axis + 2 == s->shape.rank && byteString(ty))) {
      if (axis + 1 == s->shape.rank || (idx - start) % stride) {
        bad();
        return;
      }
      if (K == '{')
        arrayAt(s, axis + 1, idx, base, 0);
      else
        arrayString(s, base + idx, stride);
      idx += stride;
    } else {
      if (width(ty) > 8) {
        bad();
        return;
      }
      integer(MEM_UPDATE);
      loadvar(s->id);
      integer(base + idx++ * width(ty));
      emit(124);
      integer(signedWidth(ty));
      exprAs(ty);
      integer('=');
      service(4);
      drop();
    }
    // Fixed-length unbraced data ends after the specified element
    // count. Preserve a following comma for the next declarator.
    if (bare && idx==end) break;
    if (!accept(',')) break;
  }
  if (bare) {
    if (idx!=end) { bad(); return; }
    if (bare==ARRAY_MEMBER) return;
    if (K==',' && J.i+1<J.nt && J.t[J.i+1].k=='}') J.i++;
    accept('}');
  } else need('}');
}
static void arrayValues(Sym *s, int axis, int start) {
  arrayAt(s, axis, start, 0, K!='{');
}
