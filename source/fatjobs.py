"""V5.03 FAT32 as isolated data images. Neither procedure mutates a drive."""

FMT = "Kernel/BlkDev/DskFmt.HC"
FAT = "Kernel/BlkDev/FileSysFAT.HC"


def adapt(f,s):
    if f.path==FMT and f.name=="DrvTypeSet":
        # The browser has no partition table to scan or write. Give the
        # caller an owned sector describing just the isolated data volume.
        # Primary partition 0 is the only partition. Never mark it active.
        pick=s[s.index("	for (i=0;i<4;i++)"):s.index("		mbr.p[i].active")]
        pick=pick.replace("mbr.p","mbr->p").replace("throw('Drv');","Free(mbr);return NULL;")
        pick=pick.replace("if (cur_type==5 || cur_type==15)\n	      j=i;\n	    else {","")
        return r'''{
  I64 i,drv_num,cur_type;
  CMasterBoot *mbr;
  CBlkDev *bd;
  drv_let=ToUpper(drv_let);
  if(drv_let!='A' || !PortRAMReady(Let2Drv(drv_let,FALSE)))return NULL;
  bd=Let2BlkDev(drv_let,FALSE);
  if(!bd)return NULL;
  mbr=CAlloc(BLK_SIZE);
  if(!mbr)return NULL;
  mbr->signature=0xAA55;
  mbr->p[0].type=MBR_PT_REDSEA;
  mbr->p[0].offset=2048;
  mbr->p[0].size=131072-mbr->p[0].offset;
''' +s[s.index("  drv_num="):s.index("  switch (bd->type)")] +pick+'''                return mbr;
              }
          }
        }
  Free(mbr);return NULL;
}'''
    if f.path==FAT and f.name=="FAT32Fmt":
        # Preserve the V5.03 geometry, metadata and quick/full erase
        # calculation. Both work on freshly zeroed memory. Reserved code
        # and initial branch bytes remain zero. Mirror the BPB and FSInfo.
        fields=s[s.index("    br->oem_name"):s.index("    BlkWriteZero(")]
        fields=fields.replace("dv->size","mbr->p[0].size")
        fields=fields.replace("\x1f"," ").replace("br->oem_name[0](I64)='MSWIN4.1';",
                            'MemCpy(br->oem_name,"MSWIN4.1",8);')
        fields=fields.replace("br->fat_name[0](I64)='FAT32   ';",
                            'MemCpy(br->fat_name,"FAT32   ",8);')
        return (s[:s.index("  CDrv *dv=")] + r'''  CMasterBoot *mbr=NULL;
  U8 *result=NULL;
  I64 i,l;
  if(!br||!fis)goto done;
  mbr=DrvTypeSet(drv_let,FSt_FAT32);
  if(!mbr)goto done;
  br->hidden_sects=mbr->p[0].offset;
  br->backup_boot_sect=6;
  br->sects_per_track=32;
  br->num_heads=64;
''' +fields +r'''  result=PortFATImage(mbr,br,fis,i);
done:
  Free(mbr);
''' +s[s.index("  Free(br);"):-1]+'  return result;\n}')
    return s


def lower(fn,save):
    # A new FAT has no holes. Specialize both original allocation loops
    # to increasing clusters in a linear image and mirror each next link.
    file=FAT[:-3]
    alloc=fn(file,"FAT32AllocContiguousClus")
    pieces=[]
    for i in (0,1):
        p=alloc.index("	  DrvFATBlkSet(dv,first+i,"+str(i)+");")
        loop=alloc[alloc.rindex("	for (i=0;",0,p):alloc.index("	  LBts(",p)]+"  }\n"
        loop=loop.replace("	  DrvFATBlkSet(dv,first+i,"+str(i)+");\n","")
        pieces.append(loop.replace("dv->cur_fat_blk[(first+i)&(BLK_SIZE/4-1)]",
                                   f"image->fat[{i}][first+i]"))
    checksum=fn(file,"FATNameXSum").replace("I64 FATNameXSum","static I64 fatXSum")
    checksum=checksum.replace("res.u8[0]=0x80+res>>1+*src++;","res=(U8)(0x80+(res>>1)+*src++);")
    checksum=checksum.replace("res.u8[0]=res>>1+*src++;","res=(U8)((res>>1)+*src++);")
    date=fn(file,"CDate2Dos").replace("U0 CDate2Dos","static void fatDate")
    date=date.replace("*d=ds.day_of_mon+(ds.mon+(ds.year-1980)<<4)<<5;",
         """if(ds.year<1980 || ds.year>2107){*t=0;*d=33;return;}
  *d=ds.day_of_mon+((ds.mon+((ds.year-1980)<<4))<<5);""")
    date=date.replace("*t=ds.sec>>1+(ds.min+ds.hour<<6)<<5;",
                      "*t=(ds.sec>>1)+((ds.min+(ds.hour<<6))<<5);")
    save("fatcopy","""static int fatReserve(FatImage *image,int cnt) {
  int first=image->next,i;
  if(cnt<=0 || cnt>image->end-first)return 0;
"""+"".join(pieces)+"""  image->next+=cnt;
  return first;
}
"""+checksum+"\n"+date)
