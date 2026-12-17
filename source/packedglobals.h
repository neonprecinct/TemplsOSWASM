// Translate packed HolyC classes by their identity in the ISO catalog.
// A name written into an arbitrary guest object cannot change its layout.
static int packedLayout(U64 address, int stride);
static int laFieldType(U64 actual,int type,int stars,int layout,int depth);
static int packedType(U64 address) {
  int stride = sizeof world.cmp_types[0][0];
  if (address >= (U32)world.class_records &&
      address - (U32)world.class_records < sizeof world.class_records) {
    U32 off = address - (U32)world.class_records;
    if (off % stride) return 0;
    int index = off / sizeof world.class_records[0];
    int base = type((char *)guestClassData[index].name);
    int stars = off % sizeof world.class_records[0] / stride;
    return base ? base + PTR * stars : 0;
  }
  if (address >= (U32)world.cmp_types &&
      address - (U32)world.cmp_types < sizeof world.cmp_types) {
    U32 off = address - (U32)world.cmp_types;
    if (off % stride) return 0;
    int index = off / sizeof world.cmp_types[0];
    char name[16];
    StrCpy(name, (char *)internal_types_table[index].name);
    int n = StrLen(name);
    if (n && name[n-1] == 'i') name[n-1] = 0;
    int base = type(name);
    int stars = off % sizeof world.cmp_types[0] / stride;
    return base ? base + PTR * stars : 0;
  }
  return packedLayout(address, stride);
}

static int packedShape(U8 *dim, U64 count, int array, int *elements, ArrayShape *shape) {
  if (array) {
    *elements = count;
    U64 next;
    while ((next = getWorld(dim + OFF_meta_dim_next, 8))) {
      if (shape->rank == ITEMS(shape->dims) || next > 0xffffffffU ||
          MSize((U8 *)(U32)next) < GUEST_DIM_SIZE)
        return 0;
      dim = (U8 *)(U32)next;
      U64 n = getWorld(dim + OFF_meta_dim_cnt, 8);
      U64 rest = getWorld(dim + OFF_meta_dim_total_cnt, 8);
      if (!n || n > count || rest > count || n * rest != count) return 0;
      shape->dims[shape->rank].cnt = n;
      shape->dims[shape->rank++].total_cnt = rest;
      count = rest;
    }
    if (!shape->rank || count != 1) return 0;
  } else if (count != 1) return 0;
  return 1;
}

static int packedName(char *out, U64 token) {
  if (!token || token > 0xffffffffU) return 0;
  char *s = (char *)(U32)token;
  int n = MSize((U8 *)s);
  if (n < 2 || n > 48 || s[n - 1] || StrLen(s) != n - 1) return 0;
  memcpy(out, s, n);
  return 1;
}

// DocForm uses the annotation from PrsVarLst even when a prompt
// definition is loaded again for a later command. Check the live list
// before accepting a pointer into the task's metadata.
static int packedFormat(U8 *member, Field *field) {
  U64 next = getWorld(member + OFF_meta_mm_meta, 8);
  for (int depth = 0; next; depth++) {
    if (depth == 128 || next > 0xffffffffU) return 0;
    U8 *meta = (U8 *)(U32)next;
    if (MSize(meta) != FM_SIZE_CMemberLstMeta) return 0;
    if ((getWorld(meta + FM_CMemberLstMeta_flags, 8) & 1) &&
        equal(literal(getWorld(meta + FM_CMemberLstMeta_str, 8)), "format")) {
      field->format = getWorld(meta + FM_CMemberLstMeta_user_data, 8);
      literal(field->format);
      return !memoryFault;
    }
    next = getWorld(meta + FM_CMemberLstMeta_next, 8);
  }
  return !memoryFault;
}

