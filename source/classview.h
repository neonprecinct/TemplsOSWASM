// Packed lexer metadata, shared between compiler controls. Publish guest
// addresses only, with one CHashClass per pointer level as in PrsClassNew.
static U8 *guestClassAt(int type, int stars) {
  if (type < 0)
    return world.cmp_types[-1 - type][stars];
  return world.class_records[type][stars];
}
static int guestCompilerPass;
static int internalByName(char *name) {
  int lo=0, hi=ITEMS(guestInternalData);
  while (lo<hi) {
    int i=(lo+hi)/2;
    int cmp=StrCmp((U8 *)name,(U8 *)guestInternalData[i].name);
    if (!cmp) return guestInternalData[i].project && !guestCompilerPass ? -1 : i;
    if (cmp>0) lo=i+1;
    else hi=i;
  }
  return -1;
}
static int internalByRecord(U64 record) {
  U64 off=record-(U32)world.internal_funs;
  int stride=sizeof world.internal_funs[0];
  return off < sizeof world.internal_funs && !(off%stride) ? (int)(off/stride) : -1;
}
static void initInternalFunctions(void) {
  putWorld(world.argv_dim+OFF_meta_dim_cnt,127,8);
  putWorld(world.argv_dim+OFF_meta_dim_total_cnt,1,8);
  for (int i=0; i<ITEMS(guestInternalData); i++) {
    const GuestInternalMeta *fn=guestInternalData+i;
    U8 *entry=world.internal_funs[i], *tail=entry+OFF_meta_fun_member_lst_and_root;
    StrCpy((char *)world.InternalNames[i],(char *)fn->name);
    putWorld(entry+OFF_meta_fun_str,(U32)world.InternalNames[i],8);
    putWorld(entry+OFF_meta_fun_type,GUEST_INTRINSIC_TYPE,4);
    int members=fn->argc,flags=fn->op<0 ? GUEST_EXTERN_FLAG : GUEST_INTRINSIC_FLAG;
    if (fn->op==-2) { flags|=GUEST_VARARGS_FLAG; members+=2; }
    putWorld(entry+OFF_meta_fun_flags,flags,2);
    putWorld(entry+OFF_meta_fun_arg_cnt,fn->argc,4);
    putWorld(entry+OFF_meta_fun_member_cnt,members,4);
    putWorld(entry+OFF_meta_fun_return_class,(U32)guestClassAt(fn->result,fn->stars),8);
    if (fn->op>=0) putWorld(entry+OFF_meta_fun_exe_addr,fn->op,8);
    for (int j=0; j<members; j++) {
      int n=fn->first+j;
      const GuestArgumentMeta *a=guestArgumentData+n;
      U8 *m=world.internal_args[n];
      StrCpy((char *)world.ArgumentNames[n],(char *)a->name);
      putWorld(tail,(U32)m,8);
      putWorld(m+OFF_meta_mm_str,(U32)world.ArgumentNames[n],8);
      putWorld(m+OFF_meta_mm_member_class,(U32)guestClassAt(a->type,a->stars),8);
      putWorld(m+OFF_meta_mm_offset,16+j*8,8);
      putWorld(m+OFF_meta_mm_size,8,8);
      putWorld(m+OFF_meta_mm_dim+OFF_meta_dim_total_cnt,1,8);
      const NativeDecl *project=fn->project>0 ? nativeDecls+fn->project-1 : NULL;
      if (j>=fn->argc) {
        putWorld(m+OFF_meta_mm_flags,GUEST_ARGV_FLAG,2);
        if (j>fn->argc) {
          putWorld(m+OFF_meta_mm_dim+OFF_meta_dim_total_cnt,127,8);
          putWorld(m+OFF_meta_mm_dim+OFF_meta_dim_next,(U32)world.argv_dim,8);
        }
      } else if (project && j<project->params && (project->defaults & (1<<j)) && !(project->textMask&(1<<j))) {
        putWorld(m+OFF_meta_mm_flags,GUEST_DEFAULT_FLAG,2);
        putWorld(m+OFF_meta_mm_dft_val,project->value[j],8);
      } else if (a->optional) {
        putWorld(m+OFF_meta_mm_flags,GUEST_DEFAULT_FLAG,2);
        putWorld(m+OFF_meta_mm_dft_val,a->value,8);
      }
      tail=m+OFF_meta_mm_next;
    }
    putWorld(entry+OFF_meta_fun_last_in_member_lst,(U32)tail,8);
  }
}
static void initGuestClasses(void) {
  initInternalFunctions();
  for (int i = 0; i < ITEMS(guestKeywordData); i++) {
    U8 *p = world.keyword_records[i], *tag = world.KeywordNames[i];
    const GuestKeywordMeta *k = &guestKeywordData[i];
    memcpy(tag, k->name, StrLen((char *)k->name) + 1);
    putWorld(p + OFF_meta_kw_type, GUEST_KEYWORD_TYPE, 4);
    putWorld(p + OFF_meta_kw_str, (U32)tag, 8);
    putWorld(p + OFF_meta_kw_user_data0, k->number, 8);
  }
  for (int i = 0; i < ITEMS(guestClassData); i++) {
    const GuestClassMeta *c = &guestClassData[i];
    U8 *base = guestClassAt(i, 0);
    for (int j = 0; j <= PTR_STARS_NUM; j++) {
      U8 *p = guestClassAt(i, j);
      putWorld(p + OFF_meta_cc_type, GUEST_CLASS_TYPE, 4);
      putWorld(p + OFF_meta_cc_size, j ? 8 : c->size, 8);
      p[OFF_meta_cc_ptr_stars_cnt] = j;
      p[OFF_meta_cc_raw_type] = j ? RT_I64 : c->raw;
    }
    U8 *name = world.ClassNames[i];
    memcpy(name, c->name, StrLen((char *)c->name) + 1);
    putWorld(base + OFF_meta_cc_str, (U32)name, 8);
    if (c->forward)
      putWorld(base + OFF_meta_cc_fwd_class,
               getWorld(world.cmp[0] + OFF_cmp_internal_types + c->raw * 8, 8), 8);
    if (c->base >= 0)
      putWorld(base + OFF_meta_cc_base_class, (U32)guestClassAt(c->base, 0), 8);
    putWorld(base + OFF_meta_cc_member_cnt, c->end - c->first, 4);
    U8 *tail = base + OFF_meta_cc_member_lst_and_root;
    for (int j = c->first; j < c->end; j++) {
      const GuestMemberMeta *m = &guestMemberData[j];
      U8 *e = world.member_records[j], *tag = world.MemberNames[j];
      putWorld(tail, (U32)e, 8);
      tail = e + OFF_meta_mm_next;
      memcpy(tag, m->name, StrLen((char *)m->name) + 1);
      putWorld(e + OFF_meta_mm_str, (U32)tag, 8);
      putWorld(e + OFF_meta_mm_member_class, (U32)guestClassAt(m->type, m->stars), 8);
      putWorld(e + OFF_meta_mm_offset, m->offset, 8);
      putWorld(e + OFF_meta_mm_size, m->size, 8);
      if (m->left >= 0)
        putWorld(e + OFF_meta_mm_left, (U32)world.member_records[m->left], 8);
      if (m->right >= 0)
        putWorld(e + OFF_meta_mm_right, (U32)world.member_records[m->right], 8);
      U8 *dim = e + OFF_meta_mm_dim;
      putWorld(dim + OFF_meta_dim_total_cnt, m->count, 8);
      for (int k = m->dim1; k-- > m->dim0;) {
        U8 *extent = world.member_dims[k];
        putWorld(dim + OFF_meta_dim_next, (U32)extent, 8);
        putWorld(extent + OFF_meta_dim_cnt, guestDimData[k].cnt, 8);
        putWorld(extent + OFF_meta_dim_total_cnt, guestDimData[k].total, 8);
        dim = extent;
      }
    }
    putWorld(base + OFF_meta_cc_last_in_member_lst, (U32)tail, 8);
  }
}
static U32 guestClassLookup(char *name) {
  int lo = 0, hi = ITEMS(guestClassData);
  while (lo < hi) {
    int i = (lo + hi) >> 1;
    int cmp = StrCmp((U8 *)name, (U8 *)guestClassData[i].name);
    if (!cmp)
      return (U32)guestClassAt(i, 0);
    if (cmp > 0)
      lo = i + 1;
    else
      hi = i;
  }
  for (int i = 0; i < INTERNAL_TYPES_NUM; i++)
    if (equal(name, (char *)internal_types_table[i].name))
      return (U32)world.cmp_types[i][0];
  return 0;
}
static U32 guestIdentLookup(char *name) {
  int lo = 0, hi = ITEMS(guestKeywordData);
  while (lo < hi) {
    int i = (lo + hi) >> 1;
    int cmp = StrCmp((U8 *)name, (U8 *)guestKeywordData[i].name);
    if (!cmp)
      return (U32)world.keyword_records[i];
    if (cmp > 0)
      lo = i + 1;
    else
      hi = i;
  }
  int id=internalByName(name);
  return id>=0 ? (U32)world.internal_funs[id] : guestClassLookup(name);
}
