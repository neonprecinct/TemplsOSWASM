"""Extract the V5.03 dynamic text and file execution paths.

For RunFile the final call is appended by the Wasm emitter before validation.
The target compiler can then call the final procedure directly by index.
"""

import json


def nested_generate():
    pp = fn("Compiler/CMain", "ExePrint")
    launch = fn("Compiler/CMain", "ExeFile")
    last = fn("Compiler/CMain", "RunFile")

    def adapt(text, head):
        return head + text[text.index("{") :]

    pp = adapt(pp, "static I64 nestedPrint(U8 *fmt,I64 argc,I64 *argv)\n")
    pp = pp.replace("ExePutS(buf)", "buf ? nestedCompile((char *)buf,0,-1,NULL) : 0")
    launch = adapt(
        launch, "static I64 nestedFile(char *name, char *ext,int argc,I64 *argv)\n"
    )
    launch = launch[: launch.index("  U8 *name2=")] + """  char name2[512];
  if(!validSourceName(name))return 0;
  ExtDft(name2,name,ext);
  char st[544];
  putInclude(st,name2);
""" + launch[launch.index("  res=ExePutS") :]
    launch = (
        launch.replace("ExePutS(st,name,ccf_flags)", "nestedCompile(st,1,argc,argv)")
        .replace("  Free(st);\n", "")
        .replace("  Free(name2);\n", "")
    )
    last = adapt(last, "static I64 nestedRun(char*name,I64 argc,I64*argv)\n")
    last = last.replace(
        "  ExeFile(name,ccf_flags);\n  return LastFun(argc,argv);",
        '  return nestedFile(name,"HC.Z",argc,argv);',
    )
    entry = adapt(
        fn("Kernel/KTask", "SrvCmdLine"), "static void SrvCmdLine(I64 dummy)\n"
    )
    entry = entry.replace("no_warn dummy;", "(void)dummy;")
    entry = entry.replace('CallExtStr("SrvStartUp");', "SrvStartUp();")
    entry = entry.replace("  SrvTaskCont;", "  Fs->waiting=1;")
    save("srvstart", entry)
    stream = []
    for name in ["InStr", "XTalkStr", "XTalkStrWait"]:
        text = fn("Kernel/Job", name)
        head = (
            "static void nested"
            + name
            + "("
            + ("" if name == "InStr" else "CTask *task,")
            + "U8 *fmt,I64 argc,I64 *argv)\n"
        )
        text = adapt(text, head)
        text = text[
            : text.index("  if (Bt(") if name == "InStr" else text.index("  TaskText(")
        ] + (
            "  if(buf)submitProgram("
            + ("Fs" if name == "InStr" else "task")
            + ",(char*)buf,"
            + ("1" if name == "XTalkStrWait" else "0")
            + ");\n  Free(buf);\n}\n"
        )
        stream.append(text)
    # In place of the two TaskExe paths the browser either posts the source
    # or runs it now under a child compiler activation. The job queue retains
    # a copy of the text so it survives the end of the calling module.
    popup = adapt(
        fn("Kernel/Job", "PopUp"),
        "static I64 nestedPopUp(U8 *buf,CTask *parent,U8 *_pu_task)\n",
    )
    popup = popup.replace(
        "  CJob *tmpc;",
        "  if (!buf || !*buf || memoryFault || Fs==&program || jitDepth+1>=COMPILER_LEVELS) return 0;",
    )
    popup = popup.replace(
        'Spawn(&SrvCmdLine,NULL,"Servant",,parent);',
        "spawnServant(parent);if(!task)return 0;",
    )
    popup = popup.replace(
        "    TaskExe(task,parent,buf,1<<JOBf_EXIT_ON_COMPLETE|1<<JOBf_FREE_ON_COMPLETE);",
        "    if(!queueServant(task,(char*)buf)){closeTerminal(task);return 0;}",
    )
    popup = popup.replace(
        "    tmpc=TaskExe(task,parent,buf,1<<JOBf_WAKE_MASTER|1<<JOBf_FOCUS_MASTER);",
        "",
    )
    popup = popup.replace("*_pu_task=task;", "putWorld(_pu_task,taskPtr(task),8);")
    popup = popup.replace("*_pu_task=NULL;", "putWorld(_pu_task,0,8);")
    popup = popup.replace(
        "Fs->popup_task=task;",
        "putWorld(guestTask()+OFF_tasks_popup_task,taskPtr(task),8);",
    )
    popup = popup.replace(
        "Fs->popup_task=NULL;", "putWorld(guestTask()+OFF_tasks_popup_task,0,8);"
    )
    popup = popup.replace("JobResScan(tmpc,&res);", "res=runServant(task,(char*)buf);")
    popup = popup.replace("Kill(task);", "closeTerminal(task);")
    popup_print = adapt(
        fn("Kernel/Job", "PopUpPrint"),
        "static I64 nestedPopUpPrint(U8 *fmt,I64 argc,I64 *argv)\n",
    )
    popup_print = popup_print.replace("PopUp(buf,Fs)", "nestedPopUp(buf,Fs,NULL)")
    save("nested", "\n".join([pp, launch, last, popup, popup_print] + stream) + "\n")
    Path("nested-ports.json").write_text(
        json.dumps(
            {
                "Compiler/CMain": "ExePrint ExeFile RunFile",
                "Kernel/Job": "InStr XTalkStr XTalkStrWait PopUp PopUpPrint",
                "Kernel/KTask": "SrvCmdLine",
            },
            indent=2,
        )
        + "\n"
    )


nested_generate()
