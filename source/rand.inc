#define LIN_CONGRUE_A	6364136223846793005
#define LIN_CONGRUE_C	1442695040888963407

I16 RandI16()
{//Random I16.
  U64 res=taskRandomRead(Fs);
  res=(LIN_CONGRUE_A*res^((res&0xFFFFFFFF0000)>>16))+LIN_CONGRUE_C;
  if (!taskRandomMode(Fs,14,0))
    res^=GetTSC;
  taskRandomWrite(Fs,res);
  return res;
}

U16 RandU16()
{//Random U16.
  U64 res=taskRandomRead(Fs);
  res=(LIN_CONGRUE_A*res^((res&0xFFFFFFFF0000)>>16))+LIN_CONGRUE_C;
  if (!taskRandomMode(Fs,14,0))
    res^=GetTSC;
  taskRandomWrite(Fs,res);
  return res;
}

I32 RandI32()
{//Random I32.
  U64 res=taskRandomRead(Fs);
  res=(LIN_CONGRUE_A*res^((res&0xFFFFFFFF0000)>>16))+LIN_CONGRUE_C;
  if (!taskRandomMode(Fs,14,0))
    res^=GetTSC;
  taskRandomWrite(Fs,res);
  return res;
}

U32 RandU32()
{//Random U32.
  U64 res=taskRandomRead(Fs);
  res=(LIN_CONGRUE_A*res^((res&0xFFFFFFFF0000)>>16))+LIN_CONGRUE_C;
  if (!taskRandomMode(Fs,14,0))
    res^=GetTSC;
  taskRandomWrite(Fs,res);
  return res;
}

I64 RandI64()
{//Random I64.
  U64 res=taskRandomRead(Fs);
  res=(LIN_CONGRUE_A*res^((res&0xFFFFFFFF0000)>>16))+LIN_CONGRUE_C;
  if (!taskRandomMode(Fs,14,0))
    res^=GetTSC;
  taskRandomWrite(Fs,res);
  return res;
}

U64 RandU64()
{//Random U64.
  U64 res=taskRandomRead(Fs);
  res=(LIN_CONGRUE_A*res^((res&0xFFFFFFFF0000)>>16))+LIN_CONGRUE_C;
  if (!taskRandomMode(Fs,14,0))
    res^=GetTSC;
  taskRandomWrite(Fs,res);
  return res;
}

F64 Rand()
{//Random F64.
  U64 res=taskRandomRead(Fs);
  res=(LIN_CONGRUE_A*res^((res&0xFFFFFFFF0000)>>16))+LIN_CONGRUE_C;
  if (!taskRandomMode(Fs,14,0))
    res^=GetTSC;
  taskRandomWrite(Fs,res);
  return (res&0x3FFFFFFFFFFFFFFF)/ToF64(0x4000000000000000);
}

I64 Seed(I64 seed,CTask *task)
{//Set $LK,"Rand",A="MN:Rand"$() seed. Zero for timer-based.
  if (!task) task=Fs;
  if (seed) {
    taskRandomMode(task,14,1);
    return taskRandomWrite(task,seed);
  } else {
    taskRandomMode(task,14,-1);
    return taskRandomWrite(task,taskRandomRead(task)^GetTSC);
  }
}
