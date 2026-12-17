// DocPutKey.HC CH_CTRLM uses ~/PersonalMenu.DD.Z. The normal V5.03
// directory search finds the distribution copy when Home has none.
// Retain only rasterized attachments and link text after DocDel.
static GDoc *personalDoc;
static GDocEntry *personalEntry;
static int menuBytes;
// The five model icons in the V5.03 menu are shiftable meshes.
// Use DocRecalc's transforms on an isolated depth surface. The guest
// command's own graphics state and animation callbacks stay independent.
static double personalLast;
static int visibleMenuMesh;
API int personalDue(void) {
  return visibleMenuMesh && clockms()-personalLast>=32;
}
static void personalRotate(Picture *image) {
  static I32 depth[128*128];
  I64 matrix[16];
  F64 cur_time=now();
#include "menurotation.inc"
  GXDevice surface={.thick=1,.x=96,.y=96,.z=0x3FFFFFFF,.r=matrix};
  CDC *dc=&surface.dc;
  dc->flags=DCF_TRANSFORMATION;
  dc->body=image->body;
  dc->width=dc->width_internal=dc->height=128;
  dc->depth_buf=depth;
  for(int i=0;i<128*128;i++)depth[i]=0x7fffffff;
  memset(image->body,PICTURE_TRANSPARENT,128*128);
  gxRender(dc,0,0,0,image->mesh,image->mesh+image->meshLength,0);
  // The browser may submit another frame between a visible pointer
  // target and pointerdown. Remember only pixels that this mesh painted
  // here in the last three 32 ms frames, independent of refresh rate.
  enum { HIT_MS = 96 };
  U8 *life=image->mesh+image->meshLength;
  I64 stamp=clockms(), elapsed=stamp-image->meshStamp;
  if (elapsed<0 || elapsed>HIT_MS || image->meshX!=image->x || image->meshY!=image->y)
    elapsed=HIT_MS;
  for (int i=0;i<128*128;i++)
    life[i]=image->body[i]!=PICTURE_TRANSPARENT ? HIT_MS : life[i]>elapsed ? life[i]-elapsed : 0;
  image->meshStamp=stamp;
  image->meshX=image->x;
  image->meshY=image->y;
  visibleMenuMesh=1;
  personalLast=clockms();
}
static Picture *iconSlot(CDoc *page,I64 bytes) {
  if(page==Fs->put_doc)return terminalPicture(page,bytes);
  if(page->np>=VIEW_PICTURES || menuBytes+bytes>sizeof menuPixels[0])return NULL;
  Picture *p=&page->images[page->np++];
  *p=(Picture){.body=menuPixels[Fs-tasks-2]+menuBytes,.offset=page->n};
  menuBytes+=bytes;
  return p;
}
static GDocEntry *nextPersonalIcon(void) {
  while (personalEntry!=(GDocEntry *)(U32)(personalDoc) && personalEntry->type_u8!=DOCT_SPRITE)
    personalEntry=(GDocEntry *)(U32)(personalEntry->next);
  if(personalEntry==(GDocEntry *)(U32)(personalDoc))return 0;
  GDocEntry *e=personalEntry;
  personalEntry=(GDocEntry *)(U32)(e->next);
  return e;
}
static void skipPersonalIcon(void) { nextPersonalIcon(); }
static int personalIcon(CDoc *page,int anchor) {
  GDocEntry *e=nextPersonalIcon();
  if(!e || !e->bin_data)return 0;
  GDocBin *bin=(GDocBin *)(U32)(e->bin_data);
  if(!bin->size || !bin->data || MSize((U8 *)(U32)(bin->data))<bin->size ||
      !SpriteSize((U8 *)(U32)(bin->data),(U8 *)(U32)(bin->data)+bin->size))return 0;
  U8 *sprite=(U8 *)(U32)bin->data;
  I64 kinds=SpriteTypeMask(sprite,sprite+bin->size);
  if((kinds & (1LL<<SPT_SHIFTABLE_MESH)) &&
     !(kinds & ~((1LL<<SPT_SHIFTABLE_MESH)|(1LL<<SPT_TEXT)|(1LL<<SPT_COLOR)))) {
    Picture *p=iconSlot(page,128*128*2+bin->size);
    if(!p)return 0;
    p->mesh=p->body+128*128;
    p->meshLength=bin->size;
    memcpy(p->mesh,sprite,bin->size);
    memset(p->mesh+p->meshLength,0,128*128);
    p->left=anchor-96;
    p->top=-96;
    p->w=p->h=128;
    return 1;
  }
  I64 left,right,top,bottom;
  if(!SpriteExtents(bin->data,&left,&right,&top,&bottom) ||
      left < -640 || right>640 || top < -480 || bottom>480 ||
      left>right || top>bottom)return 0;
  int w=right-left+1,h=bottom-top+1;
  if(w>640 || h>480)return 0;
  U8 *raster=pictureRaster(-left,-top,bin->data);
  if(!raster)return 0;
  Picture *p=iconSlot(page,w*h);
  if(!p)return 0;
  for(int j=0;j<h;j++)memcpy(p->body+w*j,raster+640*j,w);
  p->left=left+anchor;p->top=top;p->w=w;p->h=h;
  return 1;
}
// DocInsDoc and the standalone viewer share the same attachment
// reader. The guest list is borrowed only for this synchronous render.
static void docWithIcons(GDoc *doc,CDoc *page,char *text,int viewer) {
  personalDoc=doc;
  personalEntry=(GDocEntry *)(U32)doc->head.next;
  menuBytes=0;
  menuPage=page;
  ddRender(page,text,0,viewer,0,NULL,0,NULL);
  menuPage=NULL;
  personalDoc=NULL;
  personalEntry=NULL;
}
static void terminalDocCopy(GDoc *doc,char *s) {
  if(Fs<tasks+2 || Fs>=tasks+MAX_USERS+2 || !Fs->put_doc || muted ||
      rawConsole() || inputSink)
    dol(s);
  else
    docWithIcons(doc,Fs->put_doc,s,0);
}
static int personalLoad(DdView *v,char *src,I64 len) {
  if(Fs<tasks+2 || Fs>=tasks+MAX_USERS+2 || !src || len<=0)return 0;
  GDoc *doc=GDocNew(NULL,0);
  if(!doc)return 0;
  int valid=StrLen(src)==len || dgLoadBinary(doc,(U8 *)src,len);
  if(valid)docWithIcons(doc,&v->page,src,1);
  GDocDel(doc);
  return valid;
}