// A class created by PrsClass occupies one allocation of five packed
// CHashClass headers. Copy only checked layouts into the current JIT's
// ordinary structure table. Reserve each member range before recursing,
// so nested classes and self-pointers have stable field indices.
// PrsType records the primitive storage of KernelA's integer unions in
// fwd_class. Only a matching ISO forward declaration and size can share
// the scalar ABI. A user class with the same spelling is insufficient.
static U32 packedScalarForward(U32 base) {
  U8 *root=(U8 *)base;
  char spelling[48];
  if (MSize(root)!=sizeof world.class_records[0] ||
      !(getWorld(root+OFF_meta_cc_type,4)&HTT_CLASS) ||
      !getWorld(root+OFF_meta_cc_fwd_class,8) ||
      !packedName(spelling,getWorld(root+OFF_meta_cc_str,8))) return 0;
  U32 expected=guestClassLookup(spelling);
  if (expected-(U32)world.class_records>=sizeof world.class_records) return 0;
  U8 *decl=(U8 *)expected;
  if (getWorld(root+OFF_meta_cc_fwd_class,8)!=getWorld(decl+OFF_meta_cc_fwd_class,8) ||
      getWorld(root+OFF_meta_cc_size,8)!=getWorld(decl+OFF_meta_cc_size,8)) return 0;
  return expected;
}
static int packedLayout(U64 address, int stride) {
  if (!address || address > 0xffffffffU ||
      heapRemaining((U8 *)(U32)address) < stride) return 0;
  int stars = ((U8 *)(U32)address)[OFF_meta_cc_ptr_stars_cnt];
  if (stars > PTR_STARS_NUM || address < stars * stride) return 0;
  U32 base = address - stars * stride;
  U32 scalar=packedScalarForward(base);
  if (scalar) return packedType(scalar+stars*stride);
  // Check the complete scalar overlay against KernelA before sharing
  // its value ABI. Retain the catalog type for checked member offsets.
  if (J.objectModule && MSize((U8 *)base)==sizeof world.class_records[0] &&
      getWorld((U8 *)base+OFF_meta_cc_fwd_class,8)) {
    char name[48];
    if (packedName(name,getWorld((U8 *)base+OFF_meta_cc_str,8))) {
      int ty=nativeType(name);
      U32 off=guestClassLookup(name)-(U32)world.class_records;
      if (nativeRecord(ty) && classBase(ty) && off<sizeof world.class_records &&
          !(off%sizeof world.class_records[0]) &&
          laFieldType(base,off/sizeof world.class_records[0],0,1,0))
        return ty+stars*PTR;
    }
  }
  int start=J.ns, fields=J.nf, slot=0;
  while (slot<start && J.structs[slot].packedAddress!=base) slot++;
  if (slot<start) {
    if (stars || J.structs[slot].first>=0) return slot+CLASS_T+stars*PTR;
  } else {
    if (J.ns==ITEMS(J.structs)) return 0;
    J.ns++;
  }
  Structure *rec=&J.structs[slot];
  *rec = (Structure){.first = fields, .packedAddress = base};
  U8 *root = (U8 *)base;
  if (MSize(root) != stride * (PTR_STARS_NUM + 1)) goto fail;
  U64 size = getWorld(root + OFF_meta_cc_size, 8);
  if (!size || size > 0x1000000 ||
      !packedName(rec->name, getWorld(root + OFF_meta_cc_str, 8))) goto fail;
  rec->n = size;
  // A pointer to a compiler record can lead to the entire task graph.
  // Defer copying its members until an instruction addresses a field.
  // Its packed identity, size and index are stable for this object body.
  if (J.objectModule && stars) {
    if (!(getWorld(root+OFF_meta_cc_type,4)&HTT_CLASS)) goto fail;
    rec->first=rec->last=-1;
    return CLASS_T+slot+stars*PTR;
  }
  U32 chain[16];
  int depth = 0;
  for (U64 link = base; link;) {
    if (link > 0xffffffffU || depth >= ITEMS(chain)) goto fail;
    U8 *c = (U8 *)(U32)link;
    if (MSize(c) != stride * (PTR_STARS_NUM + 1) ||
        !(getWorld(c + OFF_meta_cc_type, 4) & HTT_CLASS)) goto fail;
    // KernelA's "U16 class CICType" embeds a view over a previously
    // declared integer union. Keep and validate this record's fields
    // while requiring the same storage width as its scalar declaration.
    U64 fwd=getWorld(c + OFF_meta_cc_fwd_class, 8);
    if (fwd && (!J.objectModule || fwd>0xffffffffU || !packedScalarForward(fwd) ||
        getWorld(c+OFF_meta_cc_size,8)!=getWorld((U8 *)(U32)fwd+OFF_meta_cc_size,8)))
      goto fail;
    U32 n = getWorld(c + OFF_meta_cc_member_cnt, 4);
    if (n > ITEMS(J.fields) - J.nf) goto fail;
    J.nf += n;
    chain[depth++] = link;
    link = getWorld(c + OFF_meta_cc_base_class, 8);
  }
  rec->last = J.nf;
  int pos = fields, verifiedLayout=0;
  for (int i = 0; i < depth; i++) {
    U8 *c = (U8 *)chain[i];
    // Inherited fields belong to a prefix of the derived record. Retain
    // the complete declaring class size for checked member addressing.
    U64 declaringBytes=getWorld(c+OFF_meta_cc_size,8);
    if (declaringBytes>size) goto fail;
    int n = getWorld(c + OFF_meta_cc_member_cnt, 4);
    U64 member = getWorld(c + OFF_meta_cc_member_lst_and_root, 8);
    while (n--) {
      if (!member || member > 0xffffffffU) goto fail;
      U8 *m = (U8 *)(U32)member;
      if (MSize(m)!=sizeof world.member_records[0]) goto fail;
      // A packed class may end in a zero-length array in the same
      // allocation. Require one explicit [0] on the final member.
      if (J.objectModule && !i && !n && !getWorld(m+OFF_meta_mm_fun_ptr,8) &&
          !getWorld(m+OFF_meta_mm_size,8) && getWorld(m+OFF_meta_mm_offset,8)==size) {
        U8 *dim=m+OFF_meta_mm_dim;
        U64 next=getWorld(dim+OFF_meta_dim_next,8);
        if (next && next<=0xffffffffU && !getWorld(dim+OFF_meta_dim_total_cnt,8)) {
          U8 *last=(U8 *)(U32)next;
          if (MSize(last)!=GUEST_DIM_SIZE || getWorld(last+OFF_meta_dim_cnt,8) ||
              getWorld(last+OFF_meta_dim_next,8) || getWorld(last+OFF_meta_dim_total_cnt,8)!=1)
            goto fail;
          Field *tail=&J.fields[pos++];
          *tail=(Field){.declaringBytes=size,.offset=size};
          char fieldName[48];
          if (!packedName(fieldName,getWorld(m+OFF_meta_mm_str,8))) goto fail;
          tail->name=tokenName(fieldName);
          tail->type=packedType(getWorld(m+OFF_meta_mm_member_class,8));
          if (J.err || !tail->type || !width(tail->type) || !packedFormat(m,tail)) goto fail;
          // A positive bound rejects negative indices. MEM_INDEX also
          // checks each element against the live allocation size.
          tail->shape.rank=1;
          tail->shape.dims[0].cnt=0x7fffffff;
          tail->shape.dims[0].total_cnt=1;
          member=getWorld(m+OFF_meta_mm_next,8);
          continue;
        }
      }
      if (getWorld(m+OFF_meta_mm_fun_ptr,8) || !getWorld(m+OFF_meta_mm_size,8)) {
        // CDocEntry callbacks and CDocBin's zero-width start and end
        // markers are not ordinary values. Check every declaration in
        // the ISO layout once and omit these entries from field lookup.
        if (!J.objectModule) goto fail;
        if (!verifiedLayout) {
          U32 d=guestClassLookup(rec->name)-(U32)world.class_records;
          if (d>=sizeof world.class_records || d%sizeof world.class_records[0] ||
              !laFieldType(base,d/sizeof world.class_records[0],0,1,0)) goto fail;
          verifiedLayout=1;
        }
        rec->last--;
        member=getWorld(m+OFF_meta_mm_next,8);
        continue;
      }
      Field *f = &J.fields[pos++];
      char spelling[48];
      *f = (Field){.declaringBytes=declaringBytes};
      U64 off = getWorld(m + OFF_meta_mm_offset, 8);
      U64 bytes = getWorld(m + OFF_meta_mm_size, 8);
      U8 *dim = m + OFF_meta_mm_dim;
      U64 count = getWorld(dim + OFF_meta_dim_total_cnt, 8);
      if (off > declaringBytes || bytes > declaringBytes - off || !count || count > bytes ||
          !packedName(spelling, getWorld(m + OFF_meta_mm_str, 8)) ||
          !packedShape(dim, count, getWorld(dim + OFF_meta_dim_next, 8) != 0,
                       &f->count, &f->shape)) goto fail;
      f->name = tokenName(spelling);
      if (J.err) goto fail;
      f->type = packedType(getWorld(m + OFF_meta_mm_member_class, 8));
      if (!f->type || width(f->type) * count != bytes || !packedFormat(m, f)) goto fail;
      f->offset = off;
      member = getWorld(m + OFF_meta_mm_next, 8);
    }
    if (member) goto fail;
  }
  return CLASS_T + slot + stars * PTR;
fail:
  if (slot<start) rec->first=rec->last=-1;
  J.ns = start;
  J.nf = fields;
  return 0;
}

