case 1150:{GDoc *doc=dgAppendTarget(a);if(!doc)return 0;return (U32)GDocPrint(doc,(U8*)literal(b),4,args+1);}
case 1151:{GDoc *doc=dgAppendTarget(a);if(!doc)return 0;GDocPrintAtomic(doc,(U8*)literal(b),4,args+1);return 0;}
case 1152:{return (U32)GDocNew(a?literal(a):NULL,b);}
case 1153:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;dgForget(doc);GDocDel(doc);return 0;}
case 1154:{GDoc *doc=dgAppendTarget(a);if(!doc)return 0;return (U32)GDocPutS(doc,literal(b));}
case 1155:{return (U32)(a?GDocPut(a):dgAppendTarget(0));}
case 1156:{return (U32)GDocDisplay(a);}
case 1157:{return (U32)GDocBorder(a);}
case 1158:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return GDocSize(doc);}
case 1159:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return GDocEntrySize(dgEntry(b));}
case 1160:{GDoc *doc=a?dgCheck(a,0):GDocPut(0);if(!doc)return 0;if(dgSyncLayout(doc))return isoRoutine("DocTop",a,0,0,0,0,0);GDocTop(doc);return 0;}
case 1161:{GDoc *doc=a?dgCheck(a,0):GDocPut(0);if(!doc)return 0;if(dgSyncLayout(doc))return isoRoutine("DocBottom",a,0,0,0,0,0);if(dgOutput(doc))Fs->page=0;GDocBottom(doc);return 0;}
case 1162:{GDoc *doc=a?dgCheck(a,0):GDocPut(0);if(!doc)return 0;if(dgOutput(doc))clearDocOutput(doc);GDocBottom(doc);GDocDelToEntry(doc,NULL,b);return 0;}
case 1163:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;GDocRst(doc,TRUE);return 0;}
case 1164:{GDoc *doc=dgCheck(a,b);if(!doc||!b)return 0;I64 column=0;GDocEntry *end=NULL;U8 *res=GDocScanLine(doc,(GDocEntry*)(U32)b,&column,&end);if(c)memoryAccess(MEM_UPDATE,c,8,column,'=',0);if(d)memoryAccess(MEM_UPDATE,d,8,(U32)end,'=',0);return (U32)res;}
case 1165:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;GDocDump(doc);return 0;}
case 1166:{I64 size=0;U8 *s=GuestDocSave(a,&size);if(b)memoryAccess(MEM_UPDATE,b,8,size,'=',0);return (U32)s;}
case 1167:{return (U32)GDocRead(a?literal(a):NULL,b,TRUE);}
case 1168:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return GDocWrite(doc,b);}
case 1169:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;U8 *src=checked(b,c,0);if(!src)return 0;I64 n=StrLen(literal(b));if(memoryFault||n>c)return 0;dgLoadLive(doc,src,c,n<c);return 0;}
case 1170:{GDoc *doc=dgCheckQueue(a,b,0);if(!doc||!b)return 0;if(a!=b)GDocEntryDel(doc,(GDocEntry*)(U32)b);return 0;}
case 1171:{GDoc *doc=dgInsertionTarget(a);if(!doc)return 0;GDocEntry *p=dgEntry(b);if(p&&(!p->next||p->next==b)&&(!p->last||p->last==b))GDocInsEntry(doc,p);return 0;}
case 1172:{GDoc *doc=dgInsertionTarget(a);if(!doc)return 0;return (U32)GDocEntryNewBase(doc,b,c,d,e,f);}
case 1173:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;GDocEntry *p=dgEntry(b);return p?(U32)GDocEntryNewTag(doc,p,literal(c)):0;}
case 1174:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;GDocDelToNum(doc,b);return 0;}
case 1175:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;GDocDelToEntry(doc,(GDocEntry*)(U32)b,c);return 0;}
case 1176:{GDoc *doc=b?dgCheck(b,0):GDocPut(0);if(!doc)return 0;return GDocCursor(a,doc);}
case 1177:{GDoc *doc=b?dgCheck(b,0):GDocPut(0);if(!doc)return 0;return GDocHighlightCursor(a,doc);}
case 1178:{GDoc *doc=b?dgCheck(b,0):GDocPut(0);if(!doc)return 0;return GDocScroll(a,doc);}
case 1179:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return GDocCharDist(doc,b,c);}
case 1180:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return (U32)GDocEntryCopy(doc,dgEntry(b));}
case 1181:{GDoc *doc=a?dgCheck(a,0):GDocPut(0);if(!doc)return 0;GDoc *src=dgCheck(b,0);if(src&&src!=doc&&GDocBinsValidate(src,FALSE)){GDocInsDoc(doc,src);if(dgOutput(doc)){U8 *s=GuestDocSave(b,NULL);if(s){terminalDocCopy(src,(char*)s);Free(s);}}}return 0;}
case 1182:{GDocEntry *p=dgEntry(a);return p&&GIsEditableText(p);}
case 1183:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;if(!(b&~RECALCF_HAS_CURSOR) && dgSyncLayout(doc))return isoRoutine("DocRecalc",a,b,0,0,0,0);return GDocRecalc(doc,b);}
case 1184:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;GDocBinsValidate(doc,FALSE);return 0;}
case 1185:{return (U32)formClass(a,literal(b),c);}
case 1186:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return formScan(doc,dgEntry(b));}
case 1187:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return formBind(doc,dgEntry(b),c,d);}
case 1188:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return formEdit(doc,b,c);}
case 1189:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return formPaint(doc,b,c);}
case 1190:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return bookTrees(doc);}
case 1191:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;bookPage(doc,b);return 0;}
case 1192:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;bookMove(doc,b);return 0;}
case 1193:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return runMacro(doc,b,c);}
case 1194:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return checkEdSource(doc);}
case 3805:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return dgUndoSave(doc,b);}
case 3806:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return dgUndoLoad(doc,b);}
case 3890:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return GDocFilter(doc,b,c);}
case 3894:{GDoc *doc=dgCheck(a,0);if(!doc)return 0;return dgBulkLayout(doc,b);}
