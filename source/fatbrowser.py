"""Download A: as FAT32, mount and edit it on F:, download and remount."""
import io,os,subprocess,tempfile
from pathlib import Path
from pairedcheck import read_screen, until, Image, sync_playwright

def compare_downloads(first,second):
    """Check the real browser downloads without modifying either image."""
    import hashlib,struct
    def extract(image,out):
        raw=image.read_bytes()
        assert len(raw)==64<<20
        u32=lambda off:struct.unpack_from("<I",raw,off)[0]
        start=512*u32(454)
        assert start==1<<20 and start+512*u32(458)==len(raw)
        assert raw[start+16]==2
        length=512*u32(start+36)
        pos=start+512*struct.unpack_from("<H",raw,start+14)[0]
        assert length and raw[pos:pos+length]==raw[pos+length:pos+2*length]
        assert raw[start:start+1024]==raw[start+3072:start+4096]
        print("Image",image.name,hashlib.sha256(raw).hexdigest(),flush=True)
        part=out.parent/"partition.img"
        part.write_bytes(raw[start:])
        subprocess.run(["fsck.fat","-n",str(part)],check=True)
        out.mkdir()
        subprocess.run(["mcopy","-sp","-i",str(image)+"@@1048576","::/*",str(out)],check=True)
        return {p.relative_to(out).as_posix():p for p in out.rglob("*")}
    assert first.read_bytes()!=second.read_bytes()
    if not os.getenv("FAT_TOOLS"):
        return
    with tempfile.TemporaryDirectory() as tmp:
        a=extract(first,Path(tmp)/"before")
        b=extract(second,Path(tmp)/"after")
        old="Home/Three fragment source name.HC"
        new="Home/Three fragment edited name.HC"
        edit="Home/Live edit proof.HC"
        assert a.keys()-b.keys()=={old} and b.keys()-a.keys()=={new}
        assert a[old].read_bytes()==b[new].read_bytes()==b"6*7;"
        assert a[edit].read_bytes()==b"8+1;" and b[edit].read_bytes()==b"41+32;"
        unchanged=0
        for key in sorted((a.keys() & b.keys())-{edit}):
            assert a[key].is_file()==b[key].is_file(),key
            if a[key].is_file():
                assert a[key].read_bytes()==b[key].read_bytes(),key
                unchanged+=1
        assert unchanged>600
        print("PASS fsck.fat, both FATs and mcopy,",unchanged,
              "unchanged files, exact long rename and edited HolyC bytes")

def test(page):
    def screen():
        return read_screen(Image.open(io.BytesIO(page.screenshot())))
    def check(*words):
        text=screen()
        for word in words:
            assert word in text,(word,text[:2300])
        assert "Compiler error" not in text and "Unhandled" not in text
    def cmd(s):
        page.keyboard.type(s)
        page.keyboard.press("Enter")
    def menu(action):
        page.keyboard.press("Shift+F2")
        target=page.locator('#drive button[value="'+action+'"]')
        target.wait_for(state="visible")
        return target
    def download(action,name):
        with page.expect_download(timeout=60000) as event:
            menu(action).click()
        event.value.save_as(name)
        assert name.stat().st_size==64<<20
        page.keyboard.press("Escape")
    def mount(name):
        with page.expect_file_chooser() as chooser:
            menu("mountFAT").click()
        chooser.value.set_files(name)
        page.locator("#drive p").filter(has_text="Mounted F: writable").wait_for(timeout=20000)
        page.keyboard.press("Escape")
    until(lambda:"Install onto hard drive" in screen())
    page.keyboard.type("nn")
    cmd("Clear;")
    cmd("InstallDrv('A');")
    check("ans=0x00000001=1")
    cmd('FileWrite("A:/Home/Three fragment source name.HC","6*7;");')
    cmd('FileWrite("A:/Home/Live edit proof.HC","8+1;");')
    with tempfile.TemporaryDirectory() as td:
        first=Path(td)/"source.img"
        second=Path(td)/"changed.img"
        download("fat",first)
        mount(first)
        cmd('Cd("F:/Home");')
        cmd('Move("Three fragment source name.HC","Three fragment edited name.HC");')
        cmd('#include "Three fragment edited name";')
        check("F:/Home>","ans=0x0000002A=42")
        cmd('FileWrite("Live edit proof.HC","41+32;");')
        cmd('#include "Live edit proof";')
        check("ans=0x00000049=73")
        cmd("Cd;")
        download("exportFAT",second)
        compare_downloads(first,second)
        cmd("FAT32Unmount;")
        mount(second)
        cmd("Clear;")
        cmd('FileFind("F:/Home/Three fragment source name.HC");')
        cmd('#include "F:/Home/Three fragment edited name";')
        cmd('#include "F:/Home/Live edit proof";')
        cmd("FAT32Unmount;")
        check("ans=0x00000049=73","ans=0x00000000=0","ans=0x0000002A=42","ans=0x00000001=1","T:/Home>")
    print("PASS Chromium Shift-F2 generate, mount, rename and run, download F:, unmount, remount, verify and run")

if __name__=="__main__":
    with subprocess.Popen(["./start"],env=dict(os.environ,PORT="0",NO_OPEN="1"),
                          stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True) as server:
        try:
            url=server.stdout.readline().strip()
            assert url.startswith("http://127.0.0.1:")
            with sync_playwright() as pw:
                browser=pw.chromium.launch()
                try:
                    page=browser.new_page(viewport={"width":1280,"height":776})
                    errors=[]
                    page.on("pageerror",lambda e:errors.append(str(e)))
                    page.goto(url,wait_until="networkidle")
                    test(page)
                    assert not errors,errors
                finally:
                    browser.close()
        finally:
            server.terminate()
