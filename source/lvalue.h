// Address-producing operands remain on the Wasm value stack across nested
// subexpressions. A single bounds-checked load or update completes the lvalue.
static void beginMemory(int op) {
  setlocal(119);
  integer(op);
  local(119);
}
static int addressCall(int index) {
  if (J.serviceAdapters && !J.recordCalls)return index;
  beginMemory(index==ADAPT_INDEX ? MEM_INDEX : MEM_UPDATE);
  return 0;
}
static void endAddressCall(int index,int n) {
  if (index)callAdapter(index);
  else service(n);
}
static void readAt(int ty) {
  int w=signedWidth(ty);
  if (J.serviceAdapters && !J.recordCalls)
    for (int i=0;i<ITEMS(readWidths);i++)
      if (w==readWidths[i]) {
        callAdapter(ADAPT_READ+i);
        return;
      }
  beginMemory(MEM_READ);
  integer(w);
  service(2);
}
static int assignment() {
  int op = K;
  if (accept('=') || accept(TK_PLUS) || accept(TK_MINUS) || accept(TK_TIMES) ||
      (op >= TK_DIVIDE && op <= TK_RSHIFT && accept(op)))
    return op;
  return 0;
}
static int resultType(int ty);
static void memoryValue(int ty, int pre) {
  int op = pre ? 0 : assignment();
  if (op) {
    int method=addressCall(ADAPT_UPDATE);
    if (method && (op==TK_DIVIDE || op==TK_MODULO)) {
      emit(34);emit(119); // local.tee the checked address for readback
    }
    integer(signedWidth(ty));
    if (op==TK_DIVIDE || op==TK_MODULO) {
      // The checked address stays below both operands. Compute first:
      // a failed division must leave the target unchanged.
      local(119);
      readAt(ty);
      expression(255);
      typedBin(updateOp(op),resultType(ty),J.kind);
      coerce(ty);
      narrow(ty);
      integer('=');
      endAddressCall(method,4);
      return;
    }
    expression(255);
    if (ty<PTR && ty!=REAL_T && J.kind==RT_F64 &&
        (op==TK_PLUS || op==TK_MINUS || op==TK_TIMES)) {
      // Mat4x4Scale's m[i]*=s promotes the old integer before
      // multiplying. Preserve the address across the RHS, read once
      // and narrow only the result, as for scalar locals.
      setlocal(118);
      drop(); // width
      setlocal(119);
      local(119);
      integer(signedWidth(ty));
      local(119);
      readAt(ty);
      local(118);
      typedBin(updateOp(op),resultType(ty),J.kind);
      coerce(ty);
      narrow(ty);
      integer('=');
      endAddressCall(method,4);
      return;
    }
    coerce(ty);
    narrow(ty);
    if (ty >= PTR && (op == TK_PLUS || op == TK_MINUS)) {
      integer(width(ty - PTR));
      emit(126);
    }
    integer(op + (ty == REAL_T ? 1024 : 0));
    endAddressCall(method,4);
    return;
  }
  int step = pre ? pre : accept(TK_INC) ? 1 : accept(TK_DEC) ? -1 : 0;
  if (step) {
    int method=addressCall(ADAPT_STEP);
    integer(signedWidth(ty));
    integer(ty == REAL_T ? realBits(step) : step * (ty >= PTR ? width(ty - PTR) : 1));
    integer(TK_PLUS + (ty == REAL_T ? 1024 : 0));
    integer(!pre);
    endAddressCall(method,5);
  } else
    readAt(ty);
}
static int fieldInfo(int ty, int *offset, int *array, const ArrayShape **shape) {
  if (shape) *shape = NULL;
  *array = 0;
  *offset = 0;
  if (nativeRecord(ty)) {
    int member = K == TK_NAME ? nativeMember(ty, TOK.s, offset, array) : 0;
    if (member) {
      J.i++;
      return member;
    }
    bad();
    return 0;
  }
  if (vectorType(ty)) {
    for (int k = 0; k < vectorCount(ty); k++) {
      if (nameis(k == 0 ? "x" : k == 1 ? "y" : "z")) {
        *offset = k * width(vectorItem(ty));
        return vectorItem(ty);
      }
    }
    bad();
    return 0;
  }
  if (isRecord(ty)) {
    Record *r = records + ty - RECORD_T;
    for (int k = 0; k < 6 && r->fields[k]; k++) {
      if (nameis(r->fields[k]))
        return r->widths[k] == 4 ? INT32 : UINT8;
      *offset += r->widths[k];
    }
  } else if (isClass(ty) && ty - CLASS_T < J.ns) {
    Structure *st = J.structs + (ty - CLASS_T);
    for (int i = st->first; i < st->last; i++) {
      Field *f = J.fields + i;
      if (nameis(f->name)) {
        *offset = f->offset;
        *array = f->count;
        if (shape && f->shape.rank) *shape = &f->shape;
        // CGrGlbls is parsed before GrDC completes the CDC forward
        // declaration. Its device pointers refer to the now-complete
        // packed class, never to a compositor handle.
        if (f->type>=PTR && (f->type&(PTR-1))==DC_T)
          return f->type-DC_T+type("CDC");
        return f->type;
      }
    }
    if (st->parent)
      return fieldInfo(st->parent, offset, array, shape);
  }
  bad();
  return 0;
}
// Support the HolyC integer views q.i16[k] and q.i32[k].u8[j].
static void views(int bytes) {
  while (accept('.')) {
    if (K != TK_NAME || (TOK.s[0] != 'i' && TOK.s[0] != 'u')) {
      bad();
      return;
    }
    int sign = TOK.s[0] == 'i', bits = decimal(TOK.s + 1);
    if ((bits != 8 && bits != 16 && bits != 32 && bits != 64) || bits > bytes * 8) {
      bad();
      return;
    }
    J.i++;
    need('[');
    expression(255);
    need(']');
    integer(bits);
    emit(126);
    emit(136);
    if (bits < 64) {
      integer(64 - bits);
      emit(134);
      integer(64 - bits);
      emit(sign ? 135 : 136);
    }
    bytes = bits / 8;
  }
}
static int resultType(int ty) {
  return ty == REAL_T ? RT_F64 : ty == UINT64 || ty >= PTR || callbackType(ty) ? ty : 2;
}
static int castAhead() {
  return K == '(' && J.i + 1 < J.nt && J.t[J.i + 1].k == TK_NAME && type(J.t[J.i + 1].s);
}
static int castType() {
  need('(');
  int t = consumeType();
  need(')');
  return t;
}
static const U8 *screenGrid(int id);
static void reference(Sym *v, int addr, int deref, int pre) {
  int ty = v->type, id = v->id;
  const ArrayShape *shape = v->shape.rank ? &v->shape : NULL;
  int axis = 0, pointerElement = 0, indexedBytes=0;
  int array = shape ? shape->dims[0].cnt : v->count;
  int inmem = array || aggregate(ty) || v->boxed;
  if (inmem)
    loadvar(id);
  while (!J.err && (K == '[' || K == '.' || K == TK_ARROW || castAhead())) {
    if (castAhead()) {
      int target = castType();
      if (array) {
        array = 0;
        shape = NULL;
        inmem = 0;
        id = 127;
      }
      // A typed view of pointer-indexed bytes, e.g. p[i](U16), may
      // span several elements. memoryAccess validates the complete width
      // against the live allocation. A constant index into a declared
      // array also has a proven remaining span, limited to the same row.
      if (inmem && width(target) > width(ty) && ((!pointerElement && indexedBytes<width(target)) || width(target)>8)) {
        bad();
        return;
      }
      ty = target;
      continue;
    }
    if (K == '.' && !array && !nativeRecord(ty) && !isClass(ty) && !isRecord(ty) &&
        !vectorType(ty)) {
      if (inmem || (id >= 256 && id < 511)) {
        if (!inmem)
          integer((U32)&env->v[id - 256]);
        inmem = 1;
        J.i++;
        int bytes = width(ty);
        if (ty == DATE64_T && nameis("date")) {
          integer(4);
          emit(124);
          ty = INT32;
          continue;
        }
        if (ty == DATE64_T && nameis("time")) {
          ty = UINT32;
          continue;
        }
        if (ty == COLOR32_T && (is("c0") || is("c1"))) {
          integer(is("c1") ? 2 : 0);
          emit(124);
          J.i++;
          ty = COLOR16_T;
          continue;
        }
        if (ty == COLOR16_T && (is("color") || is("rop"))) {
          integer(is("rop"));
          emit(124);
          J.i++;
          ty = UINT8;
          continue;
        }
        if (nameis("u8"))
          ty = UINT8;
        else if (nameis("i8"))
          ty = INT8;
        else if (nameis("u16"))
          ty = UINT16;
        else if (nameis("i16"))
          ty = INT16;
        else if (nameis("u32"))
          ty = UINT32;
        else if (nameis("i32"))
          ty = INT32;
        else {
          bad();
          return;
        }
        array = bytes / width(ty);
        if (!array || K != '[') {
          bad();
          return;
        }
        continue;
      }
      loadvar(id);
      views(width(ty));
      return;
    }
    if (inmem && !array && K == TK_ARROW && ty == DC_T + PTR) {
      // A static slot, array or record contains a CDC handle. Keep the
      // resolved handle on a scratch local for read-modify-write operations.
      readAt(ty);
      setlocal(124);
      graphicsField(124, addr, pre);
      return;
    }
    if (!inmem && K == TK_ARROW && ty == DC_T + PTR) {
      graphicsField(id, addr, pre);
      return;
    }
    if (accept('[')) {
      pointerElement = !array;
      indexedBytes = 0;
      if (array > 0 && K==TK_I64 && J.t[J.i+1].k==']' && TOK.v>=0 && TOK.v<array &&
          width(ty)>0 && width(ty)<=8)
        indexedBytes=(array-TOK.v)*width(ty);
      if (!array) {
        if (ty < PTR) {
          bad();
          return;
        }
        if (inmem)
          readAt(ty);
        else
          loadvar(id);
        ty -= PTR;
      }
      int method=addressCall(ADAPT_INDEX);
      exprAs(2);
      need(']');
      // PrsUnaryModifier uses each dimension's trailing element count
      // as a stride. Validate this subscript before advancing to the next.
      const U8 *grid = shape == &v->shape && shape->rank == 2 ? screenGrid(id) : NULL;
      if (grid) {
        // Viewport-sized global arrays retain packed rows. Use the very
        // same TEXT_COLS and TEXT_ROWS services as their HolyC bounds.
        if (axis)
          integer(width(ty));
        else {
          integer(1366); service(0);
          integer(width(ty) * grid[1]); emit(126);
        }
        integer(axis ? 1366 : 1367); service(0);
        integer(grid[axis]); emit(126);
      } else {
        integer(width(ty) * (shape ? shape->dims[axis].total_cnt : 1));
        // [0] members can use only the remaining bytes in the live
      // allocation. Keep a positive bound to reject negative indices.
      integer(array<0 ? 0x7fffffff : array);
      }
      endAddressCall(method,4);
      inmem = 1;
      if (shape && ++axis < shape->rank)
        array = shape->dims[axis].cnt;
      else {
        shape = NULL;
        array = 0;
      }
    } else {
      if (accept(TK_ARROW)) {
        if (ty < PTR) {
          bad();
          return;
        }
        if (inmem)
          readAt(ty);
        else
          loadvar(id);
        ty -= PTR;
      } else
        need('.');
      int offset;
      indexedBytes = pointerElement = 0;
      int shifted = isClass(ty) && ty - CLASS_T < J.ns && J.structs[ty - CLASS_T].negative;
      ty = fieldInfo(ty, &offset, &array, &shape);
      if (ty==1 && !addr && !castAhead()) { bad(); return; }
      axis = 0;
      if (shape) array = shape->dims[0].cnt;
      if (offset < 0 || shifted) {
        // A negative displacement is only valid from an interior
        // pointer into that same allocation. Never wrap a raw address.
        int method=addressCall(ADAPT_INDEX);
        integer(offset);
        integer(1);
        integer(0);
        endAddressCall(method,4);
      } else if (offset || !J.serviceAdapters) {
        integer(offset);
        emit(124);
      }
      inmem = 1;
    }
  }
  // Postfix binds more tightly than unary *. In *p++ the pointer
  // advances while the old address remains available for a load or store.
  if (deref && !array && ty >= PTR && (K == TK_INC || K == TK_DEC)) {
    if (inmem)
      memoryValue(ty, 0);
    else {
      int sign = K == TK_INC ? 1 : -1;
      J.i++;
      loadvar(id);
      loadvar(id);
      integer(sign * width(ty - PTR));
      emit(124);
      storevar(id);
    }
    ty -= PTR;
    deref--;
    inmem = 1;
  }
  while (array && deref) {
    deref--;
    if (shape && ++axis < shape->rank)
      array = shape->dims[axis].cnt;
    else
      array = 0;
  }
  while (deref-- > 0) {
    // PrsExpression2 only steps to the preceding class for a pointer.
    // A raw 64-bit address (e.g. LexFirstRem's _len) retains its width.
    // PrsClassNew gives an unbased record RT_PTR, even at zero
    // pointer stars. Explicit *record consumes its pointer-sized head
    // word first. Both reads still pass through checked guest memory.
    if (inmem && aggregate(ty) && width(ty)>=8) ty=2;
    int raw = ty == 2 || ty == UINT64;
    if (ty < PTR && !raw) {
      bad();
      return;
    }
    if (inmem)
      readAt(ty);
    else
      loadvar(id);
    inmem = 1;
    if (!raw)
      ty -= PTR;
  }
  if (inmem) {
    J.kind = (addr || array) ? ty + PTR : 2;
    sourceClass(ty);
    if (addr || array || aggregate(ty))
      return;
    memoryValue(ty, pre);
    sourceClass(ty);
    J.kind = resultType(ty);
    return;
  }
  if (addr) {
    if (id < 256 || id >= 511) {
      bad();
      return;
    }
    integer((U32)&env->v[id - 256]);
    J.kind = ty + PTR;
    return;
  }
  J.kind = resultType(ty);
  int op = pre ? 0 : assignment();
  if (op) {
    if (op != '=')
      loadvar(id);
    expression(255);
    if (ty >= PTR && (op == TK_PLUS || op == TK_MINUS)) {
      integer(width(ty - PTR));
      emit(126);
    }
    if (op != '=')
      typedBin(updateOp(op), resultType(ty), J.kind);
    coerce(ty);
    narrow(ty);
    storevar(id);
    loadvar(id);
    J.kind = resultType(ty);
    sourceClass(ty);
    return;
  }
  int step = pre ? pre : accept(TK_INC) ? 1 : accept(TK_DEC) ? -1 : 0;
  if (step) {
    if (!pre)
      loadvar(id);
    loadvar(id);
    integer(step * (ty >= PTR ? width(ty - PTR) : 1));
    typedBin(IC_ADD, resultType(ty), 2);
    narrow(ty);
    storevar(id);
    if (pre)
      loadvar(id);
  } else {
    loadvar(id);
    narrow(ty);
  }
  J.kind = resultType(ty);
  sourceClass(ty);
}
// A grouped dereference remains an lvalue through its closing parenthesis.
// In *p++ the pointer moves. In (*p)++ the pointee changes. Keep the
// address on the Wasm stack so even (*p++)++ evaluates p just once.
static int groupedDeref() {
  int at = J.i, prefix = K;
  if (prefix == TK_INC || prefix == TK_DEC || prefix == '&')
    at++;
  if (at >= J.nt || J.t[at].k != '(')
    return 0;
  int first = at;
  while (first < J.nt && J.t[first].k == '(')
    first++;
  if (first >= J.nt || J.t[first].k != '*')
    return 0;
  int depth = first - at, end = first;
  while (depth && ++end < J.nt) {
    if (J.t[end].k == '(') depth++;
    if (J.t[end].k == ')') depth--;
  }
  if (end + 1 >= J.nt)
    return 0;
  int op = J.t[end + 1].k;
  if (at == J.i && op != '=' && op != '.' &&
      !(op >= TK_INC && op <= TK_TIMES) && !(op >= TK_DIVIDE && op <= TK_RSHIFT))
    return 0;
  // Parse only the operand of unary *, leaving binary expressions such
  // as (*p+1) ineligible for a store. Calls through (*fn)(...) use atom.
  J.i = first + 1;
  expression(0);
  for (int i = at; i < first && !J.err; ++i)
    need(')');
  if (J.err || J.i != end + 1 || J.kind < PTR) {
    bad();
    return 1;
  }
  Sym object = {.id = 127, .type = J.kind - PTR, .boxed = 1};
  reference(&object, prefix == '&', 0, prefix == TK_INC ? 1 : prefix == TK_DEC ? -1 : 0);
  return 1;
}
