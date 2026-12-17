U8 blkdev_text_attr[BDT_TYPES_NUM]={BLACK,LTCYAN,WHITE,LTGREEN,LTRED,LTBLUE};
U8 drv_text_attr[3]={BLACK,BLUE,RED};

U8 DrvTextAttrGet(U8 drv_let)
{//Get color of drive.
  drv_let=drv_let==':'?'T':drv_let;
  if ('A'<=drv_let&&drv_let<='Z')
    return blkdev_text_attr[5]<<4|
	  drv_text_attr[drv_let%sizeof(drv_text_attr)];
  else
    return (BLACK<<4)|WHITE;
}

void InitTaskWindow(CTask *task){  task->text_attr	=(WHITE<<4)+BLUE;
  task->border_src	=BDS_CONST;
  task->border_attr	=DrvTextAttrGet(':');
  task->title_src	=TTS_CONST;
  task->win_left	=1;
  task->win_right	=text.cols-2;
  task->win_top		=13;
  task->win_bottom	=text.rows-2;

}