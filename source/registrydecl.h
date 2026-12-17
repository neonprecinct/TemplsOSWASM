// RegDft registers HolyC source. RegExe then executes the stored branch,
// which may contain updated values. The outer include needs the names and
// types for later procedures before its first instruction can run. Read
// only the literal default's scalar declarations, never execute it here.
// Actual initializers run in ExeDoc via the nested compiler at RegExe.
static void registryDeclarations(void) {
  Token *exec = J.t + J.i;
  if (J.i + 3 >= J.nt || exec[1].k != '(' || exec[2].k != TK_STR ||
      exec[3].k != ')')
    return;
  for (int i = J.i - 6; i >= 0; i--) {
    Token *def = J.t + i;
    if (def->k != TK_NAME || !equal(def->s, "RegDft") || def[1].k != '(' ||
        def[2].k != TK_STR || def[3].k != ',' || def[4].k != TK_STR ||
        !equal((char *)(U32)def[2].v, (char *)(U32)exec[2].v))
      continue;
    CCmpCtrl cc;
    U8 buf[512];
    CmpCtrlNew(&cc, (char *)(U32)def[4].v, 0);
    cc.str_buf = buf;
    cc.str_cap = sizeof buf;
    while (Lex(&cc) == LX_TK_IDENT) {
      int ty = type(cc.ident);
      if (!(ty == 2 || ty == REAL_T || (ty >= UINT8 && ty <= UINT8 + 7)))
        break;
      // A comma at declaration depth begins another scalar of this
      // type. Commas within an initializer call belong to its arguments.
      int k = ',';
      while (k == ',') {
        if (Lex(&cc) != LX_TK_IDENT) { k = 0; break; }
        char name[48];
        StrCpy(name, cc.ident);
        k = Lex(&cc);
        if (k == '=') {
          int depth = 0;
          while ((k = Lex(&cc)) > 0 && k != ';') {
            if (!depth && k == ',') break;
            if (k == '(' || k == '[' || k == '{') depth++;
            if (k == ')' || k == ']' || k == '}') depth--;
          }
          if (depth) { k = 0; break; }
        }
        if (k != ',' && k != ';') break;
        if (!lookup(env->vars, env->count, name))
          symbol(name, ty);
      }
      if (k != ';') break;
    }
    CmpCtrlDel(&cc);
    return;
  }
}
