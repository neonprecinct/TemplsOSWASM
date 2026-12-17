      case SPT_COLOR:
	gxMeta(dc)->ink=gxMeta(dc)->ink&~(COLORROP_COLORS_MASK|ROPF_DITHER)|p[1];
	dc->color=(U8)gxMeta(dc)->ink;
        gxAlt=(gxMeta(dc)->ink&~COLORROP_COLORS_MASK)==ROPF_DITHER
              ? (U8)(gxMeta(dc)->ink>>COLORROP_BITS) : -1;
        break;
      case SPT_DITHER_COLOR:
	gxMeta(dc)->ink=gxMeta(dc)->ink&~COLORROP_COLORS_MASK|
	      p[1]|
	      p[2]<<COLORROP_BITS|ROPF_DITHER;
	dc->color=(U8)gxMeta(dc)->ink;
        gxAlt=(gxMeta(dc)->ink&~COLORROP_COLORS_MASK)==ROPF_DITHER
              ? (U8)(gxMeta(dc)->ink>>COLORROP_BITS) : -1;
        break;
      case SPT_THICK:
	gxThick=ClampI64(tmpg->x1,1,63);
	DCThickScale(dc);
	break;
      case SPT_SHIFT:
	x+=tmpg->x1;
	y+=tmpg->y1;
	break;
      case SPT_TRANSFORM_ON:
	if (!(dc->flags&DCF_TRANSFORMATION)) {
	  x-=gxMeta(dc)->x;
	  y-=gxMeta(dc)->y;
	  z-=gxMeta(dc)->z;
	}
	if(!gxMeta(dc)->r&&!gxMatrix(dc))return 0; dc->flags|=DCF_TRANSFORMATION;
	break;
      case SPT_TRANSFORM_OFF:
	if (dc->flags&DCF_TRANSFORMATION) {
	  x+=gxMeta(dc)->x;
	  y+=gxMeta(dc)->y;
	  z+=gxMeta(dc)->z;
	}
	dc->flags&=~DCF_TRANSFORMATION;
	break;
      case SPT_PLANAR_SYMMETRY:
	if (DCSymmetry3Set(dc,graphicCoord(tmpg->x1+x),graphicCoord(tmpg->y1+y),z,
	      graphicCoord(tmpg->x2+x),graphicCoord(tmpg->y2+y),z,
	      graphicCoord(tmpg->x2+x),graphicCoord(tmpg->y2+y),z+1))
	  dc->flags|=DCF_SYMMETRY;
	else
	  dc->flags&=~DCF_SYMMETRY;
	break;
      case SPT_PT:
	GrPlot3(dc,tmpg->x1+x,tmpg->y1+y,z);
	break;
      case SPT_FLOOD_FILL:
	GrFloodFill3(dc,tmpg->x1+x,tmpg->y1+y,z,FALSE);
	break;
      case SPT_FLOOD_FILL_NOT:
	i=gxMeta(dc)->ink;
	gxMeta(dc)->ink=((U16)gxMeta(dc)->ink);
	GrFloodFill3(dc,tmpg->x1+x,tmpg->y1+y,z,TRUE);
	gxMeta(dc)->ink=i;
	break;
      case SPT_LINE:
	gxLine(dc,tmpg->x1+x,tmpg->y1+y,z,
	      tmpg->x2+x,tmpg->y2+y,z);
	break;
      case SPT_CIRCLE:
	gxCircle(dc,tmpg->x1+x,tmpg->y1+y,z,gxRad(tmpg->x2));
	break;
      case SPT_RECT:
	gxRect(dc,tmpg->x1+x,tmpg->y1+y,z,
	      (I64)tmpg->x2-tmpg->x1,(I64)tmpg->y2-tmpg->y1);
	break;
      case SPT_ROTATED_RECT:{
              I64 *old_r=gxMeta(dc)->r,*r2,tmp[16],composed[16],z1;
              I64 old_flags=dc->flags,old_norm=gxMeta(dc)->r_norm;
              if(!old_r && !gxMatrix(dc))return 0;
	x1=tmpg->x1+x;
	y1=tmpg->y1+y;
	z1=z;
	Mat4x4MulXYZ(gxMeta(dc)->r,&x1,&y1,&z1);
	old_r=gxMeta(dc)->r;
	dc->flags|=DCF_TRANSFORMATION;
	r2=Mat4x4IdentEqu(tmp);
	Mat4x4RotZ(r2,-gxAngle(gxRead64(p+17)));
	Mat4x4TranslationEqu(r2,x1,y1,z1);
	DCMat4x4Set(dc,Mat4x4MulMat4x4Equ(composed,old_r,r2));
	gxRect(dc,0,0,0,
	      (I64)tmpg->x2-tmpg->x1,(I64)tmpg->y2-tmpg->y1);
	
	
	gxMeta(dc)->r=old_r; gxMeta(dc)->r_norm=old_norm;
	dc->flags=dc->flags&~DCF_TRANSFORMATION|old_flags;
	break;}
      case SPT_TEXT:
	gxText3(dc,tmpg->x1+x,tmpg->y1+y,z,p+9,FALSE);
	break;
      case SPT_TEXT_BOX:
	GrTextBox3(dc,tmpg->x1+x,tmpg->y1+y,z,p+9,2);
	break;
      case SPT_TEXT_DIAMOND:
	GrTextDiamond3(dc,tmpg->x1+x,tmpg->y1+y,z,p+9,2);
	break;
      case SPT_ARROW:
	gxArrow(dc,tmpg->x1+x,tmpg->y1+y,z,
	      tmpg->x2+x,tmpg->y2+y,z);
	break;
      case SPT_POLYLINE:
	if(!tmpg->x1)break; ptr=p+5;
	x1=gxRead32(ptr+4*(0));
	y1=gxRead32(ptr+4*(1));
	for (i=1;i<tmpg->x1;i++) {
	  x2=gxRead32(ptr+4*(i<<1));
	  y2=gxRead32(ptr+4*((i<<1)+1));
	  gxLine(dc,x1+x,y1+y,z,x2+x,y2+y,z);
	  x1=x2;y1=y2;
	}
	break;
      case SPT_POLYPT:
	x1=tmpg->y1;
	y1=tmpg->x2;
	ptr=p+13;
	k=tmpg->x1*3;
	GrPlot3(dc,x1+x,y1+y,z);
	for (i=0;i<k;i+=3) {
	  j=gxBits(ptr,i,k);
	  x1+=gr_x_offsets[j];
	  y1+=gr_y_offsets[j];
	  GrPlot3(dc,x1+x,y1+y,z);
	}
	break;
      case SPT_ELLIPSE:
	gxEllipse(dc,tmpg->x1+x,tmpg->y1+y,z,gxRad(tmpg->x2),
	      gxRad(tmpg->y2),gxAngle(gxRead64(p+17)));
	break;
      case SPT_POLYGON:
	gxPoly(dc,tmpg->x1+x,tmpg->y1+y,z,gxRad(tmpg->x2),
	      gxRad(tmpg->y2),gxSides(gxRead32(p+25)),gxAngle(gxRead64(p+17)));
	break;
      case SPT_BITMAP:
	img=&bitmap;
	img->width=tmpg->x2;
	img->width_internal=(tmpg->x2+7)&~7;
	img->height=tmpg->y2;
	img->body=p+17;
	
	GrBlot3(dc,tmpg->x1+x,tmpg->y1+y,z,img);
	
	break;
