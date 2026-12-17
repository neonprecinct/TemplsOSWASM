"""V5.03 context reports and instruction formatting for the page target."""
import re

# Sixteen actual 64-bit CTask fields. No saved CPU register file exists.
FIELDS = ("addr","task_num","wake_jiffy","parent_task","code_heap","data_heap",
          "cur_dv","cur_dir","hash_table","put_doc","display_doc","border_doc",
          "win_left","win_top","win_width","win_height")

def adapt(f,s):
    if f.path=="Compiler/UAsm.HC" and f.name=="Ui":
        # Linked HolyC handles, the current compilation's JIT handles and
        # validated prompt CHashFun records can start a listing. Branch operands denote Wasm label
        # depths, so _jmp_dst has no flat target address to report.
        return (s[:s.index("  I64 i,disp")] + """  if(!buf || !_rip)return;
""" + s[s.index("  if (_jmp_dst)"):s.index("  if (seg_size==16)")] +
                """  if(seg_size!=64 || !PortWasmLine(buf,_rip,just_ins))*buf=0;
}""")
    if f.path!="Kernel/KDbg.HC":
        return s
    if f.name=="TaskRegAddr":
        s=s.replace("  switch (reg_num)", "  if(!TaskValidate(task))return NULL;\n  switch (reg_num)")
        cases=iter(enumerate(FIELDS))
        def field(_):
            i,key=next(cases)
            return f"case {i}: return &task->{key};"
        s,n=re.subn(r"case \w+\s*: return &task->\w+;", field, s)
        assert n==len(FIELDS)
        return s
    if f.name not in ("RawDr","Dr"):
        return s
    raw=f.name=="RawDr"
    labels="    switch(i){\n"+"".join(f'      case {i}: label="{k}";break;\n'
                                     for i,k in enumerate(FIELDS))+"    }\n"
    body=s[:s.index("  for (i=0;i<16;i++)")].replace("//Dump regs","//Dump the task's portable context")
    body=body.replace("  Bool old_raw=Raw(ON);","  Bool old_raw;")
    body+="  U8 *label,*name; I64 *field;\n  if(!TaskValidate(task))return;\n"
    if raw:
        body+="  old_raw=Raw(ON);\n"
    body+="  for (i=0;i<16;i++) {\n"
    if raw:
        body+="    text.raw_col=i*text.cols+40;\n"
    body+=labels+r'''    field=TaskRegAddr(task,i);
    if(field)"%-12s %016X\n",label,*field;
  }
'''
    if raw:
        body+="  text.raw_col=i++*text.cols+40;\n"
    body+=r'''  I64 frame=TaskCaller(task);
  name=PortStackName(frame);
  "Caller       %.22s\n",name;
  Free(name);
'''
    if raw:
        body+=r'''  text.raw_col=i*text.cols+40;
  if(frame){
    Ui(buf,&frame,,,TRUE);
    if(*buf)"Entry        %.22s",buf;
  }
''' +s[s.index("  text.raw_col=old_col;"):]
    else:
        body+="}"
    return body
