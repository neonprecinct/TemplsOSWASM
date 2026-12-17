// DocRun.HC uses In for a normal left macro and PopUp for +PU.
// Split the explicit ;; flush at statement boundaries so a Cd takes
// effect before a later #include is compiled. Preserve quoted data.
static int launchMenuAction(char *source, Bool popup) {
  if (!source || !*source || StrLen(source)>500 || jitDepth || memoryFault ||
      Fs<tasks+2 || Fs>=tasks+2+MAX_USERS) return 0;
  char line[512], *parts[16], *p=line;
  int count=0;
  StrCpy(line,source);
  for (;;) {
    while(*p==' ' || *p=='\r' || *p=='\n' || *p=='\t')p++;
    if(!*p)break;
    if(count==ITEMS(parts))return 0;
    parts[count++]=p;
    int quote=0;
    while(*p){
      char ch=*p++;
      if(quote) {
        if(ch=='\\' && *p)p++;
        else if(ch==quote)quote=0;
      } else if(ch=='"' || ch==39)quote=ch;
      else if(ch==';' && *p==';'){*p++=0;break;}
    }
    if(quote)return 0;
  }
  if(!count || sent-received+count+popup+1>ITEMS(pending))return 0;
  CTask *target=popup ? newTerminal() : Fs;
  if(!target)return 0;
  for(int j=0;j<count;j++)submitProgram(target,parts[j],0);
  if(popup)submitProgram(target,"Exit;",0);
  return 1;
}
// Retain the caller's document while the keyboard belongs to the
// invoked application. A reused terminal cannot inherit a prior menu.
static I64 menuRun(I64 owner,I64 entry) {
  static struct { U32 doc; U64 serial; } held[MAX_USERS];
  if(!Fs || Fs<tasks+2 || Fs>=tasks+2+MAX_USERS || jitDepth)return 0;
  int slot=Fs-tasks-2;
  if(held[slot].serial!=Fs->task_num)held[slot].doc=0;
  if(!owner && !entry) {
    U32 addr=held[slot].doc;
    held[slot].doc=0;
    GDoc *doc=addr ? dgCheck(addr,0) : NULL;
    return doc && dgOwner(doc)==Fs ? addr : 0;
  }
  GDoc *doc=dgCheck(owner,entry);
  if(!doc || !entry || owner==entry || dgOwner(doc)!=Fs)return 0;
  GDocEntry *e=(GDocEntry *)(U32)entry;
  // An editor owns this document until its own DocEd returns. Submit
  // the same popup command as a menu, without retaining or freeing the
  // parent here. The job queue copies the source before the next edit.
  if(getWorld(world.macro_editor_doc,8)==(U32)doc) {
    Bool popup=!!(e->de_flags&DOCEF_POPUP);
    if(doc->cur_entry!=(U32)e || doc->flags&(DOCF_FORM|DOCF_IN_DOLLAR) ||
       (e->type_u8!=DOCT_MACRO && e->type_u8!=DOCT_SPRITE && e->type_u8!=DOCT_BTTN) ||
       (!popup && !editorMenu(doc)))return 0;
    if(doc->cmd_U8==32 && (e->de_flags&DOCEF_LEFT_MACRO))
      return launchMenuAction(literal(e->left_macro),popup);
    if(doc->cmd_U8==10 && (e->de_flags&DOCEF_RIGHT_MACRO))
      return launchMenuAction(literal(e->right_macro),popup);
    return 0;
  }
  if(held[slot].doc)return 0;
  if(e->type_u8!=DOCT_MACRO || !(e->de_flags&DOCEF_LEFT_MACRO) ||
     !launchMenuAction(literal(e->left_macro),!!(e->de_flags&DOCEF_POPUP)))return 0;
  held[slot].doc=(U32)doc;
  held[slot].serial=Fs->task_num;
  return 1;
}
