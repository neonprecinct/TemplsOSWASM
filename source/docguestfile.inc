static void dgLoadText(GDoc *doc,U8 *src2,I64 size){
  if (src2) {
    if(StrLen((char*)src2)>size)return; GDocPutS(doc,(char*)src2); //Too big $LK,"DocPrint",A="MN:DocPrint"$() is wasteful.
}
}
// Detached readers inspect serialized bytes. Only live loads may apply
// editing operations such as DOCT_CLEAR and DOCT_CURSOR.
static void GDocLoad(GDoc *doc, U8 *src, I64 size) {
  dgLoadText(doc, src, size);
  GDocTop(doc);
}
static void dgLoadLive(GDoc *doc, U8 *src, I64 size, Bool binary) {
  if (!dgTask(doc->win_task) ||
      ((doc->locked_flags & (1LL << DOClf_LOCKED)) && doc->owning_task != (U32)guestTask()))
    return;
  if (binary) {
    if (!dgLoadBinary(doc, src, size))
      return;
  } else
    dgLoadText(doc, src, size);
  if (!memoryFault)
    isoRoutine("DocTop", (U32)doc, 0, 0, 0, 0, 0);
}
static GDoc *GDocRead(char *name,I64 flags,Bool live){
  GDoc *doc=GDocNew(NULL,0);if(!doc)return NULL;
  U8 *src;char name2[512];
  I64 size=0;
  
  if (!name) name="~/Tmp.DD.Z";
  doc->flags|=flags;
  if(!fileNameAbs(name,name2)||StrLen(name2)>=256){GDocDel(doc);return NULL;}
  StrCpy((char*)doc->filename.name,name2);

 if((src=fileIO(name2,NULL))){
    size=readSize;
    if(StrLen((char*)src)!=size){
      if(!dgLoadBinary(doc,src,size)){GDocDel(doc);return NULL;}
    }else if(size>=sizeof(ddBuffer)){
      if(!dgReadPlain(doc,src,size)){GDocDel(doc);return NULL;}
    }else {
      dgLoadText(doc,src,size);
      for(GDocEntry *e=GE(doc->head.next);e!=GE(doc);e=GE(e->next))
        if(e->de_flags&DOCEF_HAS_BIN){GDocDel(doc);return NULL;}
    }
    if (live && !memoryFault) {
      // Plain, cursor-free search indexes and large batched text contain
      // no executable markup. Keep these bulk scans linear in source bytes.
      if (size >= sizeof(ddBuffer) ||
          ((flags & DOCF_NO_CURSOR) && (flags & (DOCF_PLAIN_TEXT | DOCF_PLAIN_TEXT_TABS))))
        GDocTop(doc);
      else
        isoRoutine("DocTop", (U32)doc, 0, 0, 0, 0, 0);
    }
    if(memoryFault){GDocDel(doc);return NULL;}
 }
 return doc;
}
static Bool GDocWrite(GDoc *doc,Bool prompt){
  I64 size;
  U8 *buf;
if(prompt||doc->filename.name[255]||!doc->filename.name[0])return FALSE;
 buf=GuestDocSave((U32)doc,&size);if(!buf)return FALSE;
 Bool ok=accessSized((char*)doc->filename.name,(char*)buf,0,size)!=NULL;
 Free(buf); return ok;
}
