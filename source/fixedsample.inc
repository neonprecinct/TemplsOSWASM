static I64 fixedSample(I64 kind,I64 addr,I64 upper,I64 count,I64 bits,I64 scale) {
  if((U64)kind>4 || (U64)addr>0xffffffffU || (addr&3) ||
     (U32)addr-(U32)world.app_data>sizeof world.app_data-65536*sizeof(I32) ||
     (U64)upper>10000000 || count<1 || count>upper || count>250000) return 0;
  static U32 sampleBase;
  if(!sampleBase)for(int j=0;j<ITEMS(guestRecords);j++){
    if(guestRecords[j].count==65536 && equal(guestRecords[j].name,"coordinates") &&
        equal(guestRecords[j].file,"Demo/Lectures/FixedPointAdvanced.HC")){
      sampleBase=(U32)guestRecords[j].address;
      break;
    }
  }
  if(!sampleBase || addr!=sampleBase)return 0;
  const I32 *coordinates=(const I32 *)(U32)addr;
  I64 i,end=upper-count,tmp,sum=bits,d2=scale;
  union {I64 bits;double d;} accumulator={bits},factor={scale};
  double fsum=accumulator.d,d1=factor.d;
  if(kind==0){
    // Count actual iterations even with the optimizer enabled.
    volatile I64 j;
    for(j=upper-1;j>=end;--j){}
    return 0;
  }
  if(kind==1){
    for(i=upper-1;i>=end;--i){
      fsum+=d1*coordinates[i&65535];
    }
    accumulator.d=fsum;
    return accumulator.bits;
  }
  // A guest can call a service with arbitrary 64-bit operands. Enforce
  // the 32-bit fixed-point factor bound before signed multiplication.
  if(kind<4 && (U64)d2>0xffffffffU)return 0;
  if(kind==2){
    for(i=upper-1;i>=end;--i){
      tmp=d2*coordinates[i&65535];
      sum=(U64)sum+(I32)((U64)tmp>>32);
    }
    return sum;
  }
  if(kind==3){
    U64 total=bits;
    for(i=upper;i>end;){
      I64 value=coordinates[(U16)--i];
      total+=(value*d2)>>32;
    }
    return total;
  }
  while(upper>end)accumulator.d+=coordinates[(U16)--upper]*factor.d;
  return accumulator.bits;
}
