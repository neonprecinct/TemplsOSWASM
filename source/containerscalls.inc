case 950: {LinkedLstDel(checkedChain(a,TRUE));return 0;}
case 951: return b?0:(U32)LinkedLstCopy(checkedChain(a,TRUE),NULL);
case 952: return LinkedLstCnt(checkedChain(a,FALSE));
case 953: return LinkedLstSize(checkedChain(a,FALSE));
case 954: {GQueue *q=queueNode(a);if(q)queueInit(q);return 0;}
case 955: return queueInsert(a,b,FALSE);
case 956: return queueInsert(a,b,TRUE);
case 957: {GQueue *q=queueNeighbors(a);if(q)queueRem(q);return 0;}
case 958: {GQueue *q=queueChecked(a,TRUE,FALSE);if(q)QueDel(q,b);return 0;}
case 959: {GQueue*q=queueChecked(a,TRUE,TRUE);return !b&&q?(U32)QueCopy(q,NULL):0;}
case 960: {GQueue*q=queueChecked(a,FALSE,FALSE);return q?QueCnt(q):0;}
case 961: {GQueue*q=queueChecked(a,FALSE,FALSE);return q?QueSize(q):0;}
case 962: return (U32)QueVectU8New(a);
case 963: {GVector*v=vectorChecked(a);if(v)QueVectU8Put(v,b,c);return 0;}
case 964: {if(a && queueChecked(a,TRUE,TRUE))QueVectU8Del((GVector*)(U32)a);return 0;}
case 965: {GVector*v=vectorChecked(a);return v?QueVectU8Get(v,b):0;}
case 966: return (!b||b==taskPtr(adam_task))&&powerOfTwoSize(a,1)?(U32)FifoU8New(a,b?adam_task:NULL):0;
case 967: {GFifo *x=fifoChecked(a,1);if(!x)return 0;FifoU8Del(x);return 0;}
case 968: {GFifo *x=fifoChecked(a,1);if(!x)return 0;return FifoU8Ins(x,b);}
case 969: {GFifo *x=fifoChecked(a,1);if(!x)return 0;U8 value;U8*p=checked(b,1,1);
    if(!p||!FifoU8Rem(x,&value))return 0;
    memcpy(p,&value,1);return 1;}
case 970: {GFifo *x=fifoChecked(a,1);if(!x)return 0;U8 value;U8*p=checked(b,1,1);
    if(!p||!FifoU8Peek(x,&value))return 0;
    memcpy(p,&value,1);return 1;}
case 971: {GFifo *x=fifoChecked(a,1);if(!x)return 0;FifoU8Flush(x);return 0;}
case 972: {GFifo *x=fifoChecked(a,1);if(!x)return 0;return FifoU8Cnt(x);}
case 973: return (!b||b==taskPtr(adam_task))&&powerOfTwoSize(a,8)?(U32)FifoI64New(a,b?adam_task:NULL):0;
case 974: {GFifo *x=fifoChecked(a,8);if(!x)return 0;FifoI64Del(x);return 0;}
case 975: {GFifo *x=fifoChecked(a,8);if(!x)return 0;return FifoI64Ins(x,b);}
case 976: {GFifo *x=fifoChecked(a,8);if(!x)return 0;I64 value;U8*p=checked(b,8,1);
    if(!p||!FifoI64Rem(x,&value))return 0;
    memcpy(p,&value,8);return 1;}
case 977: {GFifo *x=fifoChecked(a,8);if(!x)return 0;I64 value;U8*p=checked(b,8,1);
    if(!p||!FifoI64Peek(x,&value))return 0;
    memcpy(p,&value,8);return 1;}
case 978: {GFifo *x=fifoChecked(a,8);if(!x)return 0;FifoI64Flush(x);return 0;}
case 979: {GFifo *x=fifoChecked(a,8);if(!x)return 0;return FifoI64Cnt(x);}
case 980: return HashStr((U8*)literal(a));
case 981: {CTask *owner=b?gdTask(b):NULL;return b&&!owner?0:(U32)HashTableNew(a,owner);}
case 982: {if(a)HashTableDel(hashTableChecked(a));return 0;}
case 983: return a?HashTablePurge(hashTableChecked(a)):0;
case 984: return (U32)HashBucketFind((U8*)literal(a),guestTable(b));
case 985: return (U32)guestHashLookup((U8*)literal(a),guestTable(b),c,d,0,NULL);
case 986: return (U32)guestHashLookup((U8*)literal(a),guestTable(b),c,d,1,NULL);
case 987: return guestHashAdd(checkedHash(a,HASH_BASE),NULL,guestTable(b));
case 988: return guestHashAdd(checkedHash(a,HASH_BASE),checkedHash(b,HASH_BASE),guestTable(c));
case 989: {HashDel(checkedHash(a,HASH_BASE));return 0;}
case 990: return HashRemDel(checkedHash(a,HASH_BASE),guestTable(b),c);
case 991: return HashTypeNum(checkedHash(a,HASH_BASE));
case 992: return HashVal(checkedHash(a,HASH_BASE));
case 993: return (U32)publishHash((U8*)literal(a),b,c);
case 994: return f?0:(U32)HashGenericAdd((U8*)literal(a),b,c,d,e,NULL);
case 995: return hashListFromGuest(a,b,guestTable(c));
case 996: return HashDefineLstAdd((U8*)literal(a),b,guestTable(c));
case 997: return b?0:FramePtr((U8*)literal(a),NULL);
case 998: return c?0:(U32)FramePtrAdd((U8*)literal(a),b,NULL);
case 999: return c?0:FramePtrSet((U8*)literal(a),b,NULL);
case 1000: return b?0:FramePtrDel((U8*)literal(a),NULL);
case 1001: return (U32)DefineLoad((U8*)literal(a),(U8*)literal(b));
case 1002: {U8*p=checkedList(b);return p?(U32)DefineLstLoad((U8*)literal(a),p):0;}
case 1003: return (U32)Define((U8*)literal(a));
case 1004: return (U32)DefineSub(a,(U8*)literal(b));
case 1005: return DefineCnt((U8*)literal(a));
case 1006: return DefineMatch((U8*)literal(a),(U8*)literal(b),c);
