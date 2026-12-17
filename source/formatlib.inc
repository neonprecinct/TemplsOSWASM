#define TMP_BUF_LEN	256
#define SLOP		8


static const U8 sys_pos_pows_lets[]={31,75,77,71,84,80,69,90,89};
static const U8 sys_neg_pows_lets[]={31,109,230,110,112,102,97,122,121};
static U0 StrPrintFunSeg(U8 *buf,I64 addr,I64 field_len,I64 flags)
{
  if (addr && getWorld(world.dbg[0]+OFF_dbg_fun_seg_cache,8)) {
    U8 *label=CAlloc(TMP_BUF_LEN,Fs);
    if (label) {
      isoRoutine("StrPrintFunSeg",(U32)label,addr,field_len,flags,0,0);
      memcpy(buf,label,TMP_BUF_LEN);
      buf[TMP_BUF_LEN-1]=0;
      Free(label);
      return;
    }
  }
  if (flags&PRTF_COMMA)
    StrCpy((char*)buf,".");
  else if (flags&PRTF_TRUNCATE && field_len)
    addressText(buf,addr,field_len);
  else
    addressText(buf,addr,0);
}
static U0 OutStr(U8 *ptr,U8 **_buf,U8 **_dst,I64 len,I64 flags)
{
  I64 i,j; if(memoryFault)return;
  if (!ptr)
    i=0;
  else
    i=StrLen(ptr);
  if (flags&PRTF_TRUNCATE && i>len)
    i=len;
  if (i>FORMAT_LIMIT-(*_dst-*_buf) || len>FORMAT_LIMIT-(*_dst-*_buf)) {
    memoryFault=1;
    return;
  }
  if (flags&PRTF_LEFT_JUSTIFY) {
    for (j=0;j<i;j++)
      formatPut(_dst,*ptr++,_buf);
    for (j=0;j<len-i;j++)
      formatPut(_dst,CH_SPACE,_buf);
  } else {
    for (j=0;j<len-i;j++)
      formatPut(_dst,CH_SPACE,_buf);
    for (j=len-i;j<len;j++)
      formatPut(_dst,*ptr++,_buf);
  }
}
static U8 *StrPrintJoin(U8 *dst,U8 *fmt,I64 argc,I64 *argv)
{/*$LK,"Print(\"\") Fmt Strings",A="FI:::/Doc/Print.DD"$
In float formatting, do not exceed 18-digits
before or after the decimal point
because the numbers before and after
the decimal point are stored
in 64-bits.Use exponentiated forms
to avoid this.
*/
  I64 i,j,l,ch,k,k0,n,n0,len,dec_len,flags,
	aux_fmt_num,comma_cnt,comma_fmt_cnt,cur_arg=0;
  U64 m;
  F64 d,d1;

  U8 *ptr,**_buf,*buf,**_dst,tmp_buf[TMP_BUF_LEN],tmp_buf2[TMP_BUF_LEN*2];

  if (!fmt||memoryFault)return NULL;
  U8 *caller=dst;
  buf=MAlloc(STR_LEN,NULL);
  if(!buf)return NULL;
  _buf=&buf;
  dst=buf;
  _dst=&dst;

  while (!memoryFault && (ch = *fmt++)) {
    if (ch=='%') {
      flags=0;
      if (*fmt=='-') {
	flags|=PRTF_LEFT_JUSTIFY;
	fmt++;
      }
      if (*fmt=='0') {
	flags|=PRTF_PAD_ZERO;
	fmt++;
      }
      len=0;
      while ('0'<=*fmt && *fmt<='9')
	if(len>FORMAT_LIMIT)goto badFormat;else len=len*10+ *fmt++ -'0';
      if (*fmt=='*') {
	fmt++;
	if (cur_arg>=argc)
	  goto badFormat;
	len=argv[cur_arg++];
      }
      dec_len=0;
      if (*fmt=='.') {
	fmt++;
	while ('0'<=*fmt && *fmt<='9')
	  if(dec_len>FORMAT_LIMIT)goto badFormat;else dec_len=dec_len*10+ *fmt++ -'0';
	if (*fmt=='*') {
	  fmt++;
	  if (cur_arg>=argc)
	    goto badFormat;
	  dec_len=argv[cur_arg++];
	}
	flags|=PRTF_DECIMAL;
      }

      aux_fmt_num=0;
      while (TRUE) {
	switch (*fmt) {
	  
	    case '$':
	      flags|=PRTF_DOLLAR;
	      goto advanceFlag;
	    case '/':
	      flags|=PRTF_SLASH;
	      goto advanceFlag;
	    case ',':
	      flags|=PRTF_COMMA;
	      goto advanceFlag;
	    case 't':
	      flags|=PRTF_TRUNCATE;
	      goto advanceFlag;
	    case 'l': //harmless
	      goto advanceFlag;
	  advanceFlag:
	    fmt++;
	    break;

	  case 'h':
	    fmt++;
	    flags|=PRTF_AUX_FMT_NUM;
	    if (*fmt=='?') {
	      fmt++;
	      flags|=PRTF_QUESTION;
	    } else {
	      if (*fmt=='*') {
		fmt++;
		if (cur_arg>=argc)
		  goto badFormat;
		aux_fmt_num=argv[cur_arg++];
	      } else {
		if (*fmt=='-') {
		  fmt++;
		  flags|=PRTF_NEG_AUX_FMT_NUM;
		}
		while ('0'<=*fmt && *fmt<='9')
		  if(aux_fmt_num>FORMAT_LIMIT)goto badFormat;else aux_fmt_num=aux_fmt_num*10+ *fmt++ -'0';
		if (flags&PRTF_NEG_AUX_FMT_NUM)
		  aux_fmt_num=-aux_fmt_num;
	      }
	    }
	    break;
	  default:
	    goto sp_arg;
	}
      }

      sp_arg:
      if(memoryFault || !*fmt || len>FORMAT_LIMIT || dec_len>FORMAT_LIMIT ||
         aux_fmt_num>FORMAT_LIMIT || aux_fmt_num < -FORMAT_LIMIT)goto badFormat;
      if(len<0)len=0;
      if(dec_len<0)dec_len=0;
      k=0;
      switch (*fmt++) {
	
	  case 'F':
	    if (cur_arg>=argc)
	      goto badFormat;
	    ptr=formatFile(argv[cur_arg++],flags&PRTF_DOLLAR);
            goto ownedString;
	  case 'Q':
	    if (cur_arg>=argc)
	      goto badFormat;
	    ptr=MPrintQ((U8*)literal(argv[cur_arg++]),flags);
	    goto ownedString;
	  case 'q':
	    if (cur_arg>=argc)
	      goto badFormat;
	    ptr=MPrintq((U8*)literal(argv[cur_arg++]),flags);
	    goto ownedString;
	  case 'D':
	    if (cur_arg>=argc)
	      goto badFormat;
	    ptr=MPrintDate((CDate){.raw=argv[cur_arg++]});
	    goto ownedString;
	  case 'T':
	    if (cur_arg>=argc)
	      goto badFormat;
	    ptr=MPrintTime((CDate){.raw=argv[cur_arg++]});
	    goto ownedString;
	ownedString:
	  OutStr(ptr,_buf,_dst,len,flags);
	  Free(ptr);
	  break;

	
	  case 's':
	    if (cur_arg>=argc)
	      goto badFormat;
	    ptr=(U8*)literal(argv[cur_arg++]);
	    goto borrowedString;
	  case 'S':
	    if (cur_arg>=argc)
	      goto badFormat;
	    ptr=Define((U8*)literal(argv[cur_arg++]));
	    goto borrowedString;
	  case 'z':
	    if (cur_arg+1>=argc)
	      goto badFormat;
	    ptr=LstSub(argv[cur_arg],checkedList(argv[cur_arg+1]));
	    cur_arg=cur_arg+2;
	    goto borrowedString;
	  case 'Z':
	    if (cur_arg+1>=argc)
	      goto badFormat;
	    ptr=DefineSub(argv[cur_arg],(U8*)literal(argv[cur_arg+1]));
	    cur_arg=cur_arg+2;
	    goto borrowedString;
	borrowedString:
	  OutStr(ptr,_buf,_dst,len,flags);
	  break;

	
	  case 'c':
	    if (cur_arg>=argc)
	      goto badFormat;
	    memcpy(tmp_buf,&argv[cur_arg++],8);
	    tmp_buf[8]=0;
	    goto repeatChars;
	  case 'C':
	    if (cur_arg>=argc)
	      goto badFormat;
	    memcpy(tmp_buf,&argv[cur_arg++],8);
	    tmp_buf[8]=0;
	    ptr=tmp_buf;
	    while (*ptr) {
	      *ptr=ToUpper(*ptr);
	      ptr++;
	    }
	    goto repeatChars;
	repeatChars:
	  if (!(flags&PRTF_AUX_FMT_NUM))
	    aux_fmt_num=1;
	  if(aux_fmt_num>0 && len>FORMAT_LIMIT/aux_fmt_num)goto badFormat;
          while (!memoryFault && aux_fmt_num-->0)
	    OutStr(tmp_buf,_buf,_dst,len,flags);
	  break;

	case 'p':
	  if (cur_arg>=argc)
	    goto badFormat;
	  StrPrintFunSeg(tmp_buf,argv[cur_arg++],len,flags);
	  OutStr(tmp_buf,_buf,_dst,len,flags);
	  break;
	case 'P':
	  if (cur_arg>=argc)
	    goto badFormat;
	  StrPrintFunSeg(tmp_buf,argv[cur_arg],len,flags);
	  addressLink(tmp_buf2,tmp_buf,argv[cur_arg]);
          OutStr(tmp_buf2,_buf,_dst,len,flags);
          cur_arg++;
	  break;
	case 'd':
	  if (cur_arg>=argc)
	    goto badFormat;
	  m=argv[cur_arg++];
	  if ((I64)m<0) {
	    flags|=PRTF_NEG;
	    m=-m;
	  }
sp_out_dec:
	  if (flags&PRTF_AUX_FMT_NUM) {
	    if (!len) len=12;
	    d=m;
	    goto sp_out_eng;
	  }
	  if (flags&PRTF_COMMA) {
	    comma_fmt_cnt=comma_cnt=3;
	    do {
	      tmp_buf[k++]=formatMod(&m,10)+'0';
	      if (!m) break;
	      if (!--comma_cnt) {
		tmp_buf[k++]=',';
		comma_cnt=3;
	      }
	    } while (k<TMP_BUF_LEN-SLOP);
sp_out_comma_num:
	    if (flags&PRTF_NEG)
	      i=1;
	    else
	      i=0;
	    if (len<0)
	      len=0;
	    if (flags&PRTF_TRUNCATE && k+i>len)
	      k=len-i;
	    if (k<0)
	      k=0;
	    if (flags&PRTF_PAD_ZERO) {
	      if (flags&PRTF_NEG)
		formatPut(_dst,'-',_buf);
	      comma_cnt=(len-k-i+comma_fmt_cnt-comma_cnt+1)
	      %(comma_fmt_cnt+1)+1;
	      for (;i<len-k;i++) {
		if (!--comma_cnt) {
		  formatPut(_dst,',',_buf);
		  comma_cnt=comma_fmt_cnt;
		  if (++i>=len-k)
		    break;
		}
		formatPut(_dst,'0',_buf);
	      }
	    } else {
	      for (;i<len-k;i++)
		formatPut(_dst,CH_SPACE,_buf);
	      if (flags&PRTF_NEG)
		formatPut(_dst,'-',_buf);
	    }
	  } else {
	    do {
	      tmp_buf[k++]=formatMod(&m,10)+'0';
	      if (!m) break;
	    } while (k<TMP_BUF_LEN-SLOP);
sp_out_num:
	    if (flags&PRTF_NEG)
	      i=1;
	    else
	      i=0;
	    if (len<0)
	      len=0;
	    if (flags&PRTF_TRUNCATE && k+i>len)
	      k=len-i;
	    if (k<0)
	      k=0;
	    if (flags&PRTF_PAD_ZERO) {
	      if (flags&PRTF_NEG)
		formatPut(_dst,'-',_buf);
	      for (;i<len-k;i++)
		formatPut(_dst,'0',_buf);
	    } else {
	      for (;i<len-k;i++)
		formatPut(_dst,CH_SPACE,_buf);
	      if (flags&PRTF_NEG)
		formatPut(_dst,'-',_buf);
	    }
	  }
	  for (i=k-1;i>=0;i--)
	    formatPut(_dst,tmp_buf[i],_buf);
	  break;
	case 'u':
	  if (cur_arg>=argc)
	    goto badFormat;
	  m=argv[cur_arg++];
	  goto sp_out_dec;
	case 'f':
	  if (cur_arg>=argc)
	    goto badFormat;
	  d=realValue(argv[cur_arg++]);
          if(__builtin_isnan(d)){OutStr((U8*)"NaN",_buf,_dst,len,flags);break;}
	  if (d<0) {
	    flags|=PRTF_NEG;
	    d=-d;
	  }

	  if (__builtin_isinf(d)) {
sp_out_inf:
	    if (flags&PRTF_NEG)
	      i=1;
	    else
	      i=0;
	    k=1;
	    if (len<0)
	      len=0;
	    if (flags&PRTF_TRUNCATE && k+i>len)
	      k=len-i;
	    if (k<0)
	      k=0;
	    for (;i<len-k;i++)
	      formatPut(_dst,CH_SPACE,_buf);
	    if (flags&PRTF_NEG)
	      formatPut(_dst,'-',_buf);
	    for (i=0;i<k;i++)
	      formatPut(_dst,0xec,_buf);
	    break;
	  }

	  sp_out_f:
	  if (dec_len<0)
	    dec_len=0;
	  n=d?(I64)Log10(d):0;
	  if (i=dec_len) {
	    if (flags&PRTF_COMMA)
	      i=i-i/4;
	    if (n+i>17) {
	      n+=i-17;
	      d*=Pow10I64(i-n);
	    } else {
	      n=0;
	      d*=Pow10I64(i);
	    }
	    i=dec_len;
	  } else if (n>17) {
	    n-=17;
	    d*=Pow10I64(-n);
	  } else
	    n=0;

	  if(!(d>=0 && d<0x1p64))goto badFormat;
          m=(U64)__builtin_nearbyint(d);
	  if (flags&PRTF_COMMA) {
	    comma_cnt=i&3;
	    while (i-- && k<TMP_BUF_LEN-SLOP) {
	      if (i>2 && !comma_cnt--) {
		tmp_buf[k++]=',';
		comma_cnt=2;
		if (!--i) break;
	      }
	      if (n) {
		n--;
		tmp_buf[k++]='0';
	      } else
		tmp_buf[k++]=formatMod(&m,10)+'0';
	      if (!i) break;
	    }
	  } else {
	    while (i-- && k<TMP_BUF_LEN-SLOP) {
	      if (n) {
		n--;
		tmp_buf[k++]='0';
	      } else
		tmp_buf[k++]=formatMod(&m,10)+'0';
	    }
	  }
	  if (dec_len)
	    tmp_buf[k++]='.';
	  if (flags&PRTF_COMMA) {
	    comma_cnt=3;
	    do {
	      if (n) {
		n--;
		tmp_buf[k++]='0';
	      } else
		tmp_buf[k++]=formatMod(&m,10)+'0';
	      if (!m) break;
	      if (!--comma_cnt) {
		tmp_buf[k++]=',';
		comma_cnt=3;
	      }
	    } while (k<TMP_BUF_LEN-SLOP);
	  } else {
	    do {
	      if (n) {
		n--;
		tmp_buf[k++]='0';
	      } else
		tmp_buf[k++]=formatMod(&m,10)+'0';
	      if (!m) break;
	    } while (k<TMP_BUF_LEN-SLOP);
	  }
	  goto sp_out_num;
	case 'e':
	  if (!len) len=12;
	  flags|=PRTF_TRUNCATE;

	  if (cur_arg>=argc)
	    goto badFormat;
	  d=realValue(argv[cur_arg++]);
          if(__builtin_isnan(d)){OutStr((U8*)"NaN",_buf,_dst,len,flags);break;}
	  if (d<0) {
	    flags|=PRTF_NEG;
	    d=-d;
	  }
	  if (__builtin_isinf(d)) goto sp_out_inf;

	  if (d)
	    n=__builtin_floor(Log10(d));
	  else
	    n=0;
sp_out_e:
	  d=unscale10(d,n);

	  k0=k;
	  for (l=0;l<2;l++) {
	    n0=n;
	    if (n<0) {
	      n=-n;
	      flags|=PRTF_NEG_E;
	    } else
	      flags&=~PRTF_NEG_E;

	    i=3;
	    do tmp_buf[k++]=ModU64(&n,10)+'0';
	    while (n && i--);
	    if (flags&PRTF_NEG_E)
	      tmp_buf[k++]='-';
	    tmp_buf[k++]='e';
	    dec_len=len-k-2;
	    if (flags&PRTF_NEG)
	      dec_len--;

	    if (d) {
	      d1=d+Pow10I64(-dec_len)/2;
	      if (d1<1.0) {
		d*=10;
		n=n0-1;
		k=k0;
	      } else if (d1>=10) {
		d/=10;
		n=n0+1;
		k=k0;
	      } else
		break;
	    } else
	      break;
	  }

	  goto sp_out_f;
	case 'g':
	  if (!len) len=12;
	  flags|=PRTF_TRUNCATE;
	  if (cur_arg>=argc)
	    goto badFormat;
	  d=realValue(argv[cur_arg++]);
          if(__builtin_isnan(d)){OutStr((U8*)"NaN",_buf,_dst,len,flags);break;}
	  if (d<0) {
	    flags|=PRTF_NEG;
	    d=-d;
	  }
	  if (__builtin_isinf(d)) goto sp_out_inf;
	  if (d)
	    n=__builtin_floor(Log10(d));
	  else
	    n=0;
	  if (n>=len-1-dec_len || n<-(dec_len-1))
	    goto sp_out_e;
	  else
	    goto sp_out_f;
	case 'n':
	  if (!len) len=12;
	  flags|=PRTF_TRUNCATE;
	  if (cur_arg>=argc)
	    goto badFormat;
	  d=realValue(argv[cur_arg++]);
          if(__builtin_isnan(d)){OutStr((U8*)"NaN",_buf,_dst,len,flags);break;}
	  if (d<0) {
	    flags|=PRTF_NEG;
	    d=-d;
	  }
sp_out_eng: //Engineering notation
	  if (__builtin_isinf(d)) goto sp_out_inf;
	  if (d)
	    n=FloorI64(__builtin_floor(Log10(d)),3);
	  else
	    n=0;
	  d=unscale10(d,n);

	  if (n<0) {
	    n=-n;
	    flags|=PRTF_NEG_E;
	  }
	  if (flags&PRTF_AUX_FMT_NUM && n>=-24 && n<=24) {
	    if (flags&PRTF_QUESTION) {
	      if (flags&PRTF_NEG_E)
		i=-n/3;
	      else
		i=n/3;
	      j=0;
	    } else {
	      if (flags&PRTF_NEG_E)
		j=-n-aux_fmt_num;
	      else
		j=n-aux_fmt_num;
	      d*=Pow10I64(j);
	      i=aux_fmt_num/3; if(i < -8 || i>8)goto badFormat;
	    }
	    if (i<0)
	      tmp_buf[k++]=sys_neg_pows_lets[-i];
	    else if (i>0)
	      tmp_buf[k++]=sys_pos_pows_lets[i];
	    else if (len!=0)
	      tmp_buf[k++]=CH_SPACE;
	    if (!(flags&PRTF_DECIMAL)) {
	      dec_len=len-k-2;
	      if (flags&PRTF_NEG)
		dec_len--;
	      if (j>0) {
		if (flags&PRTF_COMMA)
		  dec_len-=4*j/3;
		else
		  dec_len-=j;
	      }
	      d1=d+Pow10I64(-dec_len+1)/2;
	      if (d1>=10) {
		dec_len--;
		if (d1>=100)
		  dec_len--;
	      }
	    }
	  } else {
	    i=3;
	    do tmp_buf[k++]=ModU64(&n,10)+'0';
	    while (n && i--);
	    if (flags&PRTF_NEG_E)
	      tmp_buf[k++]='-';
	    tmp_buf[k++]='e';
	    if (!dec_len) {
	      dec_len=len-k-2;
	      if (flags&PRTF_NEG)
		dec_len--;
	      d1=d+Pow10I64(-dec_len+1)/2;
	      if (d1>=10) {
		dec_len--;
		if (d1>=100)
		  dec_len--;
	      }
	    }
	  }
	  if (flags&PRTF_COMMA) {
	    if (len && dec_len>0 && !(dec_len&3))
	      tmp_buf[k++]=',';
	    dec_len-=dec_len/4;
	  }
	  goto sp_out_f;
	case 'X':
	  if (cur_arg>=argc)
	    goto badFormat;
	  m=argv[cur_arg++];
	  if (flags&PRTF_COMMA) {
	    comma_fmt_cnt=comma_cnt=4;
	    do {
	      tmp_buf[k]= (m&15)+'0';
	      if (tmp_buf[k]>'9') tmp_buf[k]+='A'-0x3A;
	      k++;
	      m>>=4;
	      if (!m) break;
	      if (!--comma_cnt) {
		tmp_buf[k++]=',';
		comma_cnt=4;
	      }
	    } while (k<TMP_BUF_LEN-SLOP);
	    goto sp_out_comma_num;
	  } else {
	    do {
	      tmp_buf[k]= (m&15)+'0';
	      if (tmp_buf[k]>'9') tmp_buf[k]+='A'-0x3A;
	      k++;
	      m>>=4;
	    } while (m && k<TMP_BUF_LEN-SLOP);
	    goto sp_out_num;
	  }
	case 'x':
	  if (cur_arg>=argc)
	    goto badFormat;
	  m=argv[cur_arg++];
	  if (flags&PRTF_COMMA) {
	    comma_fmt_cnt=comma_cnt=4;
	    do {
	      tmp_buf[k]= (m&15)+'0';
	      if (tmp_buf[k]>'9') tmp_buf[k]+='a'-0x3A;
	      k++;
	      m>>=4;
	      if (!m) break;
	      if (!--comma_cnt) {
		tmp_buf[k++]=',';
		comma_cnt=4;
	      }
	    } while (k<TMP_BUF_LEN-SLOP);
	    goto sp_out_comma_num;
	  } else {
	    do {
	      tmp_buf[k]= (m&15)+'0';
	      if (tmp_buf[k]>'9') tmp_buf[k]+='a'-0x3A;
	      k++;
	      m>>=4;
	    } while (m && k<TMP_BUF_LEN-SLOP);
	    goto sp_out_num;
	  }
	case 'b':
	case 'B':
	  if (cur_arg>=argc)
	    goto badFormat;
	  m=argv[cur_arg++];
	  if (flags&PRTF_COMMA) {
	    comma_fmt_cnt=comma_cnt=4;
	    do {
	      tmp_buf[k++]= (m&1)+'0';
	      m>>=1;
	      if (!m) break;
	      if (!--comma_cnt) {
		tmp_buf[k++]=',';
		comma_cnt=4;
	      }
	    } while (k<TMP_BUF_LEN-SLOP);
	    goto sp_out_comma_num;
	  } else {
	    do {
	      tmp_buf[k++]= (m&1)+'0';
	      m>>=1;
	    } while (m && k<TMP_BUF_LEN-SLOP);
	    goto sp_out_num;
	  }
	case '%':
	  formatPut(_dst,'%',_buf);
	  break;
      }
    } else
      formatPut(_dst,ch,_buf);
  }
  formatPut(_dst,0,_buf);
  if(memoryFault)goto badFormat;
  if(caller){
    I64 used=dst-buf;
    if(!checked((U32)caller,used,1))goto badFormat;
    memcpy(caller,buf,used);
    Free(buf);
    return caller;
  }
  return buf;
badFormat:
  Free(buf);
  memoryFault=1;
  return NULL;
}
static U8 *StrPrint(U8 *dst,U8 *fmt,I64 argc,I64 *argv)
{//See $LK,"StrPrintJoin",A="MN:StrPrintJoin"$().
  return StrPrintJoin(dst,fmt,argc,argv);
}
static U8 *CatPrint(U8 *_dst,U8 *fmt,I64 argc,I64 *argv)
{//StrCat().See $LK,"StrPrintJoin",A="MN:StrPrintJoin"$().
  U8 *dst=_dst;
  while (*dst)
    dst++;
  if(!StrPrintJoin(dst,fmt,argc,argv))return NULL;
  return _dst;
}
static U0 Print(U8 *fmt,I64 argc,I64 *argv)
{//$LK,"Print(\"\") Fmt Strings",A="FI:::/Doc/Print.DD"$.See $LK,"StrPrintJoin",A="MN:StrPrintJoin"$().
//Don't use this.  $LK,"See Print() shortcut.",A="FF:::/Doc/HolyC.DD,DemoHolyC"$
  U8 *buf=StrPrintJoin(NULL,fmt,argc,argv);
  if(buf)outputString(buf);//Don't use PutS().  $LK,"See Print() shortcut.",A="FF:::/Doc/HolyC.DD,DemoHolyC"$
  Free(buf);
}
static U8 *MStrPrint(U8 *fmt,I64 argc,I64 *argv)
{//MAlloc StrPrint.See $LK,"StrPrintJoin",A="MN:StrPrintJoin"$().
  U8 *res,*buf=StrPrintJoin(NULL,fmt,argc,argv);
  if(!buf)return NULL;
  res=StrNew(buf,NULL);
  Free(buf);
  return res;
}
