CDC*dc;/* resolved by gxTarget for each graphics call */
case 600: if(!(dc=gxTarget(a)))return 0; return GrEllipse(dc,graphicCoord(b),graphicCoord(c),gxRad(d),gxRad(e),gxAngle(f),1,0,GX_TAU);
case 601: if(!(dc=gxTarget(a)))return 0; return GrRegPoly(dc,graphicCoord(b),graphicCoord(c),gxRad(d),gxRad(e),gxSides(f),0,1,0,GX_TAU);
case 602: if(!(dc=gxTarget(a)))return 0; GrBorder(dc,graphicCoord(b),graphicCoord(c),graphicCoord(d),graphicCoord(e),gxStep(f),0); break;
case 603: if(!(dc=gxTarget(a)))return 0; return GrRectB(dc,graphicCoord(b),graphicCoord(c),graphicCoord(d),graphicCoord(e));
case 604: if(!(dc=gxTarget(a)))return 0; return gxReady(dc)?GrHLine(dc,graphicCoord(b),graphicCoord(c),graphicCoord(d),(I32)e,(I32)f):0;
case 605: if(!(dc=gxTarget(a)))return 0; return gxReady(dc)?GrVLine(dc,graphicCoord(b),graphicCoord(c),graphicCoord(d),(I32)e,(I32)f):0;
case 606: if(!(dc=gxTarget(a)))return 0; return gxReady(dc)?GrFillCircle(dc,graphicCoord(b),graphicCoord(c),(I32)d,gxRad(e)):0;
case 607: if(!(dc=gxTarget(a)))return 0; return gxReady(dc)?GrFillSemiCircle(dc,graphicCoord(b),graphicCoord(c),(I32)d,gxRad(e),f):0;
case 608: if(!(dc=gxTarget(a)))return 0; return gxReady(dc)?GrFloodFill3(dc,graphicCoord(b),graphicCoord(c),(I32)d,e):0;
case 609: if(!(dc=gxTarget(a)))return 0; b=graphicCoord(b);c=graphicCoord(c);gxWindowPan(dc,&b,&c); return GrPutChar(dc,graphicCoord(b),graphicCoord(c),d);
case 610: if(!(dc=gxTarget(a)))return 0; return gxReady(dc)?GrPutChar3(dc,graphicCoord(b),graphicCoord(c),(I32)d,e):0;
case 611: if(!(dc=gxTarget(a)))return 0; b=graphicCoord(b);c=graphicCoord(c);gxWindowPan(dc,&b,&c); return GrPutS(dc,graphicCoord(b),graphicCoord(c),(U8*)literal(d));
case 612: if(!(dc=gxTarget(a)))return 0; return GrPutS(dc,graphicCoord(b),graphicCoord(c),gxFmt(literal(d),e,f));
case 613: if(!(dc=gxTarget(a)))return 0; return gxText3(dc,graphicCoord(b),graphicCoord(c),(I32)d,gxFmt(literal(e),f,0),FALSE);
case 614: if(!(dc=gxTarget(a)))return 0; b=graphicCoord(b);c=graphicCoord(c);gxWindowPan(dc,&b,&c); return GrVPutS(dc,graphicCoord(b),graphicCoord(c),(U8*)literal(d));
case 615: if(!(dc=gxTarget(a)))return 0; return GrVPutS(dc,graphicCoord(b),graphicCoord(c),gxFmt(literal(d),e,f));
case 616: if(!(dc=gxTarget(a)))return 0; return gxText3(dc,graphicCoord(b),graphicCoord(c),(I32)d,gxFmt(literal(e),f,0),TRUE);
case 617: if(!(dc=gxTarget(a)))return 0; return GrTextBox3(dc,graphicCoord(b),graphicCoord(c),d,(U8*)literal(e),f?gxRad(f):2);
case 618: if(!(dc=gxTarget(a)))return 0; return GrTextDiamond3(dc,graphicCoord(b),graphicCoord(c),d,(U8*)literal(e),f?gxRad(f):2);
case 619: if(!(dc=gxTarget(a)))return 0; return gxCurve(dc,0,b,c,d);
case 620: if(!(dc=gxTarget(a)))return 0; return gxCurve(dc,1,b,c,d);
case 621: if(!(dc=gxTarget(a)))return 0; return gxCurve(dc,2,b,c,d);
case 622: if(!(dc=gxTarget(a)))return 0; return gxCurve(dc,3,b,c,d);
case 623: if(!(dc=gxTarget(a)))return 0; gxSpriteWorld(dc,b,c,d,e,f); break;
case 624: return gxSpriteSize(a);
case 625: return gxSpriteMask(a);
case 626: gxSelect(a,b); break;
case 627: if(!(dc=gxTarget(a)))return 0; return gxReady(dc)?GrPlot3(dc,graphicCoord(b),graphicCoord(c),(I32)d):0;
case 628: if(!(dc=gxTarget(a)))return 0; return gxReady(dc)?GrCircle3(dc,graphicCoord(b),graphicCoord(c),(I32)d,gxRad(e),gxStep(f),0,GX_TAU):0;
case GX_DRAW_TASK: {
    if (J.drawOwner && !J.inDraw) {
      CTask *task=gxTaskByPtr(J.drawOwner);
      if(!TaskValidate(task))return 0;
      U64 fp=getWorld((U8*)J.drawOwner+OFF_tasks_draw_it,8);
      if (!fp) return 0;
      // A verified application library can install its linked DrawIt
      // callback. It must be synchronous and share the two-argument ABI.
      U64 k=fp-NATIVE_ID;
      Bool linked=k<ITEMS(nativeDecls) && tableSlot(k) && !suspends(k) &&
          ((loadedScope(nativeDecls[k].scope) && equal(nativeDecls[k].name,"DrawIt")) ||
           (nativeDecls[k].core && equal(nativeDecls[k].name,"GodDoodleDraw") &&
            equal(nativeDecls[k].file,"Adam/God/GodDoodle.HC"))) &&
          nativeDecls[k].params==2 && !nativeDecls[k].kind &&
          !nativeDecls[k].realMask && !nativeDecls[k].variadic;
      if (!linked && (fp>J.nfunc || J.functions[fp-1].type%8!=2)) {
        memoryFault=1;
        return 0;
      }
      gxBeginLayers();
      if(J.hasBackdrop==1) memcpy(demo.body,gxBackdrop,sizeof gxBackdrop);
      else memset(demo.body,((U8 *)J.drawOwner)[OFF_tasks_text_attr]>>4,sizeof gxBackdrop);
      J.inDraw=1;
      if (fp) {
	dc=DCAlias(&demo); if(!dc){J.inDraw=0;memoryFault=1;return 0;}
	gxDrawWindow(task,dc,fp);if(gxOverlayUsed)DCBlotColor8(dc,&gxScreen.dc);
	DCDel(dc);
      }

      J.inDraw=0;
    }
    return 0;
}
case GX_FRAME_SLEEP:
case GX_FRAME_READY: {
  static U32 wait;
  if (id==GX_FRAME_SLEEP) {
    wait=a<1?1:a>0xffffffffULL?0xffffffffU:(U32)a;
    if(b>0 && b<=1000 && wait<b)wait=b;
    anim=1;
    if (J.drawOwner) svc(GX_DRAW_TASK,0,0,0,0,0,0);
    return 0;
  }
  if (!scanned && anim==1 && wait>1) {
    wait--;
    return 0;
  }
  wait=0;
  return 1;
}
case 3792: if(!gxReady(dc=gxTarget(a))||(U64)b>=dc->width_internal||(U64)c>=dc->height)return 0;return GrPlot0(dc,b,c);
case 3793: if(!(dc=gxLookup(a))||(U64)b>=dc->width_internal||(U64)c>=dc->height)return -1;return GrPeek0(dc,b,c);
case 3794: return gxReady(dc=gxTarget(a))?GrLinePlot0((U8*)dc,b,c,d):0;
case 3795: {
          if(!(dc=gxTarget(a)))return 0;
          U8 *p=checked(b,8,1);
          I32 *db=e?(I32*)checked(e,4LL*dc->width_internal*dc->height,1):NULL;
          if(!p||(e&&!db))return 0;
          I64 x=gxRead64(p),n=GrRayLen(dc,&x,c,d,db);
          memcpy(p,&x,8);
          return n;}
