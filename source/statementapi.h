// The public compiler API operates on V5.03's packed queue. Only scalar
// class references are admitted to the numeric emitter. No guest address
// becomes a compiler-internal pointer or an executable instruction stream.
static U32 scalarClass(int raw) {
  return getWorld(world.cmp[0] + OFF_cmp_internal_types + 8 * raw, 8);
}
static int numericOp(int op) {
  switch (op) {
  case IC_SIZEOF:
  case IC_PUSH_CMP:
  case IC_END_EXP:
  case IC_IMM_I64:
  case IC_IMM_F64:
  case IC_HOLYC_TYPECAST:
  case IC_POWER:
  case IC_NOT:
  case IC_COM:
  case IC_UNARY_MINUS:
  case IC_ADD:
  case IC_SUB:
  case IC_MUL:
  case IC_DIV:
  case IC_MOD:
  case IC_SHR:
  case IC_SHL:
  case IC_AND:
  case IC_OR:
  case IC_XOR:
  case IC_AND_AND:
  case IC_OR_OR:
  case IC_XOR_XOR:
  case IC_LESS:
  case IC_LESS_EQU:
  case IC_GREATER:
  case IC_GREATER_EQU:
  case IC_EQU_EQU:
  case IC_NOT_EQU:
  case IC_RETURN_VAL2:
  case IC_RET:
  case IC_NOP1:
  case IC_NOP2:
    return 1;
  }
  return 0;
}
static LexSession *statementSession(I64 address) {
  for (int i = 0; i < ITEMS(lexSessions); i++) {
    LexSession *s = lexSessions + i;
    if (s->view && address == (U32)laCtrl(s) && s->owner == Fs &&
        MSize((U8 *)s->view) == laBytes(s))
      return s;
  }
  return NULL;
}
// A bad packed pointer must abort the current CCmpCtrl without trapping
// the outer AOT command loop before it releases the statement module.
static int statementMemoryFault;
static I64 statementCall(I64 address, I64 module) {
  LexSession *s = statementSession(address);
  if (!s) return 0;
  I64 value = callExpression(module);
  if (!memoryFault) return value;
  memoryFault = 0;
  statementMemoryFault = 1;
  putWorld(laCtrl(s) + LA_CC_error_cnt,++s->errors,8);
  putWorld(laCtrl(s) + LA_CC_token,0,8);
  return 0;
}
static I64 saveModule(int length, int type, I64 typeOut, int strings, U32 routine) {
  int limit = routine ? sizeof routineImages[0] : sizeof expressionImages[0];
  if (length < 1 || length > limit || strings > (int)sizeof expressionStrings[0] ||
      (routine && strings > 0) || jitDepth >= COMPILER_LEVELS ||
      (typeOut && !checked(typeOut, 8, 1))) return 0;
  int slot = freeModuleSlot(routine != 0);
  if (slot < 0) return 0;
  ExpressionModule *m = guestExpressions + slot;
  if (!(m->guest = MAlloc(length, NULL))) return 0;
  moduleStorage(slot);
  m->routine = routine;
  m->length = length;
  // In a separately retained PrsFun module, the scalar routine is the
  // final body. Record the actual length after emitting its epilogue.
  m->instructionBytes = routine ? J.offset : 0;
  m->owner = Fs;
  m->depth = jitDepth;
  m->literals = strings > 0 ? strings : 0;
  if (strings > 0)
    memcpy(m->strings, J.str, strings);
  m->functions = strings < 0 ? 0 : J.nfunc;
  memcpy(m->guest, code, length);
  memcpy(m->image, code, length);
  if (typeOut)
    putWorld((U8 *)(U32)typeOut, type, 8);
  return (U32)m->guest;
}
#include "packedfun.h"
static I64 emitPackedIC(I64 address, I64 sizeOut, I64 typeOut) {
  LexSession *s = statementSession(address);
  if (!s && unit.cc==address) s=savedProjectSession(address,8);
  // The mounted data parser compiles expressions on a task-heap Lex.HC
  // record. Only its numeric queues are self-contained. Functions, globals
  // and control-flow records need the compact session's symbol metadata.
  if ((!s && !mountedLexer(address)) || (sizeOut && !checked(sizeOut, 8, 1)))
    return 0;
  U8 *controller = (U8 *)(U32)address;
  U8 *head = controller + LA_CC_coc + LA_COC_coc_head;
  U64 fun = getWorld(controller + LA_CC_htc + LA_HTC_fun, 8);
  int object=unit.cc==address && !(getWorld(controller+LA_CC_flags,8)&LA_CCF_EXE_BLK);
  // LexExpression2Bin pushes its own COC for function expressions and
  // global array bounds alike. It returns a fresh callable module,
  // neither the outer procedure nor a top-level object initializer.
  if (s && object) {
    U64 older=getWorld(controller+LA_CC_coc+LA_COC_coc_next,8);
    U64 entry=getWorld(head,8), end=getWorld(head+8,8);
    if (older && older<=0xffffffffU && MSize((U8 *)(U32)older)==LA_COC_SIZE &&
        entry && entry<=0xffffffffU && end && end<=0xffffffffU &&
        MSize((U8 *)(U32)entry)==LA_IC_SIZE && MSize((U8 *)(U32)end)==LA_IC_SIZE &&
        getWorld((U8 *)(U32)entry+OFF_meta_ic_ic_code,2)!=IC_ENTER &&
        getWorld((U8 *)(U32)end+OFF_meta_ic_ic_code,2)==IC_RET) {
      U64 prev=getWorld((U8 *)(U32)end+OFF_meta_ic_last,8);
      if (prev && prev<=0xffffffffU && MSize((U8 *)(U32)prev)==LA_IC_SIZE &&
          getWorld((U8 *)(U32)prev+OFF_meta_ic_ic_code,2)==IC_RETURN_VAL2)
        fun=object=0;
    }
  }
  if (!s && (fun || object)) return 0;
  // Nested constant expressions must also use the installed backend.
  if ((guestCompilerPass || compilerSealed) && !s) return 0;
  if (fun || object || (guestCompilerPass || compilerSealed))
    return emitPackedFunction(s,head, fun, sizeOut, typeOut, object);
  U64 next = getWorld(head, 8), last = (U32)head;
  static CCmpCtrl scratch;
  CCmpCtrl *cc = &scratch;
  memset(cc, 0, sizeof *cc);
  COCInit(cc);
  count = coc_count = 0;
  int returns = 0, done = 0;
  while (next != (U32)head) {
    if (count >= ITEMS(ir) - 2 || next > 0xffffffffU || !next || done)
      return 0;
    U8 *entry = (U8 *)(U32)next;
    if (MSize(entry) < LA_IC_SIZE || getWorld(entry + OFF_meta_ic_last, 8) != last)
      return 0;
    int op = getWorld(entry + OFF_meta_ic_ic_code, 2);
    if (!s && !numericOp(op)) return 0;
    if (s && op==IC_IMM_I64 && s->nglobals && !returns)
      return emitPackedFunction(s,head,0,sizeOut,typeOut,0);
    if (s && (op==IC_LABEL || op==IC_BR_ZERO || op==IC_BR_NOT_ZERO || op==IC_JMP ||
         op==IC_SWITCH || op==IC_NOBOUND_SWITCH ||
         op == IC_CALL_START || op == IC_ABS_ADDR || op==IC_RIP || op == IC_STR_CONST || (op>=IC_SQR && op<=IC_ATAN)) && !returns)
      return emitPackedFunction(s,head, 0, sizeOut, typeOut, 0);
    if (!numericOp(op) || (returns && op != IC_RET))
      return 0;
    if (op == IC_END_EXP)
      op = IC_NOP1;
    if (op == IC_RETURN_VAL2)
      returns++;
    if (op == IC_RET)
      done = 1;
    I64 cls = getWorld(entry + OFF_meta_ic_ic_class, 8);
    CHashClass *type = NULL;
    if (cls) {
      for (int t = RT_I8; t <= RT_F64; t++)
        if (scalarClass(t) == cls && cmp.internal_types[t])
          type = cmp.internal_types[t];
      if (!type)
        return 0;
    }
    if (op == IC_IMM_I64 && (!type || type->raw_type == RT_F64))
      type = cmp.internal_types[RT_I64];
    if (op == IC_IMM_F64)
      type = cmp.internal_types[RT_F64];
    if (op == IC_HOLYC_TYPECAST && !type)
      return 0;
    U64 flags = getWorld(entry + OFF_meta_ic_ic_flags, 8);
    int prec = getWorld(entry + OFF_meta_ic_ic_precedence, 2);
    CIntermediateCode *it =
        ICAdd(cc, op + ((I64)prec << 16), getWorld(entry + OFF_meta_ic_ic_data, 8), type);
    if (flags & LA_ICF_PUSH_CMP)
      it->ic_flags |= ICF_PUSH_CMP;
    if (flags & LA_ICF_POP_CMP)
      it->ic_flags |= ICF_POP_CMP;
    if (it->ic_flags)
      cc->chain = 1;
    if (op == IC_POWER)
      cc->uses_power = 1;
    if (type && type->raw_type == RT_F64)
      cc->uses_float = 1;
    last = next;
    next = getWorld(entry, 8);
  }
  if (returns != 1 || !done || last != getWorld(head + 8, 8))
    return 0;
  I64 size = 0, type = RT_I64;
  if (!COCCompile(cc, &size, NULL, &type))
    return 0;
  putWorld(controller + LA_CC_pass, cc->pass, 8);
  if (sizeOut)
    putWorld((U8 *)(U32)sizeOut, size, 8);
  I64 addr=saveModule(size,type,typeOut,-1,0);
  if (addr && numericFaultByte) {
    ExpressionModule *m=expressionAt(addr);
    if (m && numericFaultByte<m->length) m->faultByte=numericFaultByte;
  }
  return addr;
}
// The AOT parser consumes complete numeric statements. The bootstrap
// compiler still handles names and calls that require the session symbol table.
static char *scalarEnd(char *p) {
  int n = 0, depth = 0;
  while (*p && *p != ';' && n++ < 480) {
    if (*p == '(') {
      if (++depth > 48)
        return NULL;
    } else if (*p == ')') {
      if (--depth < 0)
        return NULL;
    } else if (*p == '0' && (p[1] == 'x' || p[1] == 'X')) {
      p += 2;
      if (!char_bmp_hex_numeric(upper(*p)))
        return NULL;
      while (char_bmp_hex_numeric(upper(*p)) && n++ < 480)
        p++;
      continue;
    } else if (char_bmp_dec_numeric(*p)) {
      while (char_bmp_dec_numeric(*p) && n++ < 480)
        p++;
      if (*p == '.') {
        p++;
        while (char_bmp_dec_numeric(*p) && n++ < 480)
          p++;
      }
      if (*p == 'e' || *p == 'E') {
        p++;
        if (*p == '-' || *p == '+')
          p++;
        if (!char_bmp_dec_numeric(*p))
          return NULL;
      }
      continue;
    } else if (*p != ' ' && *p != '\t' && *p != '+' && *p != '-' && *p != '*' && *p != '/' &&
               *p != '%' && *p != '&' && *p != '|' && *p != '^' && *p != '!' && *p != '~' &&
               *p != '<' && *p != '>' && *p != '=')
      return NULL;
    p++;
  }
  return depth == 0 && *p == ';' ? p + 1 : NULL;
}
// Copy one token from the persistent lexer into the general Wasm
// statement compiler. The first token of the following statement stays
// live in CCmpCtrl. Embedded sprite attachments use the file compiler.
static int statementToken(CCmpCtrl *cc, int k) {
  if (k == LX_ERROR || k == LX_TK_INS_BIN || J.nt >= TOKEN_LIMIT)
    return 0;
  Token *t = J.t + J.nt;
  *t=(Token){.s="", .k=compilerToken(k)};
  if (k == LX_TK_IDENT)
    t->s = tokenName(cc->ident);
  else if (k == LX_TK_I64 || k == LX_TK_F64 || k == LX_TK_CHAR_CONST) {
    t->v = cc->cur_i64;
    if (k == LX_TK_CHAR_CONST)
      t->literalLen = -1;
  } else if (k == LX_TK_ELLIPSIS)
    t->v = 3;
  else if (k == LX_TK_STR) {
    int n = cc->cur_str_len;
    if (n <= 0 || n > sizeof J.str - J.sl)
      return 0;
    if (J.nt && t[-1].k == TK_STR) {
      memcpy(J.str + J.sl - 1, cc->str_buf, n);
      t[-1].literalLen += n - 1;
      J.sl += n - 1;
      return 1;
    }
    t->v = J.sl;
    t->literalLen = n;
    memcpy(J.str + J.sl, cc->str_buf, n);
    J.sl += n;
  }
  J.nt++;
  return 1;
}
static Environment savedStatement[COMPILER_LEVELS];
static I64 parseStatement(I64 address, I64 typeOut, I64 flags) {
  LexSession *s = statementSession(address);
  // A saved compiler owns its lexer and PrsStmt loop. It must not
  // consume the same token a second time in the compact parser.
  if (!s && unit.cc==address && savedProjectSession(address,2)) return 0;
  if (!s)
    return LA_INVALID_PTR;
  CCmpCtrl *cc = &s->cc;
  U64 state = getWorld(laCtrl(s) + LA_CC_flags, 8);
  int k = cc->token, oldFile = compilingFile;
  I64 out = LA_INVALID_PTR;
  if (!k || s->errors || (flags & ~LA_CMPF_PRS_SEMICOLON) || jitDepth + 1 >= COMPILER_LEVELS)
    goto error;
  if (unit.cc == address && !(state&LA_CCF_EXE_BLK)) return 0;
  if (k == ';') {
    k = laToken(s);
    goto done;
  }
  if (s->promptExpressions) return 0;
  if ((k == LX_TK_I64 || k == LX_TK_F64 || k == '(' || k == '-' || k == '~' || k == '!') &&
      scalarEnd(cc->start))
    return 0;
  if ((k==LX_TK_IDENT || k==LX_TK_STR || k==LX_TK_CHAR_CONST || pfExprHead(k)) && packedDefinition(cc))
    return 0;
  ++jitDepth;
  compilingFile = 0;
  savedStatement[jitDepth] = *env;
  nestedArgs[jitDepth] = -1;
  beginLexProgram();
  int p = 0, b = 0, square = 0, ok = 0;
  int isDo = k == LX_TK_IDENT && equal(cc->ident, "do");
  char *start = cc->start;
  while (k && !J.err) {
    if (!statementToken(cc, k))
      break;
    int prev = k;
    if (k == '(')
      p++;
    else if (k == ')')
      p--;
    if (k == '{')
      b++;
    else if (k == '}')
      b--;
    if (k == '[')
      square++;
    else if (k == ']')
      square--;
    if (p < 0 || b < 0 || square < 0)
      break;
    k = laToken(s);
    if (!p && !square && !b && (prev == ';' || prev == '}')) {
      if (k == LX_TK_IDENT && (equal(cc->ident, "else") || equal(cc->ident, "catch") ||
                               (isDo && equal(cc->ident, "while"))))
        continue;
      ok = 1;
      break;
    }
  }
  J.t[J.nt]=(Token){.s=""};
  // Preserve the packed lexer's active definitions for names embedded
  // in DolDoc text as well as for ordinary identifier expansion.
  if (ok && cc->def_count) {
    copyLexDefs(displayMacros+jitDepth,cc);
    J.numDefines=cc->def_count;
  }
  int size = ok ? finishProgram() : 0;
  if (size && !J.ask && !J.suspend) {
    if (J.definitionsOnly && start >= s->source && start < s->source + s->end &&
        cc->start > start && cc->start <= s->source + s->end && J.nfunc) {
      int base = StrLen(env->definitions), n = cc->start - start;
      if (n > 0 && base + n + 2 < sizeof env->definitions) {
        memcpy(env->definitions + base, start, n);
        StrCpy(env->definitions + base + n, "\n");
      }
    }
    out = saveModule(size,
                     J.result == RT_F64 ? RT_F64
                     : J.result         ? RT_I64
                                        : LX_RT_I0,
                     typeOut, J.sl, 0);
  } else
    out = 0;
  if (!out)
    *env = savedStatement[jitDepth];
  jitDepth--;
  compilingFile = oldFile;
  if (!out)
    goto error;
done:
  if (k == LX_ERROR)
    goto error;
  laSync(s, state, k);
  return out;
error:
  ++s->errors;
  cc->token = 0;
  laSync(s, state, 0);
  return LA_INVALID_PTR;
}
