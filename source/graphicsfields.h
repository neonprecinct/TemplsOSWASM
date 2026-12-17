// Compile CDC accesses to typed operations on live device-context handles.
// A pointer reference never exposes the native representation of a CDC.
enum {
  GX_COLOR,
  GX_THICK,
  GX_MINX,
  GX_MAXX,
  GX_MINY,
  GX_MAXY,
  GX_WIDTH,
  GX_HEIGHT,
  GX_STRIDE,
  GX_BRUSH,
  GX_FLAGS,
  GX_X,
  GX_Y,
  GX_Z,
  GX_R,
  GX_NORM,
  GX_DEPTH,
  GX_X0,
  GX_Y0,
  GX_DBZ,
  GX_CDT,
  GX_BACKGROUND,
  GX_HITS,
  GX_PROBABILITY,
  GX_LIGHTING,
  GX_BODY, GX_WIN_TASK, GX_CUR_X, GX_CUR_Y, GX_CUR_Z, GX_NEAREST, GX_TRANSFORM, GX_COLOR2, GX_MEM_TASK,
  GX_LS_X, GX_LS_Y, GX_LS_Z,
  GX_SX, GX_SY, GX_SZ, GX_SNX, GX_SNY, GX_SNZ, GX_LS_PTR
};
enum { GX_FIELD_GET = 681, GX_FIELD_SET, GX_OFFSETS, GX_LINE3, GX_WIN_Z };
static void graphicsField(int id, int addr, int pre) {
  J.i++;
  const char *fields[] = {
      "color",  "thick",          "min_x",     "max_x", "min_y", "max_y", "width",
      "height", "width_internal", "brush",     "flags", "x",     "y",     "z",
      "r",      "r_norm",         "depth_buf", "x0", "y0", "db_z", "cdt",
      "bkcolor", "collision_cnt", "dither_probability_u16", "lighting", "body", "win_task",
      "cur_x", "cur_y", "cur_z", "nearest_dist", "transform", "color2", "mem_task", NULL};
  int field = 0;
  while (fields[field] && !nameis((char *)fields[field]))
    field++;
  if (!fields[field] && nameis("ls")) {
    if (addr && !pre && K != '.') {
      integer(GX_FIELD_GET);
      if (id < 0) integer(-1-id);
      else loadvar(id);
      integer(GX_LS_PTR);
      service(2);
      J.kind = VEC3I_T + PTR;
      return;
    }
    need('.');
    if (nameis("x")) field = GX_LS_X;
    else if (nameis("y")) field = GX_LS_Y;
    else if (nameis("z")) field = GX_LS_Z;
    else { bad(); return; }
  } else if (!fields[field] && nameis("sym")) {
    need('.');
    if (nameis("sx")) field = GX_SX;
    else if (nameis("sy")) field = GX_SY;
    else if (nameis("sz")) field = GX_SZ;
    else if (nameis("snx")) field = GX_SNX;
    else if (nameis("sny")) field = GX_SNY;
    else if (nameis("snz")) field = GX_SNZ;
    else { bad(); return; }
  } else if (!fields[field]) {
    bad();
    return;
  }
  // CColorROPU32 overlays a pair of CColorROPU16 values. Each
  // channel is also addressable as separate color and rop bytes.
  if ((field == GX_COLOR || field == GX_BACKGROUND || field == GX_COLOR2) && accept('.')) {
    int shift;
    if (nameis("c0")) shift = 0;
    else if (nameis("c1")) shift = 16;
    else { bad(); return; }
    int bits = 16;
    if (accept('.')) {
      bits = 8;
      if (nameis("rop")) shift += 8;
      else if (!nameis("color")) { bad(); return; }
    }
    field |= (shift << 8) | (bits << 16);
  }
  // Preserve the old counter for postfix updates. The graphics service
  // remains the owner of the CDC, including for aliases of the screen.
  if (field == GX_HITS && !addr && (pre || K == TK_INC || K == TK_DEC)) {
    int step = pre ? pre : K == TK_INC ? 1 : -1;
    if (!pre) J.i++;
    integer(GX_FIELD_SET);
    if (id < 0) integer(-1-id);
    else loadvar(id);
    integer(field);
    integer(GX_FIELD_GET);
    if (id < 0) integer(-1-id);
    else loadvar(id);
    integer(field);
    service(2);
    if (!pre) {emit(34);emit(126);} // local.tee
    integer(step);
    emit(124);
    service(3);
    if (!pre) {drop(); local(126);}
    J.kind=2;
    return;
  }
  if (addr || pre) {
    bad();
    return;
  }
  int op = K;
  int store = accept('=') || accept(TK_BITOR) || accept(TK_BITAND) || accept(TK_BITXOR) ||
              accept(TK_PLUS) || accept(TK_MINUS) || accept(TK_TIMES) || accept(TK_DIVIDE);

  integer(store ? GX_FIELD_SET : GX_FIELD_GET);
  if (id < 0)
    integer(-1-id);
  else
    loadvar(id);
  integer(field);
  if (store) {
    if (op != '=') {
      integer(GX_FIELD_GET);
      if (id < 0)
        integer(-1-id);
      else
        loadvar(id);
      integer(field);
      service(2);
    }
    expression(255);
    if (op != '=')
      typedBin(updateOp(op), 2, J.kind);
    coerce(2);
  }
  service(store ? 3 : 2);
  // KernelA.HH declares two U0 function pointers on a CDC. Keep their
  // signatures when loading through a handle, including (*dc->fn)(...).
  if (!store && (field == GX_TRANSFORM || field == GX_LIGHTING)) {
    J.kind = CB_TYPE | CB_VOID | (field == GX_TRANSFORM ? 4 : 5);
    if (K == '(') callbackInvoke(J.kind);
  } else
    J.kind = 2;
}
enum { GX_CIRCLE3 = 1415, GX_ELLIPSE3, GX_REGPOLY3, GX_ARROW3, GX_SYMMETRY3 };
static void gxOptional(int type, I64 fallback) {
  if (accept(',') && K != ',' && K != ')')
    exprAs(type);
  else
    integer(fallback);
}
static void gxPair() {
  integer(0xffffffffLL);
  emit(131);
  need(',');
  exprAs(2);
  integer(32);
  emit(134);
  emit(132);
}
static void gxShort(int bits) {
  integer(65535);
  emit(131);
  if (bits) {
    integer(bits);
    emit(134);
    emit(132);
  }
}
// Pack the four small shape parameters while preserving evaluation order.
// The three angle operands retain all 64 bits of their F64 representation.
static void gxArcArguments(int op) {
  integer(op);
  need('(');
  if (K == ',')
    integer(0);
  else
    exprAs(2);
  gxPair(); // device, x
  need(',');
  exprAs(2);
  if (op == CIRCLE) {
    integer(0xffffffffLL);
    emit(131);
  } else
    gxPair(); // y, z
  need(',');
  exprAs(2);
  gxShort(0);
  if (op != GX_CIRCLE3 && op != CIRCLE) {
    need(',');
    exprAs(2);
    gxShort(16);
    if (op == GX_REGPOLY3) {
      need(',');
      exprAs(2);
      gxShort(32);
    }
    gxOptional(REAL_T, 0);
  } else
    integer(0);
  gxOptional(2, 1);
  // All nested argument expressions have finished before taking temporaries.
  setlocal(126);
  setlocal(125);
  local(126);
  gxShort(48);
  local(125);
  gxOptional(REAL_T, 0);
  gxOptional(REAL_T, realBits(2.0 * REAL_PI));
  need(')');
  service(6);
  J.kind = 2;
}
static int graphicsOperand(char *id) {
  if (equal(id, "TRANSPARENT") || equal(id, "COLOR_MONO")) {
    integer(255);
    return 1;
  }
  if (equal(id, "gr") && !lookup(J.locals,J.local,id) &&
      !(env && lookup(env->vars,env->count,id)) && accept('.')) {
    if (nameis("win_z_buf")) {
      integer(GX_WIN_Z);
      service(0);
      J.kind = PTR + UINT16;
      return 1;
    }
    int secondary = nameis("dc2");
    if (!secondary && !nameis("dc")) {
      bad();
      return 1;
    }
    if (K == TK_ARROW)
      graphicsField(secondary ? -2 : -1, 0, 0);
    else
      integer(secondary);
    return 1;
  }
  if (equal(id, "gr_x_offsets") || equal(id, "gr_y_offsets")) {
    if (lookup(J.locals,J.local,id) || (env && lookup(env->vars,env->count,id))) return 0;
    integer(GX_OFFSETS);
    integer(id[3] == 'y');
    need('[');
    exprAs(2);
    need(']');
    service(2);
    return 1;
  }
  if (equal(id, "DCSave")) {
    if (lookup(J.functions,J.nfunc,id)) return 0;
    integer(1436);
    need('(');
    exprAs(2);
    gxOptional(2, 0);
    gxOptional(2, 1); // DCSF_COMPRESSED
    need(')');
    service(3);
    J.kind = 3;
    return 1;
  }
  if (equal(id, "DCMono") || equal(id, "DCColorChg")) {
    if (lookup(J.functions,J.nfunc,id)) return 0;
    int mono = equal(id, "DCMono");
    integer(mono ? 1437 : 1438);
    need('(');
    exprAs(2);
    if (mono) {
      gxOptional(2, 255); // TRANSPARENT
      gxOptional(2, 0);
    } else {
      need(',');
      exprAs(2);
    }
    gxOptional(2, 255); // COLOR_MONO or TRANSPARENT
    need(')');
    service(mono ? 4 : 3);
    J.kind = mono ? 0 : 2;
    return 1;
  }
  if (equal(id, "gr_palette_std") || equal(id, "gr_palette_gray")) {
    // Mounted GrPalette defines these arrays itself. Keep their identity
    // when subscripted, modified, or passed to its own PaletteSetStd.
    if (lookup(J.locals,J.local,id) || (env && lookup(env->vars,env->count,id))) return 0;
    integer(649);
    integer(equal(id, "gr_palette_gray"));
    service(1);
    return 1;
  }
  // MakeGr supplies its own HolyC bodies operating on packed CDC
  // pointers. The convenience calls below route opaque device handles.
  if (equal(id, "GrCircle")) {
    if (lookup(J.functions,J.nfunc,id)) return 0;
    gxArcArguments(CIRCLE);
    return 1;
  }
  if (equal(id, "GrCircle3") || equal(id, "GrEllipse3") || equal(id, "GrRegPoly3")) {
    if (lookup(J.functions,J.nfunc,id)) return 0;
    gxArcArguments(equal(id, "GrCircle3")    ? GX_CIRCLE3
                   : equal(id, "GrEllipse3") ? GX_ELLIPSE3
                                             : GX_REGPOLY3);
    return 1;
  }
  if (equal(id, "GrLine3") || equal(id, "GrArrow3") || equal(id, "DCSymmetry3Set")) {
    if (lookup(J.functions,J.nfunc,id)) return 0;
    int op = equal(id, "GrLine3")    ? GX_LINE3
             : equal(id, "GrArrow3") ? GX_ARROW3
                                     : GX_SYMMETRY3;
    integer(op);
    need('(');
    if (K == ',')
      integer(0);
    else
      exprAs(2);
    for (int i = 0; i < 3; i++) {
      need(',');
      exprAs(2);
      gxPair();
    }
    if (op == GX_SYMMETRY3) {
      need(',');
      exprAs(2);
      gxPair();
      need(',');
      exprAs(2);
    } else if (op == GX_ARROW3) {
      gxOptional(REAL_T, realBits(2.75));
      gxOptional(2, 1);
      integer(0xffffffffLL);
      emit(131);
      gxOptional(2, 0);
      integer(32);
      emit(134);
      emit(132);
    } else {
      gxOptional(2, 1);
      gxOptional(2, 0);
    }
    need(')');
    service(6);
    J.kind = 2;
    return 1;
  }
  return 0;
}