case 3796: return (dc=gxLookup(a))?GrRayLenMinus(dc,b,c):0;
case 631: if(gxProjecting)memoryFault=1;else if(a)DCDel(gxLookup(a));return 0;
case 1435: {
 I64 len=available(a,0),n=0;
 CTask *owner=c?gxTaskByPtr(c):NULL;
 U8 *out=b?checked(b,8,1):NULL;
 if(len<32||(b&&!out)||(c&&!owner))return 0;
 dc=DCLoad((U8*)(U32)a,&n,owner,len);
 if(dc&&out)memcpy(out,&n,8);
 return gxHandle(dc);}
case 1436: {
 I64 n=0;
 U8 *out=b?checked(b,8,1):NULL;
 if((b&&!out)||!(dc=gxLookup(a)))return 0;
 U8 *data=DCSave(dc,&n,c);
 if(data&&out)memcpy(out,&n,8);
 return (U32)data;}
case 1437: if((dc=gxTarget(a)))DCMono(dc,b,c,d);return 0;
case 1438: return (dc=gxTarget(a))?DCColorChg(dc,b,c):0;
case 1439: {
 CTask *owner=b?gxTaskByPtr(b):NULL;
 return b&&!owner?0:gxHandle(DCCopy(gxLookup(a),owner));}
