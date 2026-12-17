// These operations read the live HolyC caller chain. Prompt and
// script definitions need the compiler path that records those frames.
static int tracksGuestFrames(char *s) {
  return equal(s,"Prof") || equal(s,"UnusedStk") || equal(s,"Caller") ||
         equal(s,"TaskCaller") || equal(s,"CallerRep") || equal(s,"StkRep") ||
         equal(s,"SaveExceptRegs") || equal(s,"except_callers");
}
// DocWrite without a prompt has a direct storage service. Its modal
// variant uses the linked DocWrite and the guest DocForm for file names.
static void reportCalls(void) {
  if (!aotActive && profileRunning) J.trackStack=1;
  for (int i = 0; i + 1 < J.nt; ++i) {
    if (J.t[i].k != TK_NAME)
      continue;
    // Keep the documented Ed(path,22) shortcut to EdLite only for
    // positive line literals. A variable or named DOF_/EDF_ expression
    // is the V5.03 editor flag argument, even for a bare filename.
    // The declaration of Ed in AExts must keep its public symbol.
    // Only a call can be routed to the link editor.
    if (equal(J.t[i].s, "Ed") && J.t[i + 1].k == '(' && i + 2 < J.nt &&
        !(i && J.t[i-1].k == TK_NAME && type(J.t[i-1].s))) {
      char *link = !aotActive && J.t[i + 2].k == TK_STR ? (char *)(U32)J.t[i + 2].v : NULL;
      Bool lineNumber = FALSE;
      for (int j = i + 2, nesting = 0; !aotActive && j < J.nt; ++j) {
        int k = J.t[j].k;
        if (!nesting && (k == ',' || k == ')')) {
          lineNumber = k == ',' && j + 2 < J.nt && J.t[j + 1].k == TK_I64 &&
                       !J.t[j + 1].literalLen && J.t[j + 1].v > 0 &&
                       J.t[j + 2].k == ')';
          break;
        }
        if (k == '(' || k == '[')
          ++nesting;
        else if (k == ')' || k == ']')
          --nesting;
      }
      if (!lineNumber || (link && link[0] && link[1] && link[2] == ':'))
        J.t[i].s = "PortLinkEdit";
    }
    if (!aotActive && tracksGuestFrames(J.t[i].s))
      J.trackStack = 1;
    if (!equal(J.t[i].s, "DocWrite") || J.t[i + 1].k != '(')
      continue;
    int level = 0;
    for (int j = i + 2; j + 1 < J.nt; ++j) {
      int k = J.t[j].k;
      if (k == ';' || (!level && k == ')'))
        break;
      if (k == '(' || k == '[')
        ++level;
      if (k == ')' || k == ']')
        --level;
      if (!level && k == ',') {
        if (J.t[j + 1].k != ')')
          J.t[i].s = "PortPromptWrite";
        break;
      }
    }
  }
}
