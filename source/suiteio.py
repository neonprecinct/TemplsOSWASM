"""OSTestSuite file writes use a task-private RedSea Home directory."""
import re
from pathlib import Path

STEPS={"NumBible":[], "ScrnCapture":["Capture scrn..."], "FPrintF":["FileSysFAT.HC","FileSysRedSea.HC"], "WebLog":["File Hits"], "RevFile":["To a Waterfowl;","by William Cullen Bryant"],
       "SortFile":["//This is unsorted.","//This is sorted.","~/DemoSortedF64.DATA.Z"],
       "ToHtmlToTXT":["TempleOS File Downloads"],
       "RegistryDemo":["High Score:1.23000","Val:1234"]}
def sources():
    text=Path("T/Misc/OSTestSuite.HC").read_text("latin1")
    for name in STEPS:
        if name=="RegistryDemo":
            yield name,["::/Demo/RegistryDemo"]
            continue
        fn=text.split('U0 Do'+name+'()')[1].split('\n}')[0]
        paths=re.findall(r'#include \\"(::/Demo/[^"]+)\\";',fn)
        assert paths and "DeathWait(&task,TRUE);" in fn
        if name=="ToHtmlToTXT":
            paths.append("::/Demo/ToHtmlToTXTDemo/ToHtml")
        yield name,paths

def steps(source):
    for name,paths in sources():
        line=next(line for line in source.splitlines() if line.startswith('  TS("'+name+'");'))
        if name=="RegistryDemo":
            assert "if (DrvIsWritable('~'))" in line and 'TSFile("::/Demo/RegistryDemo")' in source
            yield line+' TSFile("'+paths[0]+'");',paths[0],Path("T/Demo/RegistryDemo.HC").read_text("latin1")
            continue
        assert "if (DrvIsWritable('~')) Do"+name+';' in line
        if name=="ScrnCapture":
            yield line.replace("DoScrnCapture;",'TSFileChar("'+paths[0]+'",0);'),paths[0],Path("T/Demo/Graphics/ScrnCapture.HC").read_text("latin1")
            continue
        if name=="NumBible":
            yield line.replace("DoNumBible;",'if (FileFind(BIBLE_FILENAME)) TSFile("'+paths[0]+'",0);'),paths[0],Path("T/Demo/DolDoc/NumBible.HC").read_text("latin1")
            continue
        dwell=",500" if name=="FPrintF" else ""
        yield line.replace("Do"+name+';', 'TSFile("'+paths[0]+'"'+dwell+');'),paths[0],Path("T",paths[0][3:]+".HC").read_text("latin1")

def refs(out,quote):
    for name,paths in sources():
        for path in paths[1:]:
            code=Path("T",path[3:]+".HC").read_text("latin1")
            out.write("{"+quote(path)+","+quote(code)+f",{len(code)},0"+"},\n")

def launch(default):
    result=""
    displays={"FPrintF":"DemoFPrintF.DD.Z","RevFile":"DemoPoemFwd.DD.Z","ToHtmlToTXT":"DemoOutPage.TXT"}
    for name,paths in sources():
        if name=="ScrnCapture":continue
        result+='    if(!StrCmp(name,"'+paths[0]+'")) {\n      failed=FALSE;\n'
        for p in paths[1:]:
            result+='      if(!PortOriginal("'+p+'")) { "Source changed or missing: '+p+'\\n"; failed=TRUE; }\n'
        if name=="NumBible":
            # Keep both source branches and the actual DocWrite. Once an
            # input entry has been copied to the numbered document, its
            # predecessor is no longer needed in the read-only traversal.
            code=Path("T/Demo/DolDoc/NumBible.HC").read_text("latin1")
            code=code[code.index("U0 NumBible"):].rstrip()+"\n"
            step="doc_e=doc_e->next;"
            assert code.count(step)==4
            code=code.replace(step,"{doc_e=doc_e->next;DocEntryDel(doc_in,doc_in->head.next);}")
            code=code.replace('\\',r'\\').replace('"',r'\"').replace('\n',r'\n').replace('\t',' ')
            result+='      XTalkWait(task,"%s","'+code+'");failed=PortLine(4);\n'
        if name=="WebLog":
            result+=r'      XTalkWait(task,"Cd(\"::/Demo/WebLogDemo\");\n");failed=PortLine(4);'+'\n'
        if name=="RegistryDemo":
            result+=r'      XTalkWait(task,"Cd(\"::/Demo\");\n");failed=PortLine(4);'+'\n'
        if name!="SortFile":
            result+='      if(!failed&&!PortSuiteFile(task))failed=TRUE;\n'
        commands=['#include "'+path+'";' for path in (paths if name=="SortFile" else paths[1:2])]
        if name in displays: commands.append('Type("~/'+displays[name]+'");')
        for cmd in commands:
            result+='      if(!failed){XTalkWait(task,"'+cmd.replace('"',r'\"')+r'\n");failed=PortLine(4);}'+'\n'
        if name=="FPrintF":
            result+=r"""
      if(!failed){
        I64 down,up;
        PostMsgWait(task,MSG_KEY_DOWN_UP,CH_CTRLO,0);
        if(ScanMsg(&down,NULL,~1,task)!=MSG_KEY_DOWN || down!=CH_CTRLO ||
           ScanMsg(&up,NULL,~1,task)!=MSG_KEY_UP || up!=down)failed=TRUE;
        else {
          XTalkWait(task,"DocCollapse(FALSE,DocPut);\n");
          if(PortLine(4)||!PortSuiteFile(task))failed=TRUE;
        }
      }
"""
        result+='    } else\n'
    return result+'    {\n'+default+'\n      failed=PortLine(4);\n    }'

def capture_delay(delay):
    body=Path("T/Misc/OSTestSuite.HC").read_text("latin1").split("U0 DoScrnCapture()")[1].split("\n}")[0]
    assert re.findall(r"Sleep\((\d+)\);\s*PostMsgWait\(task,MSG_KEY_DOWN_UP,CH_SPACE,0\);",body)==["500","500","750"]
    return r'''        if(!StrCmp(name,"::/Demo/Graphics/ScrnCapture")){
          I64 pos,capdown,capup;
          if(original!=2 || PortSuiteFrame(task,0,0)!=2)failed=TRUE;
          for(pos=0;pos<3 && !failed;pos++){
            if(pos==2)Sleep(750);else Sleep(500);
            while(ScanKey(&key))if(key==CH_ESC||key==CH_SHIFT_ESC)failed=TRUE;
            if(!failed && TaskValidate(task) && task->task_num==identity){
              PostMsgWait(task,MSG_KEY_DOWN_UP,CH_SPACE,0);
              if(ScanMsg(&capdown,NULL,~1,task)!=MSG_KEY_DOWN || capdown!=CH_SPACE ||
                 ScanMsg(&capup,NULL,~1,task)!=MSG_KEY_UP || capup!=capdown ||
                 PortSuiteFrame(task,0,capdown)!=(2*(pos!=2)))failed=TRUE;
              FlushMsgs(task);
            } else failed=TRUE;
          }
          if(!failed && !PortSuiteFile(task))failed=TRUE;
          ch=0;
        } else {
''' + delay + '''
        }'''
