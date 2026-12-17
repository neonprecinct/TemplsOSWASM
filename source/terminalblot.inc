
static void terminalBlot(CTask *win_task, Picture *img) {
  CDC *dc=&frame;
  I64 x=img->x*FONT_WIDTH+img->left, y=img->y*FONT_HEIGHT+img->top;
  I64 i,j,k,w1,h1,w2,h2;
  U16 win_z_num=windowRank[win_task-tasks], *win_z_buf_ptr;
  U8 c,color_mask;
  if (x<0)
    w1=-x;
  else
    w1=0;
  if (y<0)
    h1=-y;
  else
    h1=0;
  w2=img->w;
  h2=img->h;

    x+=win_task->pix_left;
    y+=win_task->pix_top;
    if (x+w1<0) w1=-x;
    if (x+w2>win_task->pix_right+1)
      w2=win_task->pix_right+1-x;

    if (y+h1<0) h1=-y;
    if (y+h2>win_task->pix_bottom+1)
      h2=win_task->pix_bottom+1-y;
  if (x+w2>(TEXT_COLS*FONT_WIDTH))
    w2=(TEXT_COLS*FONT_WIDTH)-x;
  if (y+h2>(TEXT_ROWS*FONT_HEIGHT))
    h2=(TEXT_ROWS*FONT_HEIGHT)-y;

  if(w1>=w2 || h1>=h2)return;
  if(!pictureDamage(win_z_num,x+w1,y+h1,x+w2,y+h2))return;
  if(img->mesh)personalRotate(img);
  k=h1*img->w;
    for (j=h1;j<h2;j++) {
              win_z_buf_ptr=windowOwners+((j+y)/FONT_HEIGHT*TEXT_COLS+(w1+x)/FONT_WIDTH);
	      if (win_z_num>=*win_z_buf_ptr++)
		color_mask=TRUE;
	      else
		color_mask=FALSE;
	      for (i=w1;i<w2;) {
		if (color_mask) {
		  c=img->body[k+i];
		  if (c!=PICTURE_TRANSPARENT) {
		    dc->body[(y+j)*dc->width_internal+x+i]=c&15;
		  }
		}
		if (!((++i+x) &7) && i<w2) {
		  if (win_z_num>=*win_z_buf_ptr++)
		    color_mask=TRUE;
		  else
		    color_mask=FALSE;
		}
	      }
	
      k+=img->w;
    }
}