case 3995: {
 CDC *copy=gxLookup(b);
 if((dc=gxLookup(a)) && copy && dc!=copy && dc->width==copy->width &&
    dc->height==copy->height && (U64)c<=9)
   gxDoodleSmooth(dc,copy,c);
 return 0;}
case 1431: {
 CTask *owner=f?gxTaskByPtr(f):NULL;
 if((f&&!owner)||!(dc=gxLookup(a)))return 0;
 return gxHandle(DCExt(dc,(I32)b,(I32)c,(I32)d,(I32)e,owner));}
case 1432: {
 CDC *update=gxLookup(b);dc=gxLookup(a);
 if(!dc||!update||dc->width!=update->width||dc->height!=update->height)return 0;
 return gxHandle(DCDiff(dc,update));}
case 1434: return gxReady(dc=gxTarget(a))?gxLinePlot((U8*)dc,(I32)b,(I32)c,gxMeta(dc)->db_z):0;
case 1433: return gxReady(dc=gxTarget(a))?gxLinePlot((U8*)dc,(I32)b,(I32)c,d):0;
case 632: {
 CTask *owner=c?gxTaskByPtr(c):NULL;
 if(c&&!TaskValidate(owner))return 0;
 return gxHandle(gxDCNewFor(a,b,owner));}
case 633: if((dc=gxTarget(a)))DCClear(dc);return 0;
case 634: if(gxProjecting)memoryFault=1;else if((dc=gxLookup(a)))DCRst(dc);return 0;
case 635: if((dc=gxTarget(a)))DCExtentsInit(gxMeta(dc));return 0;
case 636: return DCSize(gxLookup(a));
case 637: return (dc=gxLookup(a))?(U32)DC2Sprite(dc):0;
case 638: return gxExtents(a,b,c,d,e);
case 639: return gxHandle(Sprite2DC(a));
case 640: return gxBlot(a,b,c,d);
case GX_FIELD_GET:case GX_FIELD_SET:return gxField(a,b,c,id==GX_FIELD_SET);
case GX_OFFSETS:if((U64)b>7){memoryFault=1;return 0;}return a?gr_y_offsets[b]:gr_x_offsets[b];
case GX_WIN_Z:return (U32)windowOwners;
case GX_LINE3:
 if(gxReady(dc=gxTarget(a)))
  return GrLine3(dc,(I32)b,(I32)(b>>32),(I32)c,(I32)(c>>32),(I32)d,(I32)(d>>32),e,f);
 return 0;

