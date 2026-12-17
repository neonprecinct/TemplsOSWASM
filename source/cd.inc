static int resolveDrivePath(CDrv *dv,char*new_cur_dir,char*path,int create){
 if(StrLen(path)>510)return 0;
 if(match(path,"T:")||match(path,"::"))path+=2;
 char chg_to_buf[512],buf[512];StrCpy(chg_to_buf,path);
 if(!Fs->dir[0]||*path=='/')StrCpy(new_cur_dir,"/");
 else StrCpy(new_cur_dir,Fs->dir+2);
 int res=1;I64 cur_dir_clus;
  while (*chg_to_buf && res) {
    StrFirstRem(chg_to_buf,"/",buf);
    if (!*buf)
      StrCpy(new_cur_dir,"/");
    else if (!!equal(buf,"..")) {
      StrLastRem(new_cur_dir,"/",NULL);
      if (!*new_cur_dir)
	StrCpy(new_cur_dir,"/");
    } else if (!!equal(buf,"~")) {

      StrCpy(new_cur_dir,"/Home");
    } else if (StrCmp((U8*)buf,(U8*)".") && *buf) {
      cur_dir_clus=diskDirectory(dv,new_cur_dir);
      if(!cur_dir_clus||StrLen(new_cur_dir)+StrLen(buf)+2>=256)return FALSE;
      res=RedSeaCd(dv,(U8*)buf,cur_dir_clus);
      if(!res && create && StrLen(buf)<=37 && !StrFirstOcc(buf,":*?;")){
        dv->dir=cur_dir_clus;
        if(canWrite(dv,(U8*)buf) && (!*slot->name || slot->attr&256))
          res=RedSeaMkDir(dv,(U8*)new_cur_dir,(U8*)buf,60);
      }
      if(res){
        if(!equal(new_cur_dir,"/"))StrCpy(new_cur_dir+StrLen(new_cur_dir),"/");
        StrCpy(new_cur_dir+StrLen(new_cur_dir),buf);
      }
    }
  }
  return res;
}
