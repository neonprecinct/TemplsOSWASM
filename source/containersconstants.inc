#ifndef QUE_VECT_U8_CNT
enum { QUE_VECT_U8_CNT=512 };
#endif
#ifndef HTt_EXPORT_SYS_SYM
enum { HTt_EXPORT_SYS_SYM=0 };
#endif
#ifndef HTt_IMPORT_SYS_SYM
enum { HTt_IMPORT_SYS_SYM=1 };
#endif
#ifndef HTt_DEFINE_STR
enum { HTt_DEFINE_STR=2 };
#endif
#ifndef HTt_GLBL_VAR
enum { HTt_GLBL_VAR=3 };
#endif
#ifndef HTt_CLASS
enum { HTt_CLASS=4 };
#endif
#ifndef HTt_INTERNAL_TYPE
enum { HTt_INTERNAL_TYPE=5 };
#endif
#ifndef HTt_FUN
enum { HTt_FUN=6 };
#endif
#ifndef HTt_WORD
enum { HTt_WORD=7 };
#endif
#ifndef HTt_DICT_WORD
enum { HTt_DICT_WORD=8 };
#endif
#ifndef HTt_KEYWORD
enum { HTt_KEYWORD=9 };
#endif
#ifndef HTt_ASM_KEYWORD
enum { HTt_ASM_KEYWORD=10 };
#endif
#ifndef HTt_OPCODE
enum { HTt_OPCODE=11 };
#endif
#ifndef HTt_REG
enum { HTt_REG=12 };
#endif
#ifndef HTt_FILE
enum { HTt_FILE=13 };
#endif
#ifndef HTt_MODULE
enum { HTt_MODULE=14 };
#endif
#ifndef HTt_HELP_FILE
enum { HTt_HELP_FILE=15 };
#endif
#ifndef HTt_FRAME_PTR
enum { HTt_FRAME_PTR=16 };
#endif
#ifndef HTt_TYPES_NUM
enum { HTt_TYPES_NUM=17 };
#endif
#ifndef HTf_PRIVATE
enum { HTf_PRIVATE=23 };
#endif
#ifndef HTf_PUBLIC
enum { HTf_PUBLIC=24 };
#endif
#ifndef HTf_EXPORT
enum { HTf_EXPORT=25 };
#endif
#ifndef HTf_IMPORT
enum { HTf_IMPORT=26 };
#endif
#ifndef HTf_IMM
enum { HTf_IMM=27 };
#endif
#ifndef HTf_GOTO_LABEL
enum { HTf_GOTO_LABEL=28 };
#endif
#ifndef HTf_RESOLVED
enum { HTf_RESOLVED=29 };
#endif
#ifndef HTf_UNRESOLVED
enum { HTf_UNRESOLVED=30 };
#endif
#ifndef HTf_LOCAL
enum { HTf_LOCAL=31 };
#endif
#ifndef HTT_INVALID
enum { HTT_INVALID=0 };
#endif
#ifndef HTT_EXPORT_SYS_SYM
enum { HTT_EXPORT_SYS_SYM=0x00001 };
#endif
#ifndef HTT_IMPORT_SYS_SYM
enum { HTT_IMPORT_SYS_SYM=0x00002 };
#endif
#ifndef HTT_DEFINE_STR
enum { HTT_DEFINE_STR=0x00004 };
#endif
#ifndef HTT_GLBL_VAR
enum { HTT_GLBL_VAR=0x00008 };
#endif
#ifndef HTT_CLASS
enum { HTT_CLASS=0x00010 };
#endif
#ifndef HTT_INTERNAL_TYPE
enum { HTT_INTERNAL_TYPE=0x00020 };
#endif
#ifndef HTT_FUN
enum { HTT_FUN=0x00040 };
#endif
#ifndef HTT_WORD
enum { HTT_WORD=0x00080 };
#endif
#ifndef HTT_DICT_WORD
enum { HTT_DICT_WORD=0x00100 };
#endif
#ifndef HTT_KEYWORD
enum { HTT_KEYWORD=0x00200 };
#endif
#ifndef HTT_ASM_KEYWORD
enum { HTT_ASM_KEYWORD=0x00400 };
#endif
#ifndef HTT_OPCODE
enum { HTT_OPCODE=0x00800 };
#endif
#ifndef HTT_REG
enum { HTT_REG=0x01000 };
#endif
#ifndef HTT_FILE
enum { HTT_FILE=0x02000 };
#endif
#ifndef HTT_MODULE
enum { HTT_MODULE=0x04000 };
#endif
#ifndef HTT_HELP_FILE
enum { HTT_HELP_FILE=0x08000 };
#endif
#ifndef HTT_FRAME_PTR
enum { HTT_FRAME_PTR=0x10000 };
#endif
#ifndef HTG_TYPE_MASK
enum { HTG_TYPE_MASK=0x1FFFF };
#endif
#ifndef HTF_PRIVATE
enum { HTF_PRIVATE=0x00800000 };
#endif
#ifndef HTF_PUBLIC
enum { HTF_PUBLIC=0x01000000 };
#endif
#ifndef HTF_EXPORT
enum { HTF_EXPORT=0x02000000 };
#endif
#ifndef HTF_IMPORT
enum { HTF_IMPORT=0x04000000 };
#endif
#ifndef HTF_IMM
enum { HTF_IMM=0x08000000 };
#endif
#ifndef HTF_GOTO_LABEL
enum { HTF_GOTO_LABEL=0x10000000 };
#endif
#ifndef HTF_RESOLVE
enum { HTF_RESOLVE=0x20000000 };
#endif
#ifndef HTF_UNRESOLVED
enum { HTF_UNRESOLVED=0x40000000 };
#endif
#ifndef HTF_LOCAL
enum { HTF_LOCAL=0x80000000 };
#endif
#ifndef HTG_FLAGS_MASK
enum { HTG_FLAGS_MASK=0xFF000000 };
#endif
#ifndef HTG_ALL
enum { HTG_ALL=-1 };
#endif
#ifndef TASK_HASH_TABLE_SIZE
enum { TASK_HASH_TABLE_SIZE=(1<<10) };
#endif
