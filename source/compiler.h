typedef struct {
  I64 stk[512], stk2[512], ptr, ptr2;
} CPrsStk;
typedef struct cls {
  int ptr_stars_cnt, raw_type, size, type;
  const char *str;
  struct cls *fwd_class;
} CHashClass;
typedef struct ic {
  struct ic *next, *last;
  int ic_code, ic_precedence;
  I64 ic_flags, ic_line;
  union {
    I64 ic_data;
    U64 bits;
    F64 value;
  };
  CHashClass *ic_class, *ic_class2;
  struct {
    struct ic *arg1_tree, *arg2_tree;
    CHashClass *arg1_class, *arg2_class;
  } t;
} CIntermediateCode;
typedef struct {
  int type, user_data0;
} CHashGeneric;
typedef struct code_ctrl {
  struct code_ctrl *coc_next;
  CIntermediateCode coc_head;
} CCodeCtrl;
typedef struct file_desc {
  struct file_desc *next;
  char *buf, *buf_ptr, *line_start;
  int depth, line_num, last;
  I16 system_header, window_source;
  char *macro_origin;
  char full_name[512];
} CLexFile;
typedef struct {
  char *name, *data;
  int length;
} LexDefine;
enum { LEX_DEFINE_LIMIT=3072, LEX_BUCKETS=1024 };
typedef struct {
  // Offsets are relative to text, so nested compilers can copy a
  // definition set without rebasing pointers into another invocation.
  struct { U16 name,data,length,prev; } defs[LEX_DEFINE_LIMIT];
  U16 bucket[LEX_BUCKETS];
  char text[65536];
} LexDefineArena;

