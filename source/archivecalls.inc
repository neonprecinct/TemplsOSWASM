case 1470: return DrvUnused(a);
case 1471: return RedSeaUnusedDrvSpace(a);
case 1472: return arcEncode(a,b,c);
case 1473: return arcDecode(a,b);
case 1474: case 1475:{
  if(b<0||b>1048576)return 0;
  U8 *p=checked(a,b,0);
  if(p){if(id==1474)arcDump(p,b,c);else arcDumpAddr(p,b);}
  return 0;
}
case 1477:return LineRep1(gfSafeTree(a,1));
case 1478:return b>=0 && b<=sizeof readbuf && (!b || available(a,c!=0)>=b);
case 1476:return b>=0 && b<=sizeof readbuf && checked(a,b,0)?ArcDetermineCompressionType((U8*)(U32)a,b):0;
