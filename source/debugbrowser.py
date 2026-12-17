"""Use the opt-in browser debugger with a file loaded from the mounted drive."""
import os, subprocess
from playwright.sync_api import sync_playwright

def exercise(p,url):
    errors=[]
    p.on("pageerror",lambda error:errors.append(str(error)))
    p.goto(url+"?debug=1")
    p.locator("output").wait_for(state="detached",timeout=45000)
    p.keyboard.type('nn')
    def cmd(line):
        p.keyboard.type(line)
        p.keyboard.press('Enter')
    cmd('I64 handle=0,seen=0,arrived=0,left=0;')
    code='I64 Recurse(I64 n){I64 saved=n+20;seen++;if(n)Recurse(n-1);else {Yield;arrived++;} left+=saved;return saved;}I64 EnterTree(){return Recurse(3);}'
    cmd('FileWrite("Recurse.HC","'+code+'");')
    assert p.evaluate('templeDebug.arm()')
    cmd('ExeFile("Recurse.HC");ExePrint("handle=&EnterTree;");Call(handle);')
    p.wait_for_function("templeDebug.inspect() !== null", timeout=10000)
    for level in [4,4,4,3,3,2,2,1,1]:
        result=p.evaluate("templeDebug.inspect().frames.map(row=>row.map(Number))")
        assert result==[[3,23],[2,22],[1,21],[0,20]][:level],result
        p.evaluate('void templeDebug.step()')
    assert p.evaluate('templeDebug.inspect()===null && templeDebug.disarm()')
    cmd('seen*10000+arrived*100+left;')
    p.screenshot(path="debug-recurse.png")
    import io
    from PIL import Image
    from pairedcheck import read_screen
    screen=read_screen(Image.open(io.BytesIO(p.screenshot())).convert('RGB'))
    assert '=40186' in screen and not errors,(screen[:1200],errors)
    print("PASS browser debugger loaded recursive procedure and returned 40186 after nine stops and one Yield")
if __name__=="__main__":
    with subprocess.Popen(["./start"],env=dict(os.environ,PORT="0",NO_OPEN="1"),stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True) as server:
        try:
            url=server.stdout.readline().strip()
            assert url.startswith("http://127.0.0.1:")
            with sync_playwright() as pw:
                browser=pw.chromium.launch()
                try:exercise(browser.new_page(viewport={"width":1280,"height":776}),url)
                finally:browser.close()
        finally:server.terminate()
