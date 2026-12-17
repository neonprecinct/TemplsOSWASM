// Immutable listing metadata emitted by the linker, outside guest memory.
// Each index points to a packed stream of the exact relocated instructions
// following the Wasm local declarations. Only one procedure is unpacked at a
// time. Neither this cache nor a cursor is an invocable code address.
static const U8 *aotListing(U32 idx,U32 *length) {
  static U8 body[1<<20];
  static U32 last=~0U;
  if (idx>=ITEMS(nativeDecls) || !tableSlot(idx))return NULL;
  U32 n=getWorld(nativeData+MODULE_LENGTH+4*(idx+1),4);
  if (n<=3 || n-3>sizeof body)return NULL;
  n-=3; // one i64 locals vector, as verified by link.cjs
  *length=n;
  if (last==idx)return body;
  U32 pos=getWorld(listingData+idx*4,4);
  if (pos<4*ITEMS(nativeDecls) || pos>sizeof listingData-4)return NULL;
  U32 size=getWorld(listingData+pos,4);
  pos+=4;
  if (size>sizeof listingData-pos)return NULL;
  last=~0U;
  U32 end=pos+size,k=0;
  while(pos<end) {
    U32 tag=listingData[pos++];
    if (tag<128) {
      U32 run=tag+1;
      if (run>end-pos || run>n-k)return NULL;
      memcpy(body+k,listingData+pos,run);
      pos+=run;k+=run;
    } else {
      U32 run=(tag&127)+4;
      if (run>n-k || end-pos<2)return NULL;
      U32 distance=listingData[pos]+256*listingData[pos+1];
      pos+=2;
      if (!distance || distance>k)return NULL;
      while(run--){body[k]=body[k-distance];k++;}
    }
  }
  if (k!=n)return NULL;
  last=idx;
  return body;
}
// A few functions use a fast service at the prompt and also have a
// linked HolyC definition. Map an unambiguous builtin to that definition.
static int listingBuiltin(U32 id) {
  const char *name=NULL;
  for(int i=0;built[i].name;i++)if(id==built[i].id) {
    if(name)return -1;
    name=built[i].name;
  }
  if(!name)return -1;
  for(int i=0;i<ITEMS(nativeDecls);i++)
    if(nativeDecls[i].core && tableSlot(i) && equal(name,nativeDecls[i].name))return i;
  return -1;
}
