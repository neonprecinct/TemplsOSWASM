static I64 rangeSum(I64 lo,I64 hi) {
  I64 i,sum=0;
  for (i=lo;i<hi;i++)
    sum+=i;
  return sum;
}
static I64 radixCompare(I32 *e1,I32 *e2)
{
  return (I64)*e1-*e2;
}
static Bool radixGeneric(U8 *base,I64 num,U8 *tmp,int depth)
{//Not public
  if(depth>80)return FALSE;
  I64 i,width=sizeof(I32);
  I64 left,right; U8 *pivot=tmp+width;
  left =0;
  right=(num-1)*width;
  memcpy(pivot,base+num/2*width,width);
  do {
    while (radixCompare((I32 *)(base+left),(I32 *)pivot)<0)
      left+=width;
    while (radixCompare((I32 *)(base+right),(I32 *)pivot)>0)
      right-=width;
    if (left<=right) {
      if (left!=right) {
	memcpy(tmp,base+right,width);
	memcpy(base+right,base+left,width);
	memcpy(base+left,tmp,width);
      }
      left+=width;
      right-=width;
    }
  } while (left<=right);
  i=1+right/width;
  if (1<i && i<num)
    if(!radixGeneric(base,i,tmp,depth+1))return FALSE;
  i=num+(-left)/width;
  if (1<i && i<num)
    if(!radixGeneric(base+left,i,tmp,depth+1))return FALSE;
  return TRUE;
}
static Bool radixSpecial(I32 *base,I64 num,I64 *budget)
{//By customizing, we dramatically improve it!
//Cut and paste from $LK,"QSortI64",A="MN:QSortI64"$().
  I64 i;
  I32 *less,*greater,pivot;
  if (num>1) {
    do {
      *budget-=num;
      if(*budget<0)return FALSE;
      less=base;
      greater=base+num;
      pivot=base[num/2];
      while (less<greater) {
	if (*less<=pivot)
	  less++;
	else {
	  greater--;
	  {I32 temp=*less;*less=*greater;*greater=temp;}
	}
      }
      i=less-base;
      if (i==num) {//All less or equ to pivot

	//Point greater to first less
	do greater--;
	while (--i && *greater==pivot);

	if (i) {
	  less=base+num/2; //Pivot was not moved, point to it
	  if (less<greater)
	    {I32 temp=*less;*less=*greater;*greater=temp;}
	  else i++;
	  num=i;
	} else //All equ
	  break;
      } else if (i<num/2) {
	if(!radixSpecial(base,i,budget))return FALSE;
	num-=i;
	base=greater;
      } else {
	if(!radixSpecial(greater,num-i,budget))return FALSE;
	num=i;
      }
    } while (num>1);
  }
  return TRUE;
}

// The source loops above receive only an aligned, complete live heap span.
// Keep their bound at the ISO's full input size. No callback or data
// address crosses the browser boundary.
static Bool radixSort(I64 addr, I64 count, I64 special) {
  if ((U64)addr>0xffffffffU || (addr&3) || count<1 || count>1000000 ||
      (U64)special>1 || (U32)addr-(U32)region.arena>=sizeof region.arena ||
      heapRemaining((U8 *)(U32)addr)<count*(I64)sizeof(I32))return FALSE;
  if (special) {
    I64 budget=96*count;
    return radixSpecial((I32 *)(U32)addr,count,&budget);
  }
  I32 tmp[2];
  return radixGeneric((U8 *)(U32)addr,count,(U8 *)tmp,0);
}
