// The private CmpJoin hash has fresh CHashClass records, including
// pointer variants. Check its source-visible layout before resolving an
// import against the core. Only value members and base classes require
// recursive comparison. Pointer fields store a word, so compare their
// declared target, size and indirection without following cyclic links.
static int laFieldType(U64 actual,int type,int stars,int layout,int depth);
static int laRecordMembers(U8 *root,const GuestClassMeta *c,int depth) {
  if (depth>=16 || getWorld(root+OFF_meta_cc_neg_offset,8)) return 0;
  // laFieldType has resolved a scalar overlay's underlying type. Now
  // compare the fields, including all members of CAbsCntsI64.
  if (!!getWorld(root+OFF_meta_cc_fwd_class,8)!=!!c->forward) return 0;
  U64 base=getWorld(root+OFF_meta_cc_base_class,8);
  if (c->base<0 ? base!=0 : !laFieldType(base,c->base,0,1,depth+1)) return 0;
  int prev=c->base<0 ? 0 : guestClassData[c->base].size;
  int expected=c->first;
  U32 count=getWorld(root+OFF_meta_cc_member_cnt,4);
  if (count<c->end-c->first || count>c->end-c->first+16) return 0;
  U64 link=getWorld(root+OFF_meta_cc_member_lst_and_root,8);
  for (U32 k=0;k<count;k++) {
    U8 *m=(U8 *)(U32)link;
    char name[48];
    if (link>0xffffffffU || MSize(m)!=sizeof world.member_records[0] ||
        !packedName(name,getWorld(m+OFF_meta_mm_str,8))) return 0;
    link=getWorld(m+OFF_meta_mm_next,8);
    U64 at=getWorld(m+OFF_meta_mm_offset,8), bytes=getWorld(m+OFF_meta_mm_size,8);
    U64 ty=getWorld(m+OFF_meta_mm_member_class,8), fp=getWorld(m+OFF_meta_mm_fun_ptr,8);
    U8 *dim=m+OFF_meta_mm_dim;
    U64 total=getWorld(dim+OFF_meta_dim_total_cnt,8);
    // U0 markers (CDocBin.start and end) have no storage. Their exact
    // zero width, offsets and declarations must still match the catalog.
    if (at>c->size || bytes>c->size-at || !total) return 0;
    if (expected>=c->end) return 0;
    const GuestMemberMeta *f=guestMemberData+expected;
    // V5.03 MemberAdd permits duplicate padding. The catalog indexes
    // the first "pad". Extra byte padding must fill the exact gap.
    if (at==prev && at+bytes==f->offset && equal(name,"pad") &&
        ty==guestClassLookup("U8") && !fp && total==bytes) {
      prev=f->offset;
      continue;
    }
    if (!equal(name,f->name) || at!=f->offset || bytes!=f->size || total!=f->count) return 0;
    for (int j=f->dim1;j-- > f->dim0;) {
      U64 next=getWorld(dim+OFF_meta_dim_next,8);
      dim=(U8 *)(U32)next;
      if (next>0xffffffffU || MSize(dim)!=GUEST_DIM_SIZE ||
          getWorld(dim+OFF_meta_dim_cnt,8)!=guestDimData[j].cnt ||
          getWorld(dim+OFF_meta_dim_total_cnt,8)!=guestDimData[j].total) return 0;
    }
    if (getWorld(dim+OFF_meta_dim_next,8)) return 0;
    if (!!fp!=(f->callbackStars>=0)) return 0;
    if (fp) {
      // A callback stored in a record is an opaque word. This does
      // not authorize calling it or substituting a callback argument.
      if (fp>0xffffffffU || fp<LA_FUN_SIZE || bytes!=8 || f->stars!=1 ||
          MSize((U8 *)(U32)fp-LA_FUN_SIZE)!=LA_FUN_SIZE*(PTR_STARS_NUM+1) ||
          !laFieldType(getWorld((U8 *)(U32)fp-LA_FUN_SIZE+LA_FUN_return_class,8),
                       f->callbackResult,f->callbackStars,0,depth+1)) return 0;
    } else if (!laFieldType(ty,f->type,f->stars,!f->stars,depth+1)) return 0;
    expected++;
    prev=at+bytes;
  }
  return !link && expected==c->end;
}
static int laFieldType(U64 actual,int type,int stars,int layout,int depth) {
  U32 wanted=(U32)guestClassAt(type,stars);
  if (actual==wanted) return 1;
  U32 offset=stars*sizeof world.cmp_types[0][0];
  if (type<0 || actual>0xffffffffU || actual<offset) return 0;
  const GuestClassMeta *c=guestClassData+type;
  U8 *root=(U8 *)(U32)(actual-offset);
  if (c->forward) {
    if (packedScalarForward((U32)root)==wanted-offset) return 1;
    // "I64 class CAbsCntsI64" refers to the project's I64 union,
    // which in turn forwards to the compiler's I64i storage. Verify
    // both links and the complete overlay rather than its size alone.
    if (MSize(root)!=sizeof world.class_records[0]) return 0;
    U64 via=getWorld(root+OFF_meta_cc_fwd_class,8);
    if (!via || via>0xffffffffU) return 0;
    U32 target=packedScalarForward((U32)via);
    if (!target || getWorld((U8 *)target+OFF_meta_cc_fwd_class,8)!=
        getWorld(guestClassAt(type,0)+OFF_meta_cc_fwd_class,8)) return 0;
    layout=1;
  }
  char name[48];
  if (MSize(root)!=sizeof world.class_records[0] ||
      !(getWorld(root+OFF_meta_cc_type,4)&HTT_CLASS) ||
      root[offset+OFF_meta_cc_ptr_stars_cnt]!=stars ||
      getWorld(root+OFF_meta_cc_size,8)!=c->size ||
      !packedName(name,getWorld(root+OFF_meta_cc_str,8)) ||
      !equal(name,c->name)) return 0;
  return !layout || laRecordMembers(root,c,depth);
}
