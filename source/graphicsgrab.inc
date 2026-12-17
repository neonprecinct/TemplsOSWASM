
enum { GX_SCF_CTRL=1024,
       GX_WIF_FOCUS_TASK_GRAB_SCROLL=33554432 };
static I64 gxGrabStart(U64 pos,U64 scroll){return pos-scroll;}
static I64 gxGrabMove(U64 pos,U64 origin){return (pos-origin)&~7;}
