static char elementNames[]=
	"End\0Color\0Color\0"
	"Thick\0PlanarSymmetry\0Transform\0Transform\0Shift\0"
	"Pt\0PolyPt\0Line\0PolyLine\0Rect\0Rect\0"
	"Circle\0Ellipse\0Polygon\0BSpline2\0BSpline2\0BSpline3\0BSpline3\0"
	"FloodFill\0FloodFill\0BitMap\0Mesh\0Mesh\0"
	"Arrow\0Text\0TextBox\0TextDiamond\0";
U0 SpriteElem2Code(CDoc *doc,CSprite *tmpg)
{
  
  U8 *ptr;
  I64 i,j,k,col,width_internal;
  DocPrint(doc,"%Z",tmpg->type&SPG_TYPE_MASK,"ST_SPRITE_ELEM_CODES");
  switch (tmpg->type&SPG_TYPE_MASK) {
    case SPT_COLOR:
      DocPrint(doc,"{%s}",
	    colorName(((U8*)tmpg)[1]));
      break;
    case SPT_DITHER_COLOR:
      DocPrint(doc,"{%s}",
	    dither((U8*)tmpg));
      break;
    case SPT_TRANSFORM_ON:
      DocPrint(doc,"{ON}");
      break;
    case SPT_TRANSFORM_OFF:
      DocPrint(doc,"{OFF}");
      break;
    case SPT_LINE:
    case SPT_ARROW:
    case SPT_PLANAR_SYMMETRY:
      DocPrint(doc,"{(%d,%d),(%d,%d)}",tmpg->x1,tmpg->y1,
	    tmpg->x2,tmpg->y2);
      break;
    case SPT_RECT:
      DocPrint(doc,"{(%d,%d):(%d,%d)}",tmpg->x1,tmpg->y1,
	    tmpg->x2-tmpg->x1,tmpg->y2-tmpg->y1);
      break;
    case SPT_CIRCLE:
      DocPrint(doc,"{(%d,%d):%d}",tmpg->x1,tmpg->y1,tmpg->x2);
      break;
    case SPT_THICK:
      DocPrint(doc,"{%d}",tmpg->x1);
      break;
    case SPT_POLYPT:
      DocPrint(doc,"{(%d,%d),",tmpg->y1,tmpg->x2);
      ptr=(U8*)tmpg+13;
      col=16;
      for (i=0;i<tmpg->x1;i++) {
	DocPrint(doc,"%d",BFieldExtU32(ptr,i*3,3));
	if (++col>=64 && i+1<tmpg->x1) {
	  DocPrint(doc,"\n");
	  col=0;
	}
      }
      DocPrint(doc,"}");
      break;
  }
    DocPrint(doc,";\n");
}U0 Sprite2Code(CDoc *doc,U8 *elems)
{//Sprite to text.
  CSprite *tmpg=(CSprite*)elems;
  while (tmpg->type&SPG_TYPE_MASK) {
    SpriteElem2Code(doc,tmpg);
    tmpg=(CSprite*)((U8*)tmpg+SpriteElemSize(tmpg));
  }
}