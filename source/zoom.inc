static void expandZoomRow(U8 *dst,U8 *src,int d2,int z,int d5){
  U8 *src2;
  I64 col,l;
	src2=src;
	col=d2;
	while (col--) {
	  U8 value=*src2++;
	  l=z;
	  while (l--) {
	    *dst++=value;
	    
	  }
	}
	l=d5;
	while (l--)
	  *dst++=0;
}
