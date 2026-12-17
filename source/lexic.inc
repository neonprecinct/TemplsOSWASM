#define HTT_CLASS		0x00010
#define HTT_INTERNAL_TYPE	0x00020
#define HTT_KEYWORD		0x00200
#define PTR_STARS_NUM	4
#define LX_RT_I0		2
#define RT_U0		3
#define RT_I8		4
#define RT_U8		5
#define RT_I16		6
#define RT_U16		7
#define RT_I32		8
#define RT_U32		9
#define RT_PTR		10
#define RTF_UNSIGNED	1
#define IS_0_ARG	0
#define IS_1_ARG	1
#define IS_2_ARG	2
#define IS_V_ARG	3
#define IST_NULL	0
#define IST_DEREF	1
#define IST_ASSIGN	2
#define IST_CMP		3
#define KW_SIZEOF	13
#define KW_OFFSET	26
#define INTERNAL_TYPES_NUM	17

static struct {int type,size;const char *name;} internal_types_table[INTERNAL_TYPES_NUM]={
  {LX_RT_I0,0,"I0i"},{LX_RT_I0,0,"I0"},{RT_U0,0,"U0i"},{RT_U0,0,"U0"},
  {RT_I8,1,"I8i"},{RT_I8,1,"I8"},{RT_I8,1,"Bool"},
  {RT_U8,1,"U8i"},{RT_U8,1,"U8"},
  {RT_I16,2,"I16i"},{RT_U16,2,"U16i"},
  {RT_I32,4,"I32i"},{RT_U32,4,"U32i"},
  {RT_I64,8,"I64i"},{RT_U64,8,"U64i"},
  {RT_F64,8,"F64i"},{RT_F64,8,"F64"},
};

static const struct {U8 arg_cnt,res_cnt,type;} intermediate_code_table[IC_ICS_NUM]={
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,1,IST_NULL},
{IS_1_ARG,1,IST_NULL},
{IS_1_ARG,1,IST_NULL},
{IS_1_ARG,1,IST_NULL},
{IS_1_ARG,1,IST_NULL},
{IS_1_ARG,1,IST_DEREF},
{IS_1_ARG,1,IST_DEREF},
{IS_1_ARG,1,IST_DEREF},
{IS_1_ARG,1,IST_DEREF},
{IS_1_ARG,1,IST_DEREF},
{IS_1_ARG,1,IST_DEREF},
{IS_1_ARG,1,IST_DEREF},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_1_ARG,1,IST_ASSIGN},
{IS_1_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_1_ARG,1,IST_ASSIGN},
{IS_1_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_CMP},
{IS_2_ARG,1,IST_CMP},
{IS_2_ARG,1,IST_CMP},
{IS_2_ARG,1,IST_CMP},
{IS_2_ARG,1,IST_CMP},
{IS_2_ARG,1,IST_CMP},
{IS_0_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_ASSIGN},
{IS_2_ARG,1,IST_ASSIGN},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_V_ARG,0,IST_NULL},
{IS_V_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_ASSIGN},
{IS_0_ARG,0,IST_ASSIGN},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_0_ARG,1,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_0_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,1,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_DEREF},
{IS_1_ARG,0,IST_DEREF},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_2_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,0,IST_NULL},
{IS_1_ARG,1,IST_NULL},
{IS_1_ARG,1,IST_NULL},
{IS_1_ARG,1,IST_NULL},
{IS_1_ARG,1,IST_NULL},
{IS_1_ARG,1,IST_NULL},
{IS_1_ARG,1,IST_NULL},
{IS_1_ARG,1,IST_NULL},
};

static CHashClass scalarTypes[INTERNAL_TYPES_NUM][PTR_STARS_NUM+1];
static int typeCount;
static int scalarEqual(const char*a,const char*b){
 while(*a && *a==*b){a++;b++;}return *a==*b;
}
CHashClass *PrsClassNew()
{/*Ptrs to classes are handled by
allocating 5 structures for each
new class and representing a pointer
to a class by advancing 1 struct fwd
for one * and two fwd for two **.
*/
  I64 i;
  CHashClass *res=scalarTypes[typeCount++],
	*tmpc=res;
  for (i=0;i<=PTR_STARS_NUM;i++) {
    tmpc->type=HTT_CLASS;
    tmpc->raw_type=RT_PTR;
    tmpc->size=8;
    tmpc->ptr_stars_cnt=i;
    tmpc++;
  }

  res->size=0;
  return res;
}
static void initScalarTypes(){
  if(typeCount)return;
  I64 i; CHashClass*tmpc;
  __typeof__(internal_types_table[0])*tmpit;
  for (i=0;i<INTERNAL_TYPES_NUM;i++) {
    tmpit=&internal_types_table[i];
    tmpc=PrsClassNew();
    tmpc->type=HTT_INTERNAL_TYPE;
    tmpc->raw_type=tmpit->type;

    tmpc->size=tmpit->size;
    tmpc->str=tmpit->name;

    cmp.internal_types[tmpc->raw_type]=tmpc;
  }
}
static CHashClass* scalarType(const char*name){
 for(int i=0;i<typeCount;i++){
   CHashClass *c=scalarTypes[i];
   if(scalarEqual(name,c->str))return c;
   // I16, U16, I32, U32, I64 and U64 are the public aliases of the
   // built-in scalar storage types with the trailing i.
   if(c->size>=2&&StrLen(c->str)==4&&c->str[3]=='i'&&
      name[0]==c->str[0]&&name[1]==c->str[1]&&name[2]==c->str[2]&&!name[3])return c;
 }
 return NULL;
}
I64 PrsKeyWord(CCmpCtrl *cc)
{//Cvt cur token to $LK,"KEYWORD",A="FF:::/Compiler/OpCodes.DD,KEYWORD"$ or -1.
  CHashGeneric *tmph;
  if (cc->token==LX_TK_IDENT &&(tmph=cc->hash_entry) && tmph->type&HTT_KEYWORD)
    return tmph->user_data0;
  else
    return -1;
}

static CCodeCtrl cocArena[512];
static int coc_count;
U0 COCPush(CCmpCtrl *cc)
{
  CCodeCtrl *tmpcbh=&cocArena[coc_count++];
  memcpy(tmpcbh,&cc->coc,sizeof(CCodeCtrl));
  cc->coc.coc_next=tmpcbh;
}
CCodeCtrl *COCPopNoFree(CCmpCtrl *cc)
{
  CCodeCtrl *tmpcbh=cc->coc.coc_next;
  memcpy(&cc->coc,tmpcbh,sizeof(CCodeCtrl));
  return tmpcbh;
}
U0 COCPop(CCmpCtrl *cc)
{
  COCPopNoFree(cc);
}
U0 COCAppend(CCmpCtrl *cc, CCodeCtrl *tmpcbh)
{
  if (tmpcbh->coc_head.next!=&cc->coc.coc_head) {
    cc->coc.coc_head.last->next=tmpcbh->coc_head.next;
    tmpcbh->coc_head.next->last=cc->coc.coc_head.last;
    cc->coc.coc_head.last=tmpcbh->coc_head.last;
    tmpcbh->coc_head.last->next=&cc->coc.coc_head;
  }
}
