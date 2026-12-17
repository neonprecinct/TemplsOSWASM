"""V5.03 task setup on a single cooperative WebAssembly execution thread."""


def adapt(f, s):
    if f.path == "Kernel/Sched.HC" and f.name in ("TaskQueIns", "TaskQueRem"):
        # First let the actual V5.03 queue operation update the CTask
        # links. Only the browser's pending wake state needs publishing.
        add=f.name=="TaskQueIns"
        done="task->next_task=pred;" if add else "next->last_task=last;"
        assert s.count(done)==1
        return s.replace(done,done+"\n  PortJobWake(task,"+("8" if add else "9")+");")
    if f.path == "Kernel/KTask.HC" and f.name == "TaskEnd":
        # A returning or cancelled worker first redirects to its end
        # callback. The scheduler resumes its Wasm continuation as needed.
        # Only final retirement may release the task's guest-owned locks
        # and jobs. The event loop unlinks and recycles the fixed slot.
        declarations = s[s.index("  CTask *task=Fs"):s.index("  if (task==sys_task")]
        redirect = s[s.index("  if (task->task_end_cb)"):s.index("  if (task->parent_task")]
        release = s[s.index("  DrvsRelease;"):s.index("  tmpt1=")]
        queues = s[s.index("  JobQueDel("):s.index("  if (IsRaw)")]
        for link in ("next_waiting", "next_done"):
            # A worker may be stopped before TaskInit builds its rings.
            queues = queues.replace("  JobQueDel(&task->srv_ctrl."+link+");",
                                    "  if(task->srv_ctrl."+link+")JobQueDel(&task->srv_ctrl."+link+");")
        return ("{\n" + declarations + """  I64 phase=PortJobWake(task,7);
  if(phase==1){
""" + redirect + """    return 0;
  }
  if(phase!=2)return 0;
""" + release + queues + "  return task;\n}")
    if f.path == "Adam/ASnd.HC":
        if f.name in ("Noise", "Sweep"):
            # Attach cleanup before returning. A caller can kill a queued
            # sound effect even before its first browser alarm.
            s = s.replace(
                "  CSoundEffectFrame *ns;", "  CTask *worker; CSoundEffectFrame *ns;"
            )
            s = s.replace(
                '    return Spawn(&SoundEffectTask,ns,"Noise",,Fs);',
                """    worker=Spawn(&SoundEffectTask,ns,"Noise",,Fs);
    if(!worker){Free(ns);music.mute--;return NULL;}
    FramePtrAdd("CSoundEffectFrame",ns,worker);
    worker->task_end_cb=&SoundEffectEndTaskCB;
    return worker;""",
            )
        if f.name == "SoundEffectTask":
            s = s.replace(
                '  FramePtrAdd("CSoundEffectFrame",ns);',
                '  if(!FramePtr("CSoundEffectFrame"))FramePtrAdd("CSoundEffectFrame",ns);',
            )
    if f.path == "Kernel/MultiProc.HC":
        if f.name == "MPNMInt":
            # V5.03 installs _SYS_HLT at I_NMI. A secondary worker has
            # no instruction stream to halt. Retire it and its children
            # through TaskEnd, including the waiting and completed jobs.
            return s[:s.index("  *(dev.")]+"""  if(!PortJobWake(NULL,11))throw('MultCore');
}"""
        if f.name == "MPHalt":
            # Withdraw the lane before any termination hooks can submit
            # new work. TaskEnd returns synchronously, so omit Busy.
            return s[:s.index("  Busy(")].replace("mp_cnt=1;",
                "if(!PortJobWake(NULL,13))throw('MultCore');")+"}"
        if f.name == "Core0StartMP":
            # Use dedicated CCPU storage instead of an AP bootstrap.
            # MPHalt also deletes the two job queues via TaskEnd.
            setup=s[s.index("  CTask *task;"):s.index("  CAP16BitInit")]
            setup+=s[s.index("  CCPU *c;"):s.index("  CRAXRBCRCXRDX")]
            clear=next(l for l in s.splitlines(True) if "MemSet(&cpu_structs[1]" in l)
            spawn=s[s.index("  if (my_mp_cnt>MP_PROCESSORS_NUM)"):s.index("    task->rflags=")]
            init=next(l for l in s.splitlines() if "CPUStructInit(i," in l)
            return s[:s.index("  CTask *task;")]+setup+"""  my_mp_cnt=PortJobWake(NULL,12);
  if(!my_mp_cnt)throw('MultCore');
  if(mp_cnt>1)MPHalt;
""" + clear.replace("MP_PROCESSORS_NUM","my_mp_cnt") + spawn + """    if(!task)return;
""" + init + """
    if(!PortJobWake(task,10)){
      Kill(task);
      throw('MultCore');
    }
    PortJobWake(task,3);
    if(!Bt(&cpu_structs[i].seth_task->task_flags,TASKf_AWAITING_MSG)){
      MPHalt;
      throw('MultCore');
    }
  }
}"""
        if f.name == "CoreAPSethInit":
            # Preserve the interrupted Wasm handle in a real per-CPU
            # continuation stack across nested submissions. An external
            # reservation prevents a first visit, never a nested job.
            init=next(line for line in s.splitlines() if line.strip()=="MPAPICInit;")
            return """{
  if(Gs->seth_task!=Fs || IsSuspended(Fs))return 0;
  if(!Gs->startup_rip){
""" + init + """
  }
  CTSS *tss=Gs->tss;
  if(Gs->startup_rip!=&CoreAPSethTask || MSize(tss)!=sizeof(CTSS) ||
     tss->tr!=Gs->tr || MSize(tss->st0)!=32*sizeof(I64))return 0;
  I64 end=tss->st0(U8 *)+MSize(tss->st0),served=0;
  if(tss->rsp0<=tss->st0 || tss->rsp0>end || (tss->rsp0&7))return 0;
  if(tss->rsp0==end){
    if(Bt(&Gs->cpu_flags,2))return 0;
    TSSBusy(Gs->tr,ON);
  }
  I64 *slot=tss->rsp0-8;
  tss->rsp0=slot;
  *slot=Fs->rip;
  Fs->rip=Gs->startup_rip;
  I64 (*step)()=Fs->rip;
  try {
    served=step();
  } catch {
    Fs->rip=*slot;
    tss->rsp0=slot+1;
    if(tss->rsp0==end)TSSBusy(Gs->tr,OFF);
    return 0;
  }
  Fs->rip=*slot;
  tss->rsp0=slot+1;
  if(tss->rsp0==end)TSSBusy(Gs->tr,OFF);
  return served;
}"""
        if f.name == "CoreAPSethTask":
            # Each Seth task owns a queue. One visit drains runnable calls
            # and returns to the submitter at the original idle Yield.
            # Clearing idle moves to the next visit, just before dispatch.
            # Text and command nodes stay queued for their own handlers.
            acquire = s[s.index("      while (LBts"):s.index("    } while (ctrl->")]
            resume = s[s.index("    LBtr(&Fs->task_flags,TASKf_IDLE);"):].splitlines()[0]
            return (s[:s.index("  CJobCtrl *ctrl=")] + """  if(Fs!=Gs->seth_task)return PortJobWake(Gs->seth_task,3);
  if(IsSuspended(Fs))return 0;
  I64 served=0;
  CJob *job;
  CJobCtrl *done;
""" + s[s.index("  CJobCtrl *ctrl="):s.index("  while (TRUE)")]
                + s[s.index("    do {"):s.index("      do PAUSE")]
                + acquire.replace("while (LBts","if (LBts").replace("));","))return served;")
                + """      job=ctrl->next_waiting;
      if(job==ctrl)break;
      if(MSize(job)!=sizeof(CJob) || job->ctrl!=ctrl || job->last!=ctrl ||
         (job->next!=ctrl && MSize(job->next)!=sizeof(CJob)) ||
         job->next->last!=job || (job->master_task && !TaskValidate(job->master_task)) ||
         Bt(&job->flags,JOBf_DONE) || Bt(&job->flags,JOBf_DISPATCHED) ||
         (job->job_code!=JOBT_CALL && job->job_code!=JOBT_SPAWN_TASK) ||
         !PortJobWake(job->addr,5+(job->job_code==JOBT_SPAWN_TASK))){
        LBtr(&ctrl->flags,JOBCf_LOCKED);
        return served;
      }
      if(!Bt(&job->flags,JOBf_FREE_ON_COMPLETE)){
        done=ctrl;
        if(job->master_task)done=&job->master_task->srv_ctrl;
        if((done!=ctrl && Bt(&done->flags,JOBCf_LOCKED)) ||
           (done->last_done!=&done->next_done && MSize(done->last_done)!=sizeof(CJob)) ||
           done->last_done->next!=&done->next_done){
          LBtr(&ctrl->flags,JOBCf_LOCKED);
          return served;
        }
      }
      LBtr(&Fs->task_flags,TASKf_AWAITING_MSG);
  """ + resume + """
      served++;
""" + s[s.index("    } while (ctrl->"):s.index("    Yield;")].replace("GetRFlags","0")
                + "  return served;\n}")
        if f.name == "JobQue":
            # The addressed queue belongs to Adam or Seth. It
            # must invoke its callback before the JIT instance
            # submitting it can be replaced by another command.
            s = s.replace(
                "  tmpc=ACAlloc(sizeof(CJob));",
                """  if(job_code!=JOBT_CALL && job_code!=JOBT_SPAWN_TASK)return NULL;
  seth=cpu_structs[target_cpu].seth_task;
  if(!TaskValidate(seth) || IsSuspended(seth) ||
     Bt(&flags,JOBf_DONE) || Bt(&flags,JOBf_DISPATCHED) ||
     !PortJobWake(fp_addr,5+(job_code==JOBT_SPAWN_TASK)))return NULL;
  ctrl=&seth->srv_ctrl;
  if(ctrl->next_waiting!=ctrl)PortJobWake(seth,3);
  if(ctrl->next_waiting!=ctrl || ctrl->last_waiting!=ctrl)return NULL;
  tmpc=ACAlloc(sizeof(CJob));
  if(!tmpc)return NULL;""",
            )
            s = (
                s[: s.index("  while (LBts(&ctrl->flags")]
                + """  if(LBts(&ctrl->flags,JOBCf_LOCKED)){JobDel(tmpc);return NULL;}
  Bool waiting=LBtr(&seth->task_flags,TASKf_AWAITING_MSG);
"""
                + s[s.index("  QueIns(tmpc,ctrl->last_waiting);") :]
            )
            s = s.replace("  tmpc->job_code=job_code;", """  if(aux_str && !tmpc->aux_str){JobDel(tmpc);return NULL;}
  tmpc->job_code=job_code;""")
            s = s.replace("  return tmpc;", """  I64 ran=0,error=0;
  Bool failed=FALSE;
  try {
    ran=PortJobWake(seth,3);
  } catch {
    error=Fs->except_ch;
    Fs->catch_except=failed=TRUE;
  }
  if(!ran){
    if(ctrl->next_waiting==tmpc && !LBts(&ctrl->flags,JOBCf_LOCKED)){
      QueRem(tmpc);
      if(waiting)LBts(&seth->task_flags,TASKf_AWAITING_MSG);
      LBtr(&ctrl->flags,JOBCf_LOCKED);
      JobDel(tmpc);
    }
    if(failed)throw(error);
    return NULL;
  }
  if(Fs==seth){
    LBtr(&Fs->task_flags,TASKf_IDLE);
    LBtr(&Fs->task_flags,TASKf_AWAITING_MSG);
  }
  return tmpc;""")
        if f.name == "SpawnQue":
            # SpawnQue must retain its ticket until it extracts the child.
            s = s.replace("  CJob *tmpc=JobQue(", """  flags&=~(1<<JOBf_FREE_ON_COMPLETE);
  CJob *tmpc=JobQue(""")
            s = s.replace(
                "  while (!Bt(&tmpc->flags,JOBf_DONE)) {",
                "  if(!tmpc)return NULL;\n  while (!Bt(&tmpc->flags,JOBf_DONE)) {",
            )
            s = s.replace(
                "  while (LBts(&ctrl->flags,JOBCf_LOCKED))\n    Yield;",
                "  LBts(&ctrl->flags,JOBCf_LOCKED);",
            )
            # PortJobWake already finished the synchronized handoff.
            s = (
                s[: s.index("  while (!Bt(&tmpc->flags,JOBf_DONE)) {")]
                + "  if(!Bt(&tmpc->flags,JOBf_DONE))return NULL;\n"
                + s[s.index("  LBtr(&Fs->task_flags,TASKf_IDLE);") :]
            )
    if f.path == "Kernel/KTask.HC":
        if f.name == "TaskInit":
            # All slots have initialized page heaps. Each Wasm activation
            # receives a native stack and a separate continuation store.
            s = (
                s[: s.index("  CTaskStk *tmps;")]
                + """  if(!PortTaskHash(task))return 0;
"""
                + s[s.index("  task->addr=") :]
            )
            s = s.replace("  task->rflags=RFLAGG_NORMAL;\n", "")
            s = (
                s[: s.index("  task->fpu_mmx=")]
                + "  task->hash_table=PortTaskHash(task);\n"
                + s[s.index("  task->text_attr") :]
            )
            s = s.replace("DrvTextAttrGet(':')", "0x90")
            s = (
                s[: s.index("  if (blkdev.home_dir)")]
                + '  task->cur_dir=StrNew("/Home",task);\n'
                + s[s.index("  Seed(,task);") :]
            )
        if f.name == "Spawn":
            s = s[: s.index("  task=CAlloc(")] + """  if(!parent)parent=Gs->seth_task;
  if(!TaskValidate(parent))return NULL;
  task=PortTaskReserve(fp_start_addr,parent,stk_size);
  if(!task)return NULL;
""" + s[s.index("  task->task_signature=") :]
            s = s.replace("  if (!parent) parent=Gs->seth_task;\n", "")
            s = s[: s.index("  task->gs=")] + """  TaskInit(task,stk_size);
  if(parent->hash_table)task->hash_table->next=parent->hash_table;
  MemCpy(task->task_name,task_name,MinI64(StrLen(task_name),TASK_NAME_LEN-1));
""" + s[s.index("  StrCpy(task->task_title") :]
            s = s.replace(
                "  return task;",
                "  PortTaskStart(task,fp_start_addr,data,flags);\n  return task;",
            )
    return s
