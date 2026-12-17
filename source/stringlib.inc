static U8 *LstSub(I64 sub, U8 *lst)
{//Point to lst entry.
//Not efficient.Use an array of U8 ptrs for efficiency.
  if (!lst) return NULL;
  while (*lst && sub>0) {
    while (*lst)	//Advance to end of cur entry.
      lst++;
    lst++;		//Skip trailing zero.
    if (*lst=='@')	//Check for '@' alias lst entry.
      lst++;
    else
      sub--;
  }
  if (sub||!*lst)
    return NULL;
  else
    return lst;
}
static I64 LstMatch(U8 *needle, U8 *haystack_lst,I64 flags)
{//-2 if Ambiguous
// -1 if not found
  // Not efficient. Use hash tables for efficiency.
  I64 n,sub=0,res=-1;
  U8 *ptr;
  Bool exact_match=FALSE;
  if (!haystack_lst) return -1;
  n=StrLen(needle);
  while (*haystack_lst) {
    if (*haystack_lst=='@') {	//Check for '@' alias haystack_lst entry
      sub--;
      haystack_lst++;
    }
    ptr=needle;
    if (flags & LMF_IGNORE_CASE)
      while (*ptr && ToUpper(*ptr)==ToUpper(*haystack_lst)) {
	ptr++;
	haystack_lst++;
      }
    else
      while (*ptr && *ptr==*haystack_lst) {
	ptr++;
	haystack_lst++;
      }
    if (!*ptr) {		//Did we reach end of needle?
      if (!*haystack_lst)	//Did we reach end of haystack_lst?
	return sub;		//Found Exact match
      else {
	if (res!=-1) {
	  if (!exact_match)
	    res=-2;		//Ambiguous unless later exact match.
	} else {
	  if (!(flags & LMF_EXACT))
	    res=sub;
	}
      }
    }
    while (*haystack_lst)	//Advance to end of cur entry.
      haystack_lst++;
    haystack_lst++;		//Skip trailing zero
    sub++;
  }
  return res;
}
static I64 Spaces2Tabs(U8 *dst,U8 *src)
{//Src buf with spaces to dst buf without.
  U8 *src2;
  I64 chged=0,space_cnt,space_cnt2,col=0;
  if (*src)
    while (TRUE) {
      src2=src;
      while (*src2==CH_SPACE)
	src2++;
      space_cnt=src2-src;
      while (col+space_cnt>=8) {
	space_cnt2=8-col;
	if (space_cnt2==1)
	  *dst++=CH_SPACE;
	else {
	  *dst++='\t';
	  chged+=space_cnt2-1;
	}
	space_cnt-=space_cnt2;
	col=0;
      }
      if (*src2=='\t') {
	if (space_cnt==1 && col==7)
	  *dst++=CH_SPACE;
	else
	  chged+=space_cnt;
	*dst++='\t';
	col=0;
      } else {
	while (space_cnt--) {
	  *dst++=CH_SPACE;
	  if (++col==8)
	    col=0;
	}
	if (*src2) {
	  *dst++=*src2;
	  if (++col==8)
	    col=0;
	} else
	  break;
      }
      src=++src2;
    }
  *dst=0;
  return chged;
}
static U8 *StrUtil(U8 *_src,I64 flags)
{//Modifies in place. See $LK,"flags",A="MN:SUF_REM_SPACES"$ for all the options.
  U8 *src=_src,*dst=_src;
  I64 ch;

  if (flags & SUF_REM_LEADING)
    while (bitmapBit(strMaps[7],*src))
      src++;
  while (ch=*src++)
    if (bitmapBit(strMaps[7],ch)) {
      if (!(flags & SUF_REM_SPACES)) {
	if (flags & SUF_SINGLE_SPACE) {
	  *dst++ = CH_SPACE;
	  while ((ch=*src++) && bitmapBit(strMaps[7],ch));
	  src--;
	} else
	  *dst++ = ch;
      }
    } else if (!(flags & SUF_REM_CTRL_CHARS) || ch>=CH_SHIFT_SPACE)
      *dst++=ch;
  *dst=0;

  if (flags & SUF_REM_TRAILING)
    while (dst!=_src && (!*dst || bitmapBit(strMaps[7],*dst)))
      *dst-- =0;
  if (flags & SUF_TO_UPPER)
    for (dst=_src;*dst;dst++) {
      ch=*dst;
      if ('a'<=ch && ch<='z')
	*dst=ch-0x20;
    }
  if (flags & SUF_TO_LOWER)
    for (dst=_src;*dst;dst++) {
      ch=*dst;
      if ('A'<=ch && ch<='Z')
	*dst=ch+0x20;
    }
  if (flags & SUF_SAFE_DOLLAR)
    for (dst=_src;*dst;dst++) {
      ch=*dst;
      if (!bitmapBit(strMaps[15],*dst))
	*dst='.';
    }
  if (flags & SUF_S2T)
    Spaces2Tabs(_src,_src);
  return _src;
}
static U8 *StrFind(U8 *needle,U8 *haystack_str,I64 flags)
{//Find needle_str in haystack_str with options.
  Bool cont;
  U8 *saved_haystack_str=haystack_str;
  I64 plen=StrLen(needle);
  do {
    cont=FALSE;
    if (flags & SFF_IGNORE_CASE)
      haystack_str=StrIMatch(needle,haystack_str);
    else
      haystack_str=StrMatch(needle,haystack_str);
    if (haystack_str && flags & SFF_WHOLE_LABELS_BEFORE &&
	  haystack_str!=saved_haystack_str &&
	  bitmapBit(strMaps[1],*(haystack_str-1))) {
      haystack_str++;
      if (*haystack_str)
	cont=TRUE;
      else
	haystack_str=NULL;
    }
    if (!cont && haystack_str && flags & SFF_WHOLE_LABELS_AFTER &&
	  bitmapBit(strMaps[1],*(haystack_str+plen))) {
      haystack_str++;
      if (*haystack_str)
	cont=TRUE;
      else
	haystack_str=NULL;
    }
  } while (cont);
  return haystack_str;
}
static U8 *Tabs2Spaces(U8 *src)
{//MAlloc str with tabs to spaces.
  I64 ch,i,j,l=(StrLen(src)<<1)+2,col=0;
  U8 *dst=MAlloc(l,NULL),*tmp; if(!dst)return NULL;
  while (ch=*src++) {
    if (ch=='\t') {
      j=(col+8) & ~7;
      for (i=col;i<j;i++) {
	dst[i]=CH_SPACE;
	if (i>=l-2) {
	  tmp=MAlloc(l<<1,NULL); if(!tmp){Free(dst);return NULL;}
	  memcpy(tmp,dst,i+1);
	  Free(dst);
	  l<<=1;
	  dst=tmp;
	}
      }
      col=j;
    } else {
      dst[col]=ch;
      if (col>=l-2) {
	tmp=MAlloc(l<<1,NULL); if(!tmp){Free(dst);return NULL;}
	memcpy(tmp,dst,col+1);
	Free(dst);
	l<<=1;
	dst=tmp;
      }
      col++;
    }
  }
  dst[col]=0;
  return dst;
}
static U8 *ScaleIndent(U8 *src,F64 indent_scale_factor)
{//MAlloced str.  8*0.25-->2 or 8*2.0-->16
  I64 ch,i,col=0;
  U8 *dst,*dst2;
  while (ch=*src++) {
    if (ch=='\t')
      col=(col+8) & -0x8;
    else if (ch==CH_SPACE)
      col++;
    else
      break;
  }
  src--;
  F64 scaled=indent_scale_factor*col;
  if(!(scaled>=0 && scaled<=0x7fffffff))return NULL;
  col=(I64)__builtin_nearbyint(scaled);
  dst=dst2=MAlloc(StrLen(src)+col/8+(col&7)+1,NULL); if(!dst)return NULL;
  for (i=col/8;i>0;i--)
    *dst2++='\t';
  for (i=col&7;i>0;i--)
    *dst2++=CH_SPACE;
  StrCpy((char*)dst2,(char*)src);
  return dst;
}
static U8 *MStrUtil(U8 *src,I64 flags,F64 indent_scale_factor)
{//MAlloc $LK,"StrUtil",A="MN:StrUtil"$().
  U8 *dst=StrNew(src,NULL),*dst2,*tmp;
  if(!dst)return NULL;
  StrUtil(dst,flags);
  if (flags & SUF_T2S) {
    tmp=Tabs2Spaces(dst);
    Free(dst);
    dst=tmp; if(!dst)return NULL;
  }
  if (flags & SUF_SCALE_INDENT)
    dst2=ScaleIndent(dst,indent_scale_factor);
  else
    dst2=StrNew(dst,NULL); //Shorten to just right size.
  Free(dst);
  return dst2;
}
static U0 ScanFlags(U8 *_dst_flags,U8 *lst,U8 *src)
{/*More than 64 flags. Flags passed by ref.

Examples:
$LK,"ScanFlags",A="FF:::/Adam/Opt/Utils/Diff.HC,ScanFlags:2"$(&fuf_flags,Define("ST_FILE_UTIL_FLAGS"),fu_flags);

I64 flags=0;
ScanFlags(&flags,"R\0L\0Dump\0Scan\0","+Dump-R"); //Sets Bit#2, Clears Bit#0.
*/
  I64 i;
  U8 *buf,*ptr;
  if (src) {
    buf=MAlloc(StrLen(src)+1,NULL); if(!buf)return;
    while (*src) {
      while (*src && *src!='+' && *src!='-')
	src++;
      if (*src=='+') {
	src++;
	if (*src) {
	  ptr=buf;
	  while (*src && *src!='+' && *src!='-' &&
		*src!=CH_SPACE && *src!=CH_SHIFT_SPACE)
	    *ptr++=*src++;
	  *ptr=0;
	  i=LstMatch(buf,lst,0);
	  if (i>=0)
	    bitChange((U32)_dst_flags,i,1);
	  else {
	    Free(buf);
	    strFail();return;
	  }
	}
      } else if (*src=='-') {
	src++;
	if (*src) {
	  ptr=buf;
	  while (*src && *src!='+' && *src!='-' &&
		*src!=CH_SPACE && *src!=CH_SHIFT_SPACE)
	    *ptr++=*src++;
	  *ptr=0;
	  i=LstMatch(buf,lst,0);
	  if (i>=0)
	    bitChange((U32)_dst_flags,i,2);
	  else {
	    Free(buf);
	    strFail();return;
	  }
	}
      }
    }
    Free(buf);
  }
}
static U8 *StrPrintFlags(U8 *dst,U8 *lst,I64 flags)
{//Only 64 flags. Flags passed by value.
  I64 i;
  *dst=0;
  while (flags) {
    i=__builtin_ctzll(flags);
    flags&=(U64)flags-1;
    if(!strFlagAppend(dst,LstSub(i,lst)))return NULL;
  }
  return dst;
}
static I64 Str2I64(U8 *st,I64 radix,U8 **_end_ptr)
{//String to I64. Similar to strtoul().
//Allows radix change with "0x20" "0b1010" "0d123" "0o18".
  //Be careful of Str2I64("0b101",16)-->0xB101.
  Bool neg=FALSE;
  I64 ch; U64 res=0;
  if (!st || !(2<=radix && radix<=36)) {
    if (_end_ptr) *_end_ptr=st;
    return 0;
  }
  while (bitmapBit(strMaps[7],*st))
    st++;
  while (TRUE)
    switch (*st) {
      case '-':
	st++;
	neg=!neg;
	break;
      case '+':
	st++;
	break;
      case '0':
	st++;
	ch=ToUpper(*st);
	if (ch>='B' && (radix<=10 || ch>'A'+radix-11))
	  switch (ch) {
	    case 'B': radix=2;	st++; break;
	    case 'D': radix=10; st++; break;
	    case 'X': radix=16; st++; break;
	  }
      default:
	goto ai_cont;
    }
ai_cont:
  while (ch=ToUpper(*st++)) {
    if (radix>10) {
      if ('0'<=ch && ch<='9')
	res=res*radix+ch-'0';
      else if ('A'<=ch && ch<='A'+radix-11)
	res=res*radix+ch-'A'+10;
      else
	break;
    } else if ('0'<=ch && ch<='0'+radix-1)
      res=res*radix+ch-'0';
    else
      break;
  }
  if (_end_ptr) *_end_ptr=st-1;
  if (neg)
    return -res;
  else
    return res;
}
static F64 Str2F64(U8 *src,U8 **_end_ptr)
{/*String to F64.
Does not allow more than 18-digits
before or after the decimal point
because the numbers before and after
the decimal point are stored
in 64-bits.Use exponentiated forms
to avoid this.
*/
  U64 i; I64 j,k,ch;
  F64 d;
  Bool neg=FALSE,neg_e=FALSE;

  ch=*src++;
  while (bitmapBit(strMaps[7],ch))
    ch=*src++;
  if (ch=='-') {
    neg=TRUE;
    ch=*src++;
  }
  if (!StrNCmp(src-1,(U8*)"inf",3)) {
    d=__builtin_inf();
    src+=3;
    goto a2f_end;
  }
  if (ch==0xec) {
    d=__builtin_inf();
    src++;
    goto a2f_end;
  }
  i=0;
  while (TRUE) {
    if (bitmapBit(strMaps[5],ch))
      i=i*10+ch-'0';
    else {
      if (ch=='.' || ch=='e' || ch=='E')
	break;
      d=i;
      goto a2f_end;
    }
    ch=*src++;
  }
  if (ch=='.')
    ch=*src++;
  k=0;
  while (TRUE) {
    if (bitmapBit(strMaps[5],ch)) {
      i=i*10+ch-'0';
      k++;
    } else {
      if (ch=='e' || ch=='E')
	break;
      d=i*Pow10I64(-k);
      goto a2f_end;
    }
    ch=*src++;
  }
  ch=*src++;
  if (ch=='-') {
    neg_e=TRUE;
    ch=*src++;
  }
  j=0;
  while (TRUE) {
    if (bitmapBit(strMaps[5],ch))
      j=j>1000000000?1000000000:j*10+ch-'0';
    else {
      if (neg_e)
	d=i*Pow10I64(-j-k);
      else
	d=i*Pow10I64(j-k);
      goto a2f_end;
    }
    ch=*src++;
  }
a2f_end:
  if (_end_ptr) *_end_ptr=src-1;
  if (neg)
    return -d;
  else
    return d;
}
static CDate Str2Date(U8 *_src)
{/*"*+nnnn", "*-nnnn", "mm/dd", "mm/dd/yy"
It also supports some funs
SM() start of mon
EM() end of mon
SY() start of year
EY() end of year
Full expressions are not implimented
but you can do stuff like SM(*-7)+3
and it will return the 3rd day after
the start of mon for seven days before
today.
*/
  CDate res={0};
  CDateStruct ds,ds_now;
  U8 *src=MStrUtil(_src,SUF_REM_SPACES|SUF_TO_UPPER,0),
	*v=src?StrNew(src,NULL):NULL,
	*ptr=src;
  if(!v){Free(src);return res;}
  Bool start_mon=FALSE,end_mon=FALSE,
	start_year=FALSE,end_year=FALSE;

  MemSet(&ds,0,sizeof(CDateStruct));
  if (!StrNCmp(ptr,(U8*)"SM(",3)) {
    ptr+=3;
    start_mon=TRUE;
  } else if (!StrNCmp(ptr,(U8*)"EM(",3)) {
    ptr+=3;
    end_mon=TRUE;
  } else if (!StrNCmp(ptr,(U8*)"SY(",3)) {
    ptr+=3;
    start_year=TRUE;
  } else if (!StrNCmp(ptr,(U8*)"EY(",3)) {
    ptr+=3;
    end_year=TRUE;
  }
  if (*ptr=='*') {
    ptr++;
    if (*ptr=='+' || *ptr=='-')
      res.date=Str2I64(ptr,10,&ptr);
    res.raw+=fileNow();
  } else {
    StrFirstRem((char*)ptr,"/",(char*)v); //Put mon into v
    ds.mon=Str2I64(v,10,NULL);
    if (StrOcc((char*)ptr,'/')) {
      StrFirstRem((char*)ptr,"/",(char*)v); //Put day into v leaving year in ptr
      ds.day_of_mon=Str2I64(v,10,NULL);
      ds.year=Str2I64(ptr,10,&ptr);
      if ((U64)ds.year<100) //if not 4 digit year
	ds.year+=2000;
    } else {
      ds.day_of_mon=Str2I64(ptr,10,&ptr);
      Date2Struct(&ds_now,(CDate){.raw=fileNow()});
      ds.year=ds_now.year;
    }
    if(ds.mon<1||ds.mon>12||ds.day_of_mon<1||ds.day_of_mon>31||(U64)ds.year>9999){Free(src);Free(v);return res;}
    res=Struct2Date(&ds);
  }
  if (*ptr==')') ptr++;

  if (start_mon)
    res.date=FirstDayOfMon(res.date);
  else if (end_mon)
    res.date=LastDayOfMon(res.date);
  else if (start_year)
    res.date=FirstDayOfYear(res.date);
  else if (end_year)
    res.date=LastDayOfYear(res.date);

  if (*ptr=='+' || *ptr=='-')
    res.date+=(U32)Str2I64(ptr,10,NULL);
  Free(src);
  Free(v);
  return res;
}
static U8 *StrScan(U8 *src,U8 *fmt,I64 argc,I64 *argv)
{/*Opposite of sprintf().Pass ptrs to data to be scanned-in.
For "%s", pass ptr to ptr (be careful because addr
of array is the same as array--create ptr to array
and take addr.
*/
  U8 *buf=NULL,*ptr,*end=src+StrLen(src);
  Bool left_justify=FALSE;
  I64 ch,cur_arg=0,i,len,i_ptr,dec_len;
  I64 d_ptr;
  if (!fmt)
    goto failure;
  while (ch = *fmt++) {
    if (ch=='%') {
      if (*fmt=='%') {
	if(src==end)goto failure;
	src++;
	fmt++;
      } else {
	if (*fmt=='-') {
	  left_justify=TRUE;
	  fmt++;
	} else
	  left_justify=FALSE;
	len=0;
	while ('0'<=*fmt && *fmt<='9')
	  if(len>0x7fffffff)goto failure;else len=len*10+ (*fmt++ -'0');
	if (*fmt=='*') {
	  fmt++;
	  if (cur_arg>=argc)
	    goto failure;
	  len=argv[cur_arg++];
	}
	ch=*fmt++; if(!ch)goto failure;
	if (ch && !len) {
	  ptr=src;
	  while (*ptr && *ptr!=*fmt)
	    ptr++;
	  len=ptr-src;
	} else {
	  if (ch=='.') {
	    dec_len=0;
	    while ('0'<=*fmt && *fmt<='9')
	      if(dec_len>0x7fffffff)goto failure;else dec_len=dec_len*10+ (*fmt++-'0');
	    if (*fmt=='*') {
	      fmt++;
	      if (cur_arg>=argc)
		goto failure;
	      dec_len=argv[cur_arg++];
	    }
	    ch=*fmt++; if(!ch)goto failure;
	  }
	}
	if(len<0||len>end-src)goto failure;
        buf=MAlloc(len+1,NULL); if(!buf)goto failure;
	for (i=0;i<len;i++)
	  buf[i]=*src++;
	buf[i]=0;
	switch (ch) {
	  case 's':
	    if (cur_arg>=argc)
	      goto failure;
	    if(!scanPutString(argv[cur_arg++],buf,len))goto failure;
	    break;
	  case 'c':
	    if (cur_arg>=argc)
	      goto failure;
	    ptr=checked(argv[cur_arg++],1,1); if(!ptr)goto failure;
	    *ptr=*buf;
	    break;
	  case 'C':
	    if (cur_arg>=argc)
	      goto failure;
	    ptr=checked(argv[cur_arg++],1,1); if(!ptr)goto failure;
	    *ptr=ToUpper(*buf);
	    break;
	  case 'z':
	    if (cur_arg+1>=argc)
	      goto failure;
	    i_ptr=argv[cur_arg++];
	    memoryAccess(MEM_UPDATE,i_ptr,8,LstMatch(buf,checkedList(argv[cur_arg++]),0),'=',0);
	    break;
	  case 'Z':
	    if (cur_arg+1>=argc)
	      goto failure;
	    i_ptr=argv[cur_arg++];
	    memoryAccess(MEM_UPDATE,i_ptr,8,DefineMatch(buf,(U8*)literal(argv[cur_arg++]),0),'=',0);
	    break;
	  case 'd':
	    if (cur_arg>=argc)
	      goto failure;
	    i_ptr=argv[cur_arg++];
	    memoryAccess(MEM_UPDATE,i_ptr,8,Str2I64(buf,10,NULL),'=',0);
	    break;
	  case 'X':
	    if (cur_arg>=argc)
	      goto failure;
	    i_ptr=argv[cur_arg++];
	    memoryAccess(MEM_UPDATE,i_ptr,8,Str2I64(buf,16,NULL),'=',0);
	    break;
	  case 'b':
	    if (cur_arg>=argc)
	      goto failure;
	    i_ptr=argv[cur_arg++];
	    memoryAccess(MEM_UPDATE,i_ptr,8,Str2I64(buf,2,NULL),'=',0);
	    break;
	  case 'e':
	  case 'f':
	  case 'g':
	  case 'n':
	    if (cur_arg>=argc)
	      goto failure;
	    d_ptr=argv[cur_arg++];
	    memoryAccess(MEM_UPDATE,d_ptr,8,realBits(Str2F64(buf,NULL)),'=',0);
	    break;
	  case 'D':
	    if (cur_arg>=argc)
	      goto failure;
	    i_ptr=argv[cur_arg++];
	    memoryAccess(MEM_UPDATE,i_ptr,8,Str2Date(buf).raw,'=',0);
	    break;
	}
	Free(buf);buf=NULL; if(memoryFault)return NULL;
      }
    } else if(src<end)
      src++;
    else goto failure;
  }
  return src;
failure: Free(buf);strFail();return NULL;
}
static char *ExtChg(char *filename,char *extension)
{//Change filename extension.
  char *res=(char*)MAlloc(StrLen(filename)+1+StrLen(extension)+1,NULL);if(!res)return NULL;
  StrCpy(res,filename);
  if (FileExtDot(filename))
    FileExtRem(res,NULL);
  return addSuffix(res,extension);
}
static I64 FileAttr(char *name,I64 attr)
{
  if (IsDotZ(name))
    attr|=RS_ATTR_COMPRESSED;
  else
    attr&=~RS_ATTR_COMPRESSED;
  if (IsDotC(name))
    attr|=RS_ATTR_CONTIGUOUS;
  return attr;
}
static Bool FileNameChk(U8 *filename)
{//Return check for valid filename, not checking existence.
  U8 *ptr=filename;
  if (!filename) return FALSE;
  if (!*ptr) return FALSE;
  if (*ptr=='.') {
    if (!ptr[1]) return TRUE;
    if (ptr[1]=='.' && !ptr[2]) return TRUE;
  }
  if (StrLen(filename)>=CDIR_FILENAME_LEN) return FALSE;
  while (*ptr)
    if (!bitmapBit(strMaps[4],*ptr++))
      return FALSE;
  return TRUE;
}
static U8 *ToggleZorNotZ(U8 *name)
{//MAlloc name with Z if not Z or vice versa.
  U8 *res;
  if (IsDotZ((char*)name)) {
    res=StrNew(name,NULL);if(!res)return NULL;
    res[StrLen(name)-2]=0;
  } else
    {res=MAlloc(StrLen(name)+3,NULL);if(!res)return NULL;StrCpy((char*)res,(char*)name);addSuffix((char*)res,"Z");}
  return res;
}
static U0 SPutChar(U8 **_dst,U8 ch,U8 **_buf)
{
  I64 i;
  U8 *dst=*_dst,*buf;
  if (_buf) {
    buf=*_buf;
    i=dst-buf;
    if (i>=MSize(buf)) {
      buf=MAlloc((i<<1)+1,NULL);if(!buf){strFail();return;}
      memcpy(buf,*_buf,i);
      Free(*_buf);
      dst=buf+i;
      *_buf=buf;
    }
  }
  *dst++=ch;
  *_dst=dst;
}
static U8 *MPrintQ(U8 *ptr,I64 flags)
{
  U8 **_buf,*buf,**_dst,*dst,buf2[8],*ptr2;
  I64 ch;
  buf=MAlloc(STR_LEN,NULL);if(!buf)return NULL;
  _buf=&buf;
  dst=buf;
  _dst=&dst;
  if (ptr)
    while (ch=*ptr++) {
      switch (ch) {
	case '$':
	  if (flags&PRTF_DOLLAR) {
	    SPutChar(_dst,'\\',_buf);
	    SPutChar(_dst,'d',_buf);
	  } else {
	    SPutChar(_dst,ch,_buf);
	    SPutChar(_dst,ch,_buf);
	  }
	  break;
	case '%':
	  SPutChar(_dst,ch,_buf);
	  if (flags&PRTF_SLASH)
	    SPutChar(_dst,ch,_buf);
	  break;
	case '\n':
	  SPutChar(_dst,'\\',_buf);
	  SPutChar(_dst,'n',_buf);
	  break;
	case '\r':
	  SPutChar(_dst,'\\',_buf);
	  SPutChar(_dst,'r',_buf);
	  break;
	case '\t':
	  SPutChar(_dst,'\\',_buf);
	  SPutChar(_dst,'t',_buf);
	  break;
	case '"':
	case '\\':
	  SPutChar(_dst,'\\',_buf);
	  SPutChar(_dst,ch,_buf);
	  break;
	default:
	  if (ch>=CH_SHIFT_SPACE && ch!=0x7F)
	    SPutChar(_dst,ch,_buf);
	  else {
	    buf2[0]='\\';buf2[1]='x';*StrPrintHex(buf2+2,ch,2)=0;
	    ptr2=buf2;
	    while (*ptr2)
	      SPutChar(_dst,*ptr2++,_buf);
	  }
      }
    }
  SPutChar(_dst,0,_buf);
  if(memoryFault){Free(buf);return NULL;}
  return buf;
}
static U8 *MPrintq(U8 *ptr,I64 flags)
{
  U8 **_buf,*buf,**_dst,*dst;
  I64 i,j,ch,ch1;
  buf=MAlloc(STR_LEN,NULL);if(!buf)return NULL;
  _buf=&buf;
  dst=buf;
  _dst=&dst;
  if (ptr)
    while (ch=*ptr++) {
      ch1=*ptr;
      switch (ch) {
	case '\\':
	  switch (ch1) {
	    
	      case '0':
		SPutChar(_dst,0,_buf);
		goto after_escape;
	      case '\'':
		SPutChar(_dst,'\'',_buf);
		goto after_escape;
	      case '`':
		SPutChar(_dst,'`',_buf);
		goto after_escape;
	      case '"':
		SPutChar(_dst,'"',_buf);
		goto after_escape;
	      case '\\':
		SPutChar(_dst,'\\',_buf);
		goto after_escape;
	      case 'd':
		SPutChar(_dst,'$',_buf);
		goto after_escape;
	      case 'n':
		SPutChar(_dst,'\n',_buf);
		goto after_escape;
	      case 'r':
		SPutChar(_dst,'\r',_buf);
		goto after_escape;
	      case 't':
		SPutChar(_dst,'\t',_buf);
		goto after_escape;
	    after_escape:
	      ptr++;
	      break;

	    case 'x':
	    case 'X':
	      i=0;
	      ptr++;
	      for (j=0;j<2;j++) {
		ch1=ToUpper(*ptr++);
		if (bitmapBit(strMaps[6],ch1)) {
		  if (ch1<='9')
		    i=(i<<4)+ch1-'0';
		  else
		    i=(i<<4)+ch1-'A'+10;
		} else {
		  ptr--;
		  break;
		}
	      }
	      SPutChar(_dst,i,_buf);
	      break;

	    default:
	      SPutChar(_dst,ch,_buf);
	  }
	  break;
	case '$':
	  SPutChar(_dst,ch,_buf);
	  if (ch1=='$')
	    ptr++;
	  break;
	case '%':
	  SPutChar(_dst,ch,_buf);
	  if (flags&PRTF_SLASH && ch1=='%')
	    ptr++;
	  break;
	default:
	  SPutChar(_dst,ch,_buf);
      }
    }
  SPutChar(_dst,0,_buf);
  if(memoryFault){Free(buf);return NULL;}
  return buf;
}
static U8 *MPrintTime(CDate cdt)
{
  CDateStruct ds;
  Date2Struct(&ds,cdt);
  U8 *p=StrNew((U8*)"00:00:00",NULL); if(!p)return NULL;
  digits((char*)p+0,ds.hour,2,10);
  digits((char*)p+3,ds.min,2,10);
  digits((char*)p+6,ds.sec,2,10);
  return p;
}
static U8 *MPrintDate(CDate cdt)
{
  CDateStruct ds;
  Date2Struct(&ds,cdt);
  U8 *p=StrNew((U8*)"00/00/00",NULL); if(!p)return NULL;
  digits((char*)p+0,ds.mon,2,10);
  digits((char*)p+3,ds.day_of_mon,2,10);
  digits((char*)p+6,ds.year%100,2,10);
  return p;
}
