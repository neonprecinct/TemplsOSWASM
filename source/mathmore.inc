
static U8 set_bits_table[256], rev_bits_table[256];
static void initBitTables(void) {
  static Bool ready;
  if(ready)return;
  ready=TRUE;
  I64 i,j;
  for (i=0;i<256;i++)
    for (j=0;j<8;j++) {
      if (Bt(&i,7-j))	rev_bits_table[i]|=1U<<j;
      if (Bt(&i,j))	set_bits_table[i]++;
    }

}
U16 EndianU16(U16 d)
{//Swap big<-->little endian.
  I64 res=0;
  ((U8*)&res)[1]=((U8*)&d)[0];
  ((U8*)&res)[0]=((U8*)&d)[1];
  return res;
}
U32 EndianU32(U32 d)
{//Swap big<-->little endian.
  I64 res=0;
  ((U8*)&res)[3]=((U8*)&d)[0];
  ((U8*)&res)[2]=((U8*)&d)[1];
  ((U8*)&res)[1]=((U8*)&d)[2];
  ((U8*)&res)[0]=((U8*)&d)[3];
  return res;
}
I64 EndianI64(I64 d)
{//Swap big<-->little endian.
  U64 res;
  ((U8*)&res)[7]=((U8*)&d)[0];
  ((U8*)&res)[6]=((U8*)&d)[1];
  ((U8*)&res)[5]=((U8*)&d)[2];
  ((U8*)&res)[4]=((U8*)&d)[3];
  ((U8*)&res)[3]=((U8*)&d)[4];
  ((U8*)&res)[2]=((U8*)&d)[5];
  ((U8*)&res)[1]=((U8*)&d)[6];
  ((U8*)&res)[0]=((U8*)&d)[7];
  return res;
}
I64 BCnt(I64 d)
{//Count set bits in I64.
  initBitTables();
  I64 res=0,i;
  for (i=0;i<8;i++)
    res+=set_bits_table[((U8*)&d)[i]];
  return res;
}
I8 Note2Ona(I64 note,U64 octave)
{//Note to ona. Mid C is ona=51, note=3 and octave=4.
  if (note<3)
    return (octave+1)*12+note;
  else
    return octave*12+note;
}
