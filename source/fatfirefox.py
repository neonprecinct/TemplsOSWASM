"""Firefox Shift-F2 round trip using files in a disposable download folder."""
import os,subprocess,tempfile
from pathlib import Path
from pairedcheck import firefox,until
from fatbrowser import compare_downloads

def test(s,folder):
    s.cmd("Clear;")
    s.cmd("InstallDrv('A');")
    s.check("ans=0x00000001=1")
    s.cmd('FileWrite("A:/Home/Three fragment source name.HC","6*7;");')
    s.cmd('FileWrite("A:/Home/Live edit proof.HC","8+1;");')
    def download(action,drive):
        s.menu()
        s.evaluate('document.querySelector(\'#drive button[value="'+action+'"]\').click()')
        def completed():
            files=list(folder.glob("TempleOS-"+drive+"-FAT32-*.img"))
            return files[0] if len(files)==1 and files[0].stat().st_size==64<<20 else None
        result=until(completed,seconds=60)
        s.close_menu()
        return result
    def mount(image):
        s.menu()
        # BiDi supplies the downloaded file directly to the native input.
        s.evaluate("""(() => {
          const input=document.querySelector("#drive input[type=file]");
          input.click=()=>{};
          try {document.querySelector('#drive button[value="mountFAT"]').click();}
          finally {delete input.click;}
        })()""")
        s.set_file("#drive input[type=file]",image)
        until(lambda:"Mounted F: writable" in s.evaluate("document.querySelector('#drive p').textContent"))
        s.close_menu()
    before=download("fat","A")
    mount(before)
    s.cmd('Cd("F:/Home");')
    s.cmd('Move("Three fragment source name.HC","Three fragment edited name.HC");')
    s.cmd('#include "Three fragment edited name";')
    s.check("F:/Home>","ans=0x0000002A=42")
    s.cmd('FileWrite("Live edit proof.HC","41+32;");')
    s.cmd('#include "Live edit proof";')
    s.check("ans=0x00000049=73")
    s.cmd("Cd;")
    after=download("exportFAT","F")
    compare_downloads(before,after)
    s.cmd("FAT32Unmount;")
    mount(after)
    s.cmd("Clear;")
    s.cmd('FileFind("F:/Home/Three fragment source name.HC");')
    s.cmd('#include "F:/Home/Three fragment edited name";')
    s.cmd('#include "F:/Home/Live edit proof";')
    s.cmd("FAT32Unmount;")
    s.check("ans=0x00000000=0","ans=0x0000002A=42","ans=0x00000049=73","ans=0x00000001=1","T:/Home>")
    print("PASS Firefox Shift-F2 download, mount, rename, edit, export, remount and run")

if __name__=="__main__":
    with subprocess.Popen(["./start"],env=dict(os.environ,PORT="0",NO_OPEN="1"),
                          stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True) as server:
        try:
            url=server.stdout.readline().strip()
            assert url.startswith("http://127.0.0.1:")
            with tempfile.TemporaryDirectory() as td, firefox(url,downloads=td) as session:
                test(session,Path(td))
        finally:
            server.terminate()
