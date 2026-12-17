case 1050: return (U32)MStrPrint((U8*)literal(a),5,args);
case 1051: {if(!a)return (U32)StrPrint(NULL,(U8*)literal(b),4,args+1);U8*p=checked(a,1,1);return p?(U32)StrPrint(p,(U8*)literal(b),4,args+1):0;}
case 1052: {U8*p=modifiedString(a);return p?(U32)CatPrint(p,(U8*)literal(b),4,args+1):0;}
case 1055: return printJoinGuest(a,b,c,d);
case 1056: return printVector(a,b);