// Reuse the regular lvalue compiler for globals made by PrsGlblVarLst.
// Validate all 64-bit guest links and extents before narrowing to Wasm32.
// The resulting pointer lives on the operand stack (loadvar's slot 127).
static U32 packedBinding(U8 *record, Sym *value) {
  if (!record || MSize(record) < GUEST_GLOBAL_SIZE) return 0;
  U64 flags = getWorld(record + OFF_meta_gv_flags, 8);
  if (flags & GUEST_GLOBAL_FUN) return 0;
  U64 ptr = getWorld(record + OFF_meta_gv_data_addr, 8);
  U64 bytes = getWorld(record + OFF_meta_gv_size, 8);
  if (!ptr || ptr > 0xffffffffU || !bytes || bytes > MSize((U8 *)(U32)ptr))
    return 0;
  int ty = packedType(getWorld(record + OFF_meta_gv_var_class, 8));
  if (!ty || !width(ty)) return 0;
  U8 *dim = record + OFF_meta_gv_dim;
  U64 count = getWorld(dim + OFF_meta_dim_total_cnt, 8);
  if (!count || count > bytes || bytes != count * width(ty))
    return 0;
  *value = (Sym){.type = ty, .id = 127, .boxed = 1};
  if (!packedShape(dim, count, flags & GUEST_GLOBAL_ARRAY, &value->count, &value->shape))
    return 0;
  return ptr;
}

static U32 packedGlobal(char *name, Sym *value) {
  if (aotActive || !Fs) return 0;
  GTable *table = (GTable *)guestHashTable();
  U8 *record = (U8 *)guestHashLookup((U8 *)name, table, HTT_GLBL_VAR, 1, FALSE, NULL);
  return packedBinding(record,value);
}
