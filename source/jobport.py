"""Run V5.03 command queues cooperatively in the recipient's HolyC context."""


def adapt(f, s):
    if f.path == "Kernel/SerialDev/Message.HC" and f.name == "InputFilterTask":
        # A terminal is its own filter for one dispatch. No extra hardware
        # task is allocated, and only the server's input nodes are consumed.
        start = s.index("  while (TRUE)")
        stop = s.index("  Fs->next_input_filter_task->")
        s = s[: s.index("  Bool old_filter")] + s[start:stop] + "}"
        s = s.replace("JobsHndlr(old_flags);", """JobsHndlr(0);
    if(Bt(&Fs->srv_ctrl.flags,JOBCf_LOCKED))break;""")
        return s.replace("SetRFlags(old_flags);", "")
    if f.path=="Kernel/SerialDev/Message.HC" and f.name=="ScanMsg":
        return s.replace("if(!TaskValidate(task))return MSG_NULL;",
            "if(!TaskValidate(task) || Bt(&task->srv_ctrl.flags,JOBCf_LOCKED))return MSG_NULL;")
    if f.path != "Kernel/Job.HC":
        return s
    # A lock cannot be released by a different thread in the browser.
    # Non-blocking calls leave the lock and both queue links untouched.
    # The desktop bounds its task list to fewer than 64 slots.
    if f.name=="TaskRstAwaitingMsg":
        return s.replace("  do {", "  I64 left=64;\n  do {").replace(
            "while (task=task->popup_task);", "while (--left && (task=task->popup_task));")
    if f.name=="TaskMsg":
        # Walk the ISO input filter chain before allocating a message or
        # recording it. A failed post must not record a phantom key.
        a=s.index("  while (Bt(&srv->task_flags,TASKf_FILTER_INPUT)")
        b=s.index("  if(!srv){",a)
        walk=s[a:b].replace("    srv=srv->next_input_filter_task;", """  {
    if(!--left || !TaskValidate(srv=srv->next_input_filter_task))return NULL;
  }
  if(Bt(&srv->srv_ctrl.flags,JOBCf_LOCKED))return NULL;
""")
        s=s[:a]+s[s.index("  tmpc->ctrl=",b):]
        s=s.replace("macro_editor_doc && srv==Fs && srv!=sys_macro_task",
                    "macro_editor_doc && _srv==Fs && _srv!=sys_macro_task")
        s=s.replace("  tmpc=ACAlloc(sizeof(CJob));", "  I64 left=64;\n"+walk+"  tmpc=ACAlloc(sizeof(CJob));")
    if f.name in ("TaskText","TaskExe","TaskMsg","JobsHndlr","JobResScan"):
        a=s.index("while (LBts(")
        b=s.index("PAUSE",a)+len("PAUSE")
        fail={
            "TaskExe":"{JobDel(res);return NULL;}",
            "TaskText":"{JobDel(res);return NULL;}",
            "TaskMsg":"{JobDel(tmpc);return NULL;}",
            "JobsHndlr":"return cnt;",
            "JobResScan":"{if(_res)*_res=0;return FALSE;}",
        }[f.name]
        assert "JOBCf_LOCKED" in s[a:b]
        s=s[:a]+s[a:b].replace("while (LBts(","if (LBts(").replace("PAUSE",fail)+s[b:]
    if f.name=="TaskExe":
        s=s.replace("  res=ACAlloc(sizeof(CJob));", """  if(master && !Bt(&flags,JOBf_FREE_ON_COMPLETE) &&
     Bt(&master->srv_ctrl.flags,JOBCf_LOCKED))return NULL;
  res=ACAlloc(sizeof(CJob));""")
    if f.name in ("TaskText", "TaskExe"):
        s = s.replace(
            "  res=ACAlloc(sizeof(CJob));",
            """  if(!PortJobWake(srv,-1))return NULL;
  res=ACAlloc(sizeof(CJob));if(!res)return NULL;""",
        )
        s = s.replace(
            "  res->aux_str=AStrNew(data);",
            """  res->aux_str=AStrNew(data);
  if(!res->aux_str){JobDel(res);return NULL;}""",
        )
        if f.name == "TaskText":
            s = (
                s[: s.index("  task=srv->last_input_filter_task;")]
                + "  task=srv;\n"
                + s[s.index("  res->ctrl=") :]
            )
            s = s.replace(
                "QueIns(res,task->srv_ctrl.last_waiting);",
                """if(Bt(&res->flags,JOBf_HIGHEST_PRIORITY))
      QueIns(res,&task->srv_ctrl.next_waiting);
    else QueIns(res,task->srv_ctrl.last_waiting);""",
            )
            s = s.replace(
                "  return res;", "  if(res)PortJobWake(srv,0);\n  return res;"
            )
        else:
            # A JIT worker blocked in ScanMsg can receive executable jobs
            # without owning the separate command-line text filter.
            # The waiting function may return after its first key or
            # after an exit request. Refuse to strand work behind one.
            s = s.replace("if(!PortJobWake(srv,-1))return NULL;", """I64 target=PortJobWake(srv,-2-Bt(&flags,JOBf_WAKE_MASTER));
  if(!target)return NULL;
  if(target==2){
    I64 left=64;CJob *node=srv->srv_ctrl.next_waiting;
    while(node!=&srv->srv_ctrl){
      if(!--left || MSize(node)!=sizeof(CJob) || node->ctrl!=&srv->srv_ctrl ||
         node->job_code!=JOBT_EXE_STR || Bt(&node->flags,JOBf_EXIT_ON_COMPLETE))return NULL;
      node=node->next;
    }
  }""")
            i = s.index("    if (Bt(&flags,JOBf_WAKE_MASTER))")
            j = s.index("\n  }\n  POPFD", i)
            s = s[:i] + "    PortJobWake(srv,Bt(&res->flags,JOBf_WAKE_MASTER));" + s[j:]
    if f.name == "JobRunOne":
        # Both the synchronous dispatch and the new task use logical
        # Wasm function IDs. The callback may come from the submitting JIT.
        s = s.replace(
            "(*tmpc->addr)(tmpc->fun_arg)", "PortJobCall(tmpc->addr,tmpc->fun_arg)"
        )
        s = (
            s.replace(",old_flags=GetRFlags", "")
            .replace("SetRFlags(run_flags);", "")
            .replace("SetRFlags(old_flags);", "")
        )
        s = s.replace("sys_focus_task=master;", "WinFocus(master);")
        s = s.replace(
            "if (master=tmpc->master_task)",
            "if ((master=tmpc->master_task) && TaskValidate(master))",
        )
        s = s.replace(
            "  }\n  return res;",
            "    else if(!TaskValidate(master))JobDel(tmpc);\n  }\n  return res;",
        )
        # Check the destination before removing the request. If the
        # callback itself takes a lock, retain it on completion.
        s=s.replace("  if (Bt(&flags,JOBf_EXIT_ON_COMPLETE))", """  Bool held;
  master=tmpc->master_task;
  if(master && !Bt(&flags,JOBf_FREE_ON_COMPLETE) && TaskValidate(master) &&
     &master->srv_ctrl!=ctrl && Bt(&master->srv_ctrl.flags,JOBCf_LOCKED))
    return JOB_DONE;
  if (Bt(&flags,JOBf_EXIT_ON_COMPLETE))""")
        for name in ("master->srv_ctrl.flags","ctrl->flags"):
            marker="while (LBts(&"+name+",JOBCf_LOCKED))"
            a=s.index(marker)
            b=s.index("QueIns(tmpc,",a)
            s=s[:a]+"held=LBts(&"+name+",JOBCf_LOCKED);\n      "+s[b:]
            unlock="LBtr(&"+name+",JOBCf_LOCKED);"
            tail=s[s.index("QueIns(tmpc,",a):]
            s=s[:-len(tail)]+tail.replace(unlock,"if(!held)"+unlock,1)
    if f.name == "JobsHndlr":
        s = s.replace(",old_flags=GetRFlags", "").replace("SetRFlags(old_flags);", "")
        s = s.replace(
            "  if (!task) task=Fs;",
            """  if (!task) task=Fs;
  if (task!=Fs) return PortJobWake(task,1);""",
        )
    # TaskEnd deletes outstanding requests before releasing a worker.
    # A waiting master can resume after this, or after another reader
    # consumed the result. Check the allocation before reading its flags.
    if f.name == "JobResScan":
        s = s.replace("  if (!rqst || Bt(", """  if(rqst && MSize(rqst)!=sizeof(CJob)){if(_res)*_res=0;return FALSE;}
  if (!rqst || Bt(""")
    if f.name == "JobResGet":
        s = s.replace("while (!Bt(&rqst->flags,JOBf_DONE))",
            "while (MSize(rqst)==sizeof(CJob) && !Bt(&rqst->flags,JOBf_DONE))")
        s = s.replace("  if (!rqst) {", "  PortJobWake(NULL,2);\n  if (!rqst) {")
    if f.name == "Adam":
        s = s.replace("JobsHndlr(GetRFlags);", "JobsHndlr(0);")
        s = s.replace(
            "  JobResScan(tmpc,&res);",
            "  if(!tmpc){Free(buf);return 0;}\n  JobResScan(tmpc,&res);",
        )
    return s