case GX_WAIT_KEY: gxWaiting=1;gxResumeWait=gxKeyActive||anim==2?a:0;gxWaitPC=a;anim=2;
 if(J.drawOwner)svc(GX_DRAW_TASK,0,0,0,0,0,0);
 return 0;
case GX_WAIT_PC:return gxWaitPC;
case 641:case 642:case 643:case 644:case 645:case 646:case 647:case 648:case 649:return gxPaletteService(id,a,b,c);
case 1410:return gxCurveService(1410,a,b,c,d);
case 1411:return gxCurveService(1411,a,b,c,d);
case 1412:return gxCurveService(1412,a,b,c,d);
case 1413:return gxCurveService(1413,a,b,c,d);
case 1414:
      if(gxReady(dc=gxLookup(a))){
        gxThick=gxMeta(dc)->thick;
        DCThickScale(dc);
        gxMeta(dc)->thick=gxThick;
      }
      return 0;
     case GX_CIRCLE3:case GX_ELLIPSE3:case GX_REGPOLY3:
       return gxArcService(id,a,b,c,d,e,f);
     case GX_ARROW3:
       if(!gxReady(dc=gxTarget(a)))return 0;
       return GrArrow3(dc,(I32)b,(I32)(b>>32),(I32)c,(I32)(c>>32),(I32)d,(I32)(d>>32),gxArrowWidth(e),(I32)f,(I32)(f>>32));
     case GX_SYMMETRY3:
       if(!gxReady(dc=gxLookup(a)))return 0;
       return DCSymmetry3Set(dc,graphicCoord((I32)b),graphicCoord((I32)(b>>32)),graphicCoord((I32)c),graphicCoord((I32)(c>>32)),graphicCoord((I32)d),graphicCoord((I32)(d>>32)),graphicCoord((I32)e),graphicCoord((I32)(e>>32)),graphicCoord(f));
    case 1420: if(!gxReady(dc=gxTarget(a))||!gxMatrix(dc))return 0; Sprite3B(dc,(I32)b,(I32)c,(I32)d,e);return 0;
case 1421: if(!gxReady(dc=gxTarget(a))||!gxMatrix(dc))return 0; if(!checked(f,128,0))return 0; Sprite3Mat4x4B(dc,(I32)b,(I32)c,(I32)d,e,(I64*)(U32)f);return 0;
case 1422: if(!gxReady(dc=gxTarget(a))||!gxMatrix(dc))return 0; Sprite3XB(dc,(I32)b,(I32)c,(I32)d,e,gxAngle(f));return 0;
case 1423: if(!gxReady(dc=gxTarget(a))||!gxMatrix(dc))return 0; Sprite3YB(dc,(I32)b,(I32)c,(I32)d,e,gxAngle(f));return 0;
case 1424: if(!gxReady(dc=gxTarget(a))||!gxMatrix(dc))return 0; Sprite3ZB(dc,(I32)b,(I32)c,(I32)d,e,gxAngle(f));return 0;
case 1366:return gxCols();
case 1367:return gxRows();
case 3850: GrRopEquU8NoClipping(a,b,c);return 0;
case 1442:return gxTextWrite(1442,a,b,c,d,e,f);
case 1443:return gxTextWrite(1443,a,b,c,d,e,f);
case 1444:return gxTextWrite(1444,a,b,c,d,e,f);
case 1445:return gxTextWrite(1445,a,b,c,d,e,f);
case 1441:{
      CDC *img=gxLookup(e);
      if(!img || !gxReady(dc=gxTarget(a)))return 0;
      return GrBlot3(dc,graphicCoord(b),graphicCoord(c),(I32)d,img);
    }
case 1350: case 1351: case 1352: case 1353: case 1354: case 1355: case 1356: case 1357: case 1358: case 1359: case 1360: case 1361: case 1362: case 1363: case 1364: case 1365: return gxSpaceService(id,a,b,c,d,e,f);
