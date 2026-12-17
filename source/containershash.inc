static I64 HashTypeNum(GHash *tmph)
{//Return bit num of hash type, limited to just types.
  if (tmph && (tmph->type&HTG_TYPE_MASK))
    return __builtin_ctz(tmph->type&HTG_TYPE_MASK);
  else
    return -1;
}
static I64 HashVal(GHash *tmph)
{//Returns most likely desired value.
  switch (HashTypeNum(tmph)) {
    case HTt_EXPORT_SYS_SYM:
      return MSize((U8*)tmph)>=__builtin_offsetof(GHash,sub_idx)?tmph->data:(U32)tmph;
    case HTt_IMPORT_SYS_SYM:
    case HTt_DEFINE_STR:
    case HTt_CLASS:
    case HTt_INTERNAL_TYPE:
    case HTt_WORD:
    case HTt_DICT_WORD:
    case HTt_OPCODE:
    case HTt_HELP_FILE:
    case HTt_GLBL_VAR:
      return (U32)tmph;
    case HTt_FUN:
      if(MSize((U8*)tmph)>=SYMBOL_SIZE &&
         !(((U8*)tmph)[SYMBOL_flags] & (1<<SYMBOL_EXTERN)))
        return getWorld((U8*)tmph+SYMBOL_exe_addr,8);
      return (U32)tmph;
    case HTt_REG:
      if(MSize((U8*)tmph)<HASH_BASE+2)return 0;
      return ((U8*)tmph)[24]|(((U8*)tmph)[25]<<8);
    case HTt_KEYWORD:
    case HTt_ASM_KEYWORD:
    case HTt_MODULE:
    case HTt_FILE:
    case HTt_FRAME_PTR:
      return MSize((U8*)tmph)>=HASH_GENERIC?tmph->user_data0:0;

    case -1:		//nobound switch
    case HTt_TYPES_NUM: //nobound switch
    default:
      return 0;
  }
}
static GTable *HashTableNew(I64 size,CTask *mem_task)
{//New hash table, power-of-two in size.
  GTable *table;
  if(!powerOfTwoSize(size,8))return NULL;
  table=(GTable*)CAlloc(sizeof(GTable),mem_task);
  if(!table)return NULL;
  table->body=(U32)CAlloc(size<<3,mem_task);
  if(!table->body){Free((U8*)table);return NULL;}
  table->mask=size-1;
  return table;
}
static U0 HashDel(GHash *tmph)
{//Free a std TempleOS system hash entry.
  if (!tmph) return;

  U32 type=tmph->type;
  U64 str=tmph->str,data=0,index=0;
  I64 size=MSize((U8*)tmph);
  if ((type&HTT_DEFINE_STR) && size>=sizeof(GHash)) {
    data=tmph->data;
    index=tmph->sub_idx;
  } else if ((type&HTT_FILE) && size>=HASH_GENERIC)
    data=tmph->user_data0;
  if (!(type&HTT_DICT_WORD))guestFree(str);
  guestFree(index);
  guestFree(data);
  Free((U8*)tmph);
}
static U0 HashTableDel(GTable *table)
{//Free std system hash table, calling $LK,"HashDel",A="MN:HashDel"$() on entries.
  I64 i;
  GHash *tmph;
  if (!table) return;
  for (i=0;i<=table->mask;i++) {
    if(!hashTableChecked((U32)table))return;
    tmph=checkedHash(((U64*)(U32)table->body)[i],HASH_BASE);
    while (tmph) {
      U64 following=tmph->next;
      HashDel(tmph);
      tmph=checkedHash(following,HASH_BASE);
    }
  }
  guestFree(table->body);
  Free((U8*)table);
}
static I64 HashTablePurge(GTable *table)
{//Eliminate ExportSysSyms that have been usurped.
  I64 i,res=0;
  GHash *tmph,*tmph1,*tmph2;
  if (!table) return 0;

  
  for (i=0;i<=table->mask;i++) {
    ChainWalk bucket={0};
    tmph=checkedHash(((U64*)(U32)table->body)[i],HASH_BASE);
    while(tmph&&stepChain(&bucket,(U32)tmph)) {
      tmph1=checkedHash(tmph->next,HASH_BASE); //We delete only older ones
      if (tmph->type&(HTT_FUN|HTT_GLBL_VAR)) {
	ChainWalk older={0};tmph2=tmph1; //Older always later in chain
	while(tmph2&&stepChain(&older,(U32)tmph2)) {
	  if ((tmph2->type&HTT_EXPORT_SYS_SYM ||
		(tmph2->type&HTG_TYPE_MASK)==HTT_INVALID) &&
		!StrCmp((U8*)literal(tmph2->str),(U8*)literal(tmph->str))) {
	    if ((tmph2->type&HTG_TYPE_MASK)==HTT_INVALID)
	      tmph2->type=HTT_KEYWORD;//Won't delete HTT_INVALID
	    if(HashRemDel(tmph2,table,1)){
              res++;
              if(!hashTableChecked((U32)table)||!checkedHash((U32)tmph,HASH_BASE))return res;
              tmph1=checkedHash(tmph->next,HASH_BASE);
            }
	    break;
	  }
	  tmph2=checkedHash(tmph2->next,HASH_BASE);
	}
      }
      tmph=tmph1;
    }
  }

  return res;
}
static GHash *HashGenericAdd(U8 *name,I64 type,
	I64 u0,I64 u1,I64 u2,CTask *task)
{//Add any type to task hash_table, 3 user_data values.
  if (!task) task=Fs;
  GHash *res=(GHash*)CAlloc(HASH_GENERIC,task);if(!res)return NULL;
  res->type=type;
  res->user_data0=u0;
  res->user_data1=u1;
  res->user_data2=u2;
  res->str=(U32)StrNew(name,task);
  if(!res->str||!guestHashAdd(res,NULL,currentTable())){guestFree(res->str);Free((U8*)res);return NULL;}
  return res;
}
static GHash *HashPublic(U8 *st,I64 mask,Bool val)
{//Mark a hash entry as and $LK,"HashSrcFileSet",A="MN:HashSrcFileSet"$().
  GHash *res;
  if (res=taskFind(st,currentTable(),mask,HASH_BASE)) {
    if (val)
      res->type|=HTF_PUBLIC;
    else
      res->type&=~HTF_PUBLIC;
    return res;
  } else
    return NULL;
}
static I64 HashLstAdd(U8 *lst,I64 type,GTable *table)
{//Add a list to a hash table.
  I64 i=0;
  GHash *tmph;
  if (lst) {
    while (*lst) {
      if (*lst=='@')
	lst++;
      else
	i++;
      tmph=(GHash*)CAlloc(HASH_GENERIC,NULL);if(!tmph)return i;
      tmph->user_data0=i-1;
      tmph->str=(U32)StrNew(lst,NULL);
      tmph->type=type;
      if(!tmph->str||!guestHashAdd(tmph,NULL,table)){guestFree(tmph->str);Free((U8*)tmph);return i;}
      while (*lst++);
    }
  }
  return i;
}
static I64 hashListFromGuest(U64 addr,I64 type,GTable *table) {
  U8 *lst=checkedList(addr);
  if(!lst||!table)return 0;
  I64 n=0;
  while(lst[n])n+=StrLen(lst+n)+1;
  U8 *buf=MAlloc(n+1,NULL);
  if(!buf)return 0;
  memcpy(buf,lst,n+1);
  I64 count=HashLstAdd(buf,type,table);
  Free(buf);
  return count;
}
static I64 HashDefineLstAdd(U8 *dname,I64 type,GTable *table)
{//Add define list to a hash table. See $LK,"::/Adam/DolDoc/DocInit.HC",A="FF:::/Adam/DolDoc/DocInit.HC,HashDefineLstAdd"$.
  GHash *tmph;
  if (tmph=taskFind(dname,currentTable(),HTT_DEFINE_STR,sizeof(GHash)))
    return hashListFromGuest(tmph->data,type,table);
  else
    return 0;
}
static I64 FramePtr(U8 *name,CTask *task)
{//Find entry in currentTable(), Return user_data.
  GHash *tmph;
  if (!task) task=Fs;
  if (tmph=taskFind(name,currentTable(),HTT_FRAME_PTR,HASH_GENERIC))
    return tmph->user_data0;
  else
    return 0;
}
static GHash *FramePtrAdd(U8 *name,I64 val,CTask *task)
{//Add named value to currentTable().
  return HashGenericAdd(name,HTT_FRAME_PTR,val,0,0,task);
}
static I64 FramePtrSet(U8 *name,I64 val,CTask *task)
{//Find hash entry in currentTable(). Change user_data0.
  GHash *tmph;
  if (!task) task=Fs;
  if (tmph=taskFind(name,currentTable(),HTT_FRAME_PTR,HASH_GENERIC))
    return typedExchange((U32)tmph+HASH_BASE,val,8,FALSE);
  else
    return 0;
}
static I64 FramePtrDel(U8 *name,CTask *task)
{//Remove entry and delete.
  GHash *tmph;
  I64 res=0;
  if (!task) task=Fs;
  if (tmph=taskFind(name,currentTable(),HTT_FRAME_PTR,HASH_GENERIC)) {
    res=tmph->user_data0;
    HashRemDel(tmph,currentTable(),1);
  }
  return res;
}
static U8 dynamicBuckets[256];
static GHash *DefineLoad(U8 *dname,U8 *st)
{//Create DEFINE hash entry with string.
  GHash *tmph=(GHash*)CAlloc(sizeof(GHash),NULL);if(!tmph)return NULL;
  tmph->type=HTT_DEFINE_STR;
  tmph->str=(U32)StrNew(dname,NULL);
  tmph->data=(U32)StrNew(st,NULL);
  tmph->cnt=-1;
  if(!tmph->data||!tmph->str||!guestHashAdd(tmph,NULL,currentTable())){HashDel(tmph);return NULL;}
  dynamicBuckets[HashStr(dname)&255]=1;return tmph;
}
static GHash *DefineLstLoad(U8 *dname,U8 *lst)
{//Create DEFINE list. Not efficient, but handy.
  I64 cnt=0;
  U8 *ptr;U64 *idx;
  GHash *tmph=(GHash*)CAlloc(sizeof(GHash),NULL);if(!tmph)return NULL;
  tmph->type=HTT_DEFINE_STR;
  tmph->str=(U32)StrNew(dname,NULL);
  ptr=lst;
  while (*ptr) {
    if (*ptr!='@')
      cnt++;
    while (*ptr++);
  }
  tmph->data=(U32)MAlloc(ptr+1-lst,NULL);if(!tmph->data){HashDel(tmph);return NULL;}
  memcpy((U8*)(U32)tmph->data,lst,ptr+1-lst);
  tmph->cnt=cnt;

  tmph->sub_idx=(U32)MAlloc(cnt*8,NULL);
  if(!tmph->sub_idx){HashDel(tmph);return NULL;}
  idx=(U64*)(U32)tmph->sub_idx;
  ptr=(U8*)(U32)tmph->data;
  while (*ptr) {
    if (*ptr!='@')
      *idx++=(U32)ptr;
    while (*ptr++);
  }

  if(!tmph->data||!tmph->str||!guestHashAdd(tmph,NULL,currentTable())){HashDel(tmph);return NULL;}
  return tmph;
}
static U8 *Define(U8 *dname)
{//Look for DEFINE named in hash table, return ptr string.
  GHash *tmph;
  if (tmph=taskFind(dname,currentTable(),HTT_DEFINE_STR,sizeof(GHash)))
    return (U8*)literal(tmph->data);
    else
    return NULL;
}
static U8 *DefineSub(I64 sub,U8 *dname)
{//Return DEFINE list entry indexed by number.
  GHash *tmph;
  if (tmph=taskFind(dname,currentTable(),HTT_DEFINE_STR,sizeof(GHash))) {
    if (sub>=0&&sub<tmph->cnt&&sub<sizeof region.arena/8&&checked(tmph->sub_idx,(sub+1)*8,0))
      return (U8*)literal(((U64*)(U32)tmph->sub_idx)[sub]);
    else
      return NULL;
  }   else
    return NULL;
}
static I64 DefineCnt(U8 *dname)
{//Return cnt of entries in define list.
  GHash *tmph;
  if (tmph=taskFind(dname,currentTable(),HTT_DEFINE_STR,sizeof(GHash)))
    return tmph->cnt;
    else
    return -1;
}
static I64 DefineMatch(U8 *needle,U8 *haystack_lst_dname,I64 flags)
{//Find match for string in define list.
  return LstMatch(needle,checkedList((U32)Define(haystack_lst_dname)),flags);
}
static U8 *StrPrintJoin(U8 *,U8 *,I64,I64 *);
static U0 bootDefinePrint(U8 *dname,U8 *src,I64 value)
{//Create DEFINE entry with $LK,"Print",A="FI:::/Doc/Print.DD"$()ed string.
  U8 *buf=StrPrintJoin(NULL,src,1,&value);
  if(buf) DefineLoad(dname,buf);
  Free(buf);
}
static U0 SysDefinesLoad()
{
  DefineLstLoad((U8*)"ST_OFF_ON",(U8*)"Off\0On\0");
  DefineLstLoad((U8*)"ST_HTT_TYPES",(U8*)"ExportSysSym\0ImportSysSym\0DefineStr\0GlbVar\0"
	"Class\0IntType\0Funct\0Word\0DictWord\0KeyWord\0AsmKeyWord\0OpCode\0"
	"Reg\0File\0Module\0HelpFile\0FramePtr\0\0\0\0\0\0\0Private\0"
	"Public\0Export\0Import\0Imm\0Goto\0Res\0Unres\0Local\0");
  DefineLstLoad((U8*)"ST_DAYS_OF_WEEK",(U8*)"Sunday\0Monday\0Tuesday\0Wednesday\0"
	"Thursday\0Friday\0Saturday\0");
  DefineLstLoad((U8*)"ST_MONTHS",(U8*)"January\0February\0March\0April\0May\0"
	"June\0July\0August\0September\0October\0November\0December\0");
  DefineLstLoad((U8*)"ST_FILE_ATTRS",(U8*)"R\0H\0S\0V\0D\0A\0\0\0X\0T\0Z\0C\0F\0");
  DefineLstLoad((U8*)"ST_FILE_UTIL_FLAGS",(U8*)"r\0d\0i\0a\0c\0R\0p\0m\0x\0s\0"
	"D\0F\0T\0$\0S\0A\0J\0G\0Z\0O\0P\0f\0l\0lb\0la\0");
  DefineLstLoad((U8*)"ST_BLKDEV_TYPES",(U8*)
	"NULL\0RAM\0ATA\0FILE_READ\0FILE_WRITE\0ATAPI\0");
  DefineLstLoad((U8*)"ST_DRV_TYPES",(U8*)
	"NULL\0REDSEA\0FAT32\0ISO9660\0NTFS\0UNKNOWN\0");
  DefineLstLoad((U8*)"ST_COLORS",(U8*)"BLACK\0BLUE\0GREEN\0CYAN\0"
	"RED\0PURPLE\0BROWN\0LTGRAY\0DKGRAY\0LTBLUE\0LTGREEN\0"
	"LTCYAN\0LTRED\0LTPURPLE\0YELLOW\0WHITE\0");
  DefineLstLoad((U8*)"ST_INT_NAMES",(U8*)"Divide Error\0SingleStep\0NMI\0Breakpoint\0"
	"Overflow\0BOUND Range Exceeded\0Invalid Opcode\0No Math Coprocessor\0"
	"Double Fault\0Coprocessor Segment Fault\0Invalid TASK\0"
	"Segment Not Present\0Stk Segment Fault\0General Protection\0"
	"Page Fault\0\0Math Fault\0Alignment Check\0Machine Check\0"
	"SIMD Exception\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"
	"\0\0\0\0\0\0\0\0\0\0\0MP Crash\0Wake\0Dbg\0");
  DefineLstLoad((U8*)"ST_DOC_CMDS",(U8*)
	"TX\0CR\0SR\0TB\0PB\0CU\0MK\0PT\0CL\0PL\0LM\0RM\0HD\0FO\0ID\0FG\0"
	"BG\0FD\0BD\0WW\0HL\0BK\0IV\0UL\0SX\0SY\0CM\0AN\0LK\0BT\0"
	"DA\0CB\0LS\0MA\0MU\0HX\0TR\0SP\0IB\0IS\0SO\0HC\0ER\0");
  DefineLstLoad((U8*)"ST_DOC_FLAGS",(U8*)
	"T\0LEN\0A\0D\0HTML\0LE\0LM\0RE\0RM\0BI\0BP\0RT\0SX\0SY\0SCX\0U\0"
	"LC\0LIS\0RC\0RIS\0LX\0CX\0RX\0TY\0CY\0BY\0"
	"HL\0WW\0BK\0IV\0SEL\0UL\0"
	"TC\0PRY\0MRX\0WR\0L\0X\0Q\0FST\0B\0S\0BD\0C\0CA\0RD\0UD\0P\0M\0"
	"TRM\0Z\0H\0TR\0LS\0SK\0PU\0SIF\0FS\0NC\0DD\0DL\0DRT\0");
  DefineLstLoad((U8*)"ST_LINK_TYPES",(U8*)
	"FI\0FA\0FF\0FL\0MN\0PI\0PF\0PL\0BF\0DN\0HI\0AD\0AI\0AA\0AF\0AL\0");

DefineLstLoad((U8*)"ST_RAINBOW_10",(U8*)
  "BLACK\0BROWN\0RED\0LTRED\0YELLOW\0GREEN\0BLUE\0PURPLE\0LTGRAY\0WHITE\0");
  DefineLstLoad((U8*)"ST_BIBLE_BOOKS",(U8*)
	"Genesis\0"
	"Exodus\0"
	"Leviticus\0"
	"Numbers\0"
	"Deuteronomy\0"
	"Joshua\0"
	"Judges\0"
	"Ruth\0"
	"1 Samuel\0"
	"2 Samuel\0"
	"1 Kings\0"
	"2 Kings\0"
	"1 Chronicles\0"
	"2 Chronicles\0"
	"Ezra\0"
	"Nehemiah\0"
	"Esther\0"
	"Job\0"
	"Psalms\0"
	"Proverbs\0"
	"Ecclesiastes\0"
	"Song of Songs\0"
	"Isaiah\0"
	"Jeremiah\0"
	"Lamentations\0"
	"Ezekiel\0"
	"Daniel\0"
	"Hosea\0"
	"Joel\0"
	"Amos\0"
	"Obadiah\0"
	"Jonah\0"
	"Micah\0"
	"Nahum\0"
	"Habakkuk\0"
	"Zephaniah\0"
	"Haggai\0"
	"Zechariah\0"
	"Malachi\0"
	"Matthew\0"
	"Mark\0"
	"Luke\0"
	"John\0"
	"Acts\0"
	"Romans\0"
	"1 Corinthians\0"
	"2 Corinthians\0"
	"Galatians\0"
	"Ephesians\0"
	"Philippians\0"
	"Colossians\0"
	"1 Thessalonians\0"
	"2 Thessalonians\0"
	"1 Timothy\0"
	"2 Timothy\0"
	"Titus\0"
	"Philemon\0"
	"Hebrews\0"
	"James\0"
	"1 Peter\0"
	"2 Peter\0"
	"1 John\0"
	"2 John\0"
	"3 John\0"
	"Jude\0"
	"Revelation\0");
  DefineLstLoad((U8*)"ST_BIBLE_BOOK_LINES",(U8*)
	"297\0"
	"5068\0"
	"9123\0"
	"12005\0"
	"15977\0"
	"19168\0"
	"21329\0"
	"23598\0"
	"23902\0"
	"26892\0"
	"29345\0"
	"32241\0"
	"34961\0"
	"37633\0"
	"40756\0"
	"41671\0"
	"42963\0"
	"43605\0"
	"46190\0"
	"53793\0"
	"56267\0"
	"56966\0"
	"57332\0"
	"61806\0"
	"66736\0"
	"67217\0"
	"71804\0"
	"73189\0"
	"73876\0"
	"74130\0"
	"74615\0"
	"74697\0"
	"74860\0"
	"75241\0"
	"75416\0"
	"75604\0"
	"75806\0"
	"75932\0"
	"76684\0"
	"76908\0"
	"79970\0"
	"81941\0"
	"85266\0"
	"87803\0"
	"90914\0"
	"92110\0"
	"93323\0"
	"94088\0"
	"94514\0"
	"94869\0"
	"95153\0"
	"95402\0"
	"95647\0"
	"95772\0"
	"96090\0"
	"96320\0"
	"96440\0"
	"96500\0"
	"97370\0"
	"97687\0"
	"97976\0"
	"98163\0"
	"98506\0"
	"98552\0"
	"98597\0"
	"98684\0"
	"100111\0");
DefineLstLoad((U8*)"ST_RHYTHM_COMPLEXITY",(U8*)"Simple\0Normal\0Complex\0");
DefineLstLoad((U8*)"ST_HOST_OSES",(U8*)"Other\0Native\0Linux\0Windows\0");
DefineLstLoad((U8*)"ST_HOST_VMS",(U8*)"Other\0Native\0VMware\0QEMU\0VirtualBox\0");

  U8 *last=DefineSub(DefineCnt((U8*)"ST_BIBLE_BOOK_LINES")-1,(U8*)"ST_BIBLE_BOOK_LINES");
  if(last)bootDefinePrint((U8*)"ST_BIBLE_LINES",(U8*)"%d",Str2I64(last,10,NULL)-1);
}