typedef struct {
  CCodeCtrl coc;
  CHashGeneric *hash_entry;
  int pass, uses_intrinsic;
  CLexFile file[17], *lex_include_stk;
  char *start, ident[48];
  U8 *str_buf;
  int dollar_cnt, cur_str_len, str_cap;
  int last_line_num, pmt_line;
  char *ptr;
  int token, last, flags, chain, uses_float, uses_power;
  union {
    U64 cur_i64;
    F64 cur_f64;
  };
  // LexExtStr peeks at most one raw token, without crossing file boundaries.
  CLexFile saved_file, *lex_prs_stk;
  int def_count, def_size, expansions, expanded_bytes;
  LexDefine resolved;
  int warning_count;
  I64 class_dol_offset;
  char help_index[512], help_file[512];
  int condition_depth, inactive, condition[64], pending_token, evaluated;
  // Used entries are initialized on demand by the directive scanner.
  LexDefineArena arena;
} CCmpCtrl;
static struct {
  CHashClass *internal_types[15];
  U32 binary_ops[512], lex_ops[512], dual_U16_tokens1[512], dual_U16_tokens2[512],
      dual_U16_tokens3[512];
  U64 compiled_lines;
} cmp;
#define RT_I64 10
#define RT_U64 11
#define ICF_PUSH_CMP 4
#define RT_F64 14
#define CCF_LAST_WAS_DOT 32
#define ICF_RES_TO_F64 8
#define ICF_RES_TO_INT 16
#define ICF_DO_F64 32
#define ICF_KEEP_MIDDLE 64
#define ICF_COMPARE_UNSIGNED 128
#define ICF_START_AND 256
#define ICF_START_OR 512
#define ICF_START_XOR 1024
#define ECF_HAS_PUSH_CMP 1
#define ICF_POP_CMP 1
static CIntermediateCode ir[4096];
static int count;
static void QueIns(CIntermediateCode *i, CIntermediateCode *prev) {
  i->last = prev;
  i->next = prev->next;
  prev->next->last = i;
  prev->next = i;
}
static void QueInit(CIntermediateCode *h) { h->next = h->last = h; }
#include "ir.inc"
#include "prs.inc"
enum { EMIT_BODY_LIMIT=2*1024*1024, EMIT_STMT_LIMIT=256*1024 };
static U8 code[EMIT_BODY_LIMIT+EMIT_STMT_LIMIT+32*1024];
static int pos;
static void leb(I64 v, int sign) {
  do {
    int b = v & 127;
    v >>= 7;
    if (v == (sign && (b & 64) ? -1 : 0)) {
      code[pos++] = b;
      break;
    }
    code[pos++] = b | 128;
  } while (1);
}
#undef Bt
#define Bt(map, ch) map(ch)
#define char_bmp_dec_numeric(c) ((c) >= '0' && (c) <= '9')
#define char_bmp_hex_numeric(c) (char_bmp_dec_numeric(c) || ((c) >= 'A' && (c) <= 'F'))
#define ToUpper(c) upper(c)
static int upper(int c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
#define CCF_USE_LAST_U16 1
#define TK_I64 256
#include "lex.inc"
#include "lexic.inc"
#include "expression.inc"
#include "lexpasses.inc"
#include "lexfloat.h"
#include "lexwasm.h"
static int scalarHeader(int temps,int divide,int condition) {
  // () -> i64, exported as f. Reserve five bytes per section length.
  static const U8 prefix[] = {0,   97, 115, 109, 1, 0, 0, 0, 1, 5,   1, 96, 0, 1,
                 126, 3,  2,   1,   0, 7, 5, 1, 1, 102, 0, 0,  10};
  memcpy(code, prefix, sizeof prefix);
  pos = sizeof prefix + 5;
  code[pos++] = 1;
  pos += 5;
  code[pos++] = temps ? 3 : 0;
  if (temps) {
    code[pos++] = 1;
    code[pos++] = 126;
    code[pos++] = 7;
    code[pos++] = 124;
    code[pos++] = 3+divide;
    code[pos++] = 126;
  }
  if (divide) {
    numericFaultByte=pos+1;
    numericInt(condition ? 2 : NUMERIC_DIVISION_TAG);
    numericLocal(33,11);
  }
  return sizeof prefix;
}
static void scalarEndModule(int section) {
  code[pos++] = 11;
  for (int j = section; j <= section + 6; j += 6) {
    int n = pos - j - 5;
    for (int k = 0; k < 5; k++, n >>= 7)
      code[j + k] = (n & 127) | (k < 4 ? 128 : 0);
  }
}
static U8 *emitNumericModule(CCmpCtrl *cc, I64 *size, void *unused, I64 *type) {
  // Reserve i64 and f64 comparison locals, six f64 temporaries for
  // powers, then two i64 integer temporaries and a conversion scratch slot.
  int temps = cc->uses_power || cc->chain || cc->uses_intrinsic;
  int divide=0,condition=!!(cc->flags&LX_IN_CONDITION);
  numericFaultByte=0;
  for (CIntermediateCode *i = OptLead1(&cc->coc.coc_head); i; i = OptLead1(i)) {
    if (i->ic_flags & ICF_RES_TO_INT || i->ic_code == IC_TO_I64) temps=1;
    if (!(i->ic_flags&ICF_DO_F64) && (i->ic_code==IC_DIV || i->ic_code==IC_MOD))
      divide=temps=1;
  }
  int section=scalarHeader(temps,divide,condition);
  for (CIntermediateCode *i = OptLead1(&cc->coc.coc_head); i; i = OptLead1(i)) {
    if (pos>sizeof code-512) return NULL;
    int real = !!(i->ic_flags & ICF_DO_F64);
    int uns = CmpRawType(i->ic_class) == RT_U64;
    switch (i->ic_code) {
    case IC_PUSH_CMP:
      code[pos++] = 0x20;
      code[pos++] = CmpRawType(i->ic_class) == RT_F64;
      break;
    case IC_CALL_START:
    case IC_CALL_END:
      break;
    case IC_AND_AND:
    case IC_OR_OR:
    case IC_XOR_XOR:
      finishLogical(i);
      break;
    case IC_UNARY_MINUS:
      if (real) {
        code[pos++] = 0x9a;
        break;
      }
    case IC_COM:
      code[pos++] = 0x42;
      leb(-1, 1);
      code[pos++] = i->ic_code == IC_COM ? 0x85 : 0x7e;
      break;
    case IC_NOT:
      if (real) {
        code[pos++] = 0x44;
        memset(code + pos, 0, 8);
        pos += 8;
        code[pos++] = 0x61;
      } else
        code[pos++] = 0x50;
      code[pos++] = 0xad;
      break;
    case IC_SHL:
      code[pos++] = 0x86;
      break;
    case IC_SHR:
      code[pos++] = uns ? 0x88 : 0x87;
      break;
    case IC_LESS:
    case IC_GREATER:
    case IC_LESS_EQU:
    case IC_GREATER_EQU:
    case IC_EQU_EQU:
    case IC_NOT_EQU: {
      uns |= !!(i->ic_flags & ICF_COMPARE_UNSIGNED);
      static const U8 comparisons[] = {0x51, 0x52, 0x53, 0x59, 0x55, 0x57};
      static const U8 fcomparisons[] = {0x61, 0x62, 0x63, 0x66, 0x64, 0x65};
      code[pos++] =
          real ? fcomparisons[i->ic_code - IC_EQU_EQU]
               : comparisons[i->ic_code - IC_EQU_EQU] + (uns && i->ic_code >= IC_LESS);
      code[pos++] = 0xad;
      break;
    }
    case IC_RET:
      break;
    case IC_RETURN_VAL2:
      if (*type == RT_F64)
        code[pos++] = 0xbd; // i64.reinterpret_f64
      if (condition && divide) {
        code[pos++]=0x50;code[pos++]=0x45;code[pos++]=0xad;
      }
      code[pos++] = 15;
      break;
    case IC_IMM_F64:
      code[pos++] = 0x44;
      memcpy(code + pos, &i->ic_data, 8);
      pos += 8;
      break;
    case IC_IMM_I64:
      code[pos++] = 0x42;
      leb(i->ic_data, 1);
      break;
    case IC_AND:
      code[pos++] = 0x83;
      break;
    case IC_OR:
      code[pos++] = 0x84;
      break;
    case IC_XOR:
      code[pos++] = 0x85;
      break;
    case IC_POWER:
      emitPower();
      break;
    case IC_ADD:
      code[pos++] = real ? 0xa0 : 0x7c;
      break;
    case IC_SUB:
      code[pos++] = real ? 0xa1 : 0x7d;
      break;
    case IC_MUL:
      code[pos++] = real ? 0xa2 : 0x7e;
      break;
    case IC_DIV:
      if (real) code[pos++]=0xa3; else numericDivision(IC_DIV,uns);
      break;
    case IC_MOD:
      numericDivision(IC_MOD,uns);
      break;
    default:
      if (!emitIntrinsic(i)) {
        pos = 0;
        return 0;
      }
      break;
    }
    if (i->ic_flags & ICF_KEEP_MIDDLE) {
      code[pos++] = 0x22; // local.tee before any promotion needed by this comparison
      code[pos++] = CmpRawType(i->ic_class) == RT_F64;
    }
    if (i->ic_flags & ICF_RES_TO_F64)
      code[pos++] = uns ? 0xba : 0xb9;
    if (i->ic_flags & ICF_RES_TO_INT)
      numericToInt();
    if (i->ic_flags & (ICF_START_AND | ICF_START_OR | ICF_START_XOR))
      startLogical(i);
  }
  scalarEndModule(section);
  *size = pos;
  return code;
}

#include "lexcompile.inc"
#include "lexcondition.inc"
// Only the import-free numeric emitter installs a fault byte. These
// expressions have no external effects. On a possible collision, change
// just the failure return in scratch storage. A real value stays identical.
static I64 runScalar(U8 *image,int length,int faultByte,int *failed) {
  I64 result=execute(image,length);
  if (faultByte>0 && faultByte<length && result==NUMERIC_DIVISION_TAG && !trap) {
    if (image!=code) memcpy(code,image,length);
    code[faultByte]^=1;
    I64 check=execute(code,length);
    code[faultByte]^=1;
    if (check==(NUMERIC_DIVISION_TAG^1)) {
      *failed=1;
      return 0;
    }
  }
  return result;
}
#define ICF_RES_NOT_USED 2
#define CCF_EXE_BLK 2
#define CCF_HAS_MISC_DATA 4
#define CCF_JUST_LOAD 8
#include "exec.inc"
static int runInteger(char *p) {
  CCmpCtrl cc;
  CmpCtrlNew(&cc, p, 0);
  pos = 0;
  Lex(&cc);
  ExeCmdLine(&cc);
  CmpCtrlDel(&cc);
  return pos;
}
