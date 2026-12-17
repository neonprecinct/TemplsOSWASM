// Ctrl-Alt-Z magnifies the current desktop on demand. Browser resize
// still allocates a larger cell grid at one eight-pixel glyph per cell.
#include "zoom.inc"
#include "rastercache.h"
static int screenScale, screenX, screenY;
static void screenPoint(int *x, int *y) {
  if (screenScale > 1) {
    *x = screenX + *x / screenScale;
    *y = screenY + *y / screenScale;
  }
}

static struct {
  Bool active;
  int left,top,right,bottom;
} presentation;

static I64 screenRowService(I64 op,I64 a,I64 b,I64 count,I64 z,I64 k) {
  int w=frame.width_internal,h=frame.height;
  if(!frame.body || w<1 || w>4096 || h<1 || h>4096)return 0;
  switch(op) {
    case 30: {
      // One clipped V5.03 cell run, never a guest-provided address.
      CTask *owner=a?gxTaskByPtr(a):NULL;
      U64 cells=(U64)text.rows*text.cols;
      if (!TaskValidate(owner) || owner->closed || text.cols<=0 || text.rows<=0 ||
          cells>ITEMS(windowOwners) || (U64)b>=cells || count<=0 ||
          count>text.cols-b%text.cols || z<1 || z>TASK_SLOTS ||
          z!=getWorld(world.tasks[owner-tasks]+OFF_tasks_win_z_num,2)) return 0;
      windowRank[owner-tasks]=z;
      fillOwner((U8 *)(windowOwners+b),z,count);
      return 1;
    }
    case 31:
      if (((U64)a >> TASK_SLOTS) > 1) return 0;
      windowUncovered=a;
      return 1;
    case 20: {
      // Copy either the unscaled composition or its magnified image to
      // a new task-owned CDC, with the usual 8-byte padded row stride.
      CTask *owner=b?gxTaskByPtr(b):NULL;
      if(b && !owner)return 0;
      GXDevice view={0};
      view.dc=frame;
      view.dc.width=w;
      if(a)view.dc.body=screenImage;
      DCRst(&view.dc);
      return gxHandle(DCCopy(&view.dc,owner));
    }
    case 29: {
      // One color index per pixel, full cells only. The terminal owns
      // partial pixels along the right and bottom edges on an odd resize.
      int rows=h&~7;
      if (!rows || !count || count!=(w&~7) || available(b,0)<count*rows ||
          MSize((U8 *)(U32)b)!=count*rows) return 0;
      U8 *src=checked(b,count*rows,0);
      if(!src)return 0;
      for (int y=0;y<rows;y++,src+=count) {
        U8 *row=frame.body+y*w;
        for(int x=0;x<count;x++)row[x]=src[x]&15;
      }
      includePixels(0,0,count,rows);
      // The retained terminal must repaint the cells covered by a
      // completed guest frame even if the same text is still present.
      if(!presentation.active)fullPaint=1;
      return 1;
    }
    case 28: {
      // Copy to the packed CDC body allocated by the mounted GrDC.
      // Only a complete, writable destination with the exact pitch.
      if (count!=((w+7)&~7) || available(b,1)<count*h ||
          MSize((U8 *)(U32)b)!=count*h) return 0;
      U8 *dst=checked(b,count*h,1), *src=frame.body;
      if (!dst) return 0;
      if (a) {
        isoRoutine("GrFixZoomScale",0,0,0,0,0,0);
        if (getWorld(world.graphics_coords+OFF_gr_scrn_zoom,8)!=1) {
          isoRoutine("GrZoomInScrn",0,0,0,0,0,0);
          src=screenImage;
        }
      }
      for (int y=0;y<h;y++,dst+=count,src+=w) {
        memcpy(dst,src,w);
        if(count>w)memset(dst+w,0,count-w);
      }
      return 1;
    }
    case 21: {
      // An explicit command may refresh the cache, but only a presented
      // frame can change the pointer transform used by the browser.
      if(!presentation.active) {
        fullPaint=1;
        return 1;
      }
      U8 *data=world.graphics_coords;
      int scale=getWorld(data+OFF_gr_scrn_zoom,8);
      int x=getWorld(data+OFF_gr_sx,8),y=getWorld(data+OFF_gr_sy,8);
      Bool changed=screenScale!=scale || screenX!=x || screenY!=y;
      screenScale=scale;
      screenX=x;
      screenY=y;
      if(flushCanvas || changed)includePixels(0,0,w,h);
      return flushCanvas || changed;
    }
    case 22:
      if((U64)a<h)GrUpdateLine64FlushCache(frame.body,screenImage,w,h-1-a);
      break;
    case 23:
      presentation.left=ClampI64(damage[0],0,w);
      presentation.top=ClampI64(damage[1],0,h);
      presentation.right=ClampI64(damage[2],0,w);
      presentation.bottom=ClampI64(damage[3],0,h);
      damage[0]=w;damage[1]=h;damage[2]=damage[3]=0;
      if(presentation.left<presentation.right && presentation.top<presentation.bottom)
        return presentation.bottom-presentation.top;
      break;
    case 24:
      if(presentation.left>=0 && presentation.right<=w &&
         presentation.left<presentation.right && presentation.top>=0 &&
         presentation.bottom<=h && presentation.top<presentation.bottom &&
         (U64)a<presentation.bottom-presentation.top)
        GrUpdateLine64(frame.body,screenImage,w,presentation.left,presentation.right,
                       presentation.bottom-1-a);
      break;
    case 25: {
      // The first copy of a row expands individual pixels. Its vertical
      // repeats can reuse the expanded row, including any black edge.
      if((U64)a>=w*h || (U64)b>=h || z<1 || z>8 || count!=w/z ||
          a%w+count>w || (U64)k>=z)break;
      U8 *dst=screenImage+b*w;
      if(k==z-1)expandZoomRow(dst,frame.body+a,count,z,w-count*z);
      else if(b)memcpy(dst,dst-w,w);
      break;
    }
    case 26:
      if((U64)a<h)memset(screenImage+a*w,0,w);
      break;
    case 27:
      if(presentation.active)includePixels(0,0,w,h);
      else fullPaint=1;
      break;
  }
  return 0;
}
static U8 *screenPixels(void) {
  int budget=fuel,fault=memoryFault,exception=exceptionPending;
  fuel=2000000;
  memoryFault=exceptionPending=0;
  presentation.active=1;
  isoRoutine("GrUpdateVGAGraphics",0,0,0,0,0,0);
  presentation.active=0;
  fuel=budget;
  memoryFault|=fault;
  exceptionPending|=exception;
  return screenScale>1?screenImage:frame.body;
}
