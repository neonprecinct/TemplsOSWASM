"""F11 and held Escape through an isolated Linux desktop and XTest.
Run from the unpacked release. Use BROWSER=chrome or BROWSER=firefox.
Each run uses a fresh profile, a headless Weston and its own Xwayland.
"""
import os,sys,socket,tempfile,time,subprocess,ctypes as C,struct,base64,io,select
from pathlib import Path
from contextlib import ExitStack
from PIL import Image
if not __debug__:raise SystemExit("This test requires assertions")
url=os.getenv("URL","http://127.0.0.1:8101/")
engine=os.getenv("BROWSER","firefox")
assert engine in ("firefox","chrome")
out=Path(os.getenv("SCREENSHOTS","desktop-"+engine))
out.mkdir(parents=True,exist_ok=True)
sys.path.insert(0,'tests')
import heldinput as h
h.PRELOAD="""
window.escapeProbe=[];
for (let type of ['keydown','keyup']) addEventListener(type,e=>{
 if (e.code==='Escape') escapeProbe.push([type,e.repeat,e.isTrusted,Math.round(performance.now())]);
},true);
"""
def log(*a):print(*a,flush=True)
with tempfile.TemporaryDirectory() as temp,ExitStack() as scope:
 td=Path(temp)
 env={k:os.environ[k] for k in ('PATH','LANG','PYTHONPATH') if k in os.environ}
 env.update(XDG_RUNTIME_DIR=temp,HOME=temp,WAYLAND_DISPLAY='private139',GDK_BACKEND='x11',DBUS_SESSION_BUS_ADDRESS='unix:path='+temp+'/none',NO_AT_BRIDGE='1')
 def proc(name,*args):
  outlog=scope.enter_context((out/(name+'.log')).open('w'))
  p=subprocess.Popen([name,*args],env=env,stderr=outlog,stdout=outlog)
  def close():
   p.terminate()
   try:p.wait(4)
   except subprocess.TimeoutExpired:p.kill();p.wait()
  scope.callback(close)
  return p
 w=proc('weston','--backend=headless','--socket=private139','--width=1600','--height=1000','--no-config','--idle-time=0')
 for _ in range(100):
  if (td/'private139').is_socket():break
  time.sleep(.05)
 assert w.poll() is None and (td/'private139').is_socket()
 auth=td/'Xauth'
 field=lambda b:struct.pack('!H',len(b))+b
 auth.write_bytes(b'\xff\xff'+field(b'')+field(b'')+field(b'MIT-MAGIC-COOKIE-1')+field(os.urandom(16)))
 env['XAUTHORITY']=str(auth)
 r,fd=os.pipe()
 x=subprocess.Popen(['Xwayland','-displayfd',str(fd),'-geometry','1440x900','-auth',str(auth),'-nolisten','tcp','-noreset'],pass_fds=(fd,),env=env,stderr=scope.enter_context((out/'Xwayland.log').open('w')))
 scope.callback(x.wait);scope.callback(x.terminate);os.close(fd)
 assert select.select([r],[],[],8)[0]
 dn=int(os.fdopen(r,"rb").readline())
 env['DISPLAY']=':'+str(dn)
 os.environ.clear();os.environ.update(env)
 lib=C.CDLL('libX11.so.6');xt=C.CDLL('libXtst.so.6')
 lib.XOpenDisplay.restype=C.c_void_p
 d=C.c_void_p(lib.XOpenDisplay(env['DISPLAY'].encode()))
 assert d
 def verify():
  assert x.poll() is None and w.poll() is None
  with socket.fromfd(lib.XConnectionNumber(d),socket.AF_UNIX,socket.SOCK_STREAM) as sock:
   assert struct.unpack('3i',sock.getsockopt(socket.SOL_SOCKET,socket.SO_PEERCRED,12))[0]==x.pid
 verify();log('Private headless Weston and rootful Xwayland confirmed via peer PID',w.pid,x.pid)
 wm=proc('metacity','--sm-disable')
 time.sleep(.7)
 assert wm.poll() is None
 def open_browser():
  if engine=="chrome":
   from playwright.sync_api import sync_playwright
   pw=scope.enter_context(sync_playwright())
   browser=pw.chromium.launch_persistent_context(td/'chrome-profile',executable_path='/usr/bin/google-chrome',headless=False,no_viewport=True,env=env,args=['--ozone-platform=x11','--window-size=1120,710','--window-position=0,0','--disable-gpu','--no-first-run'])
   scope.callback(browser.close)
   page=browser.pages[0]
   page.add_init_script(h.PRELOAD)
   page.goto(url)
   def send(text):
    for c in text:
     if c=="\n":page.keyboard.press("Enter")
     else:page.keyboard.type(c)
   def snap():return Image.open(io.BytesIO(page.screenshot()))
   log("Chrome",browser.browser.version)
   return page.evaluate,send,snap,lambda:page.click("#expand")
  drv=scope.enter_context(h.firefox(url,env))
  version,nav,ev,send,down,up,snap,*_=drv
  call=next(c.cell_contents for c in nav.__closure__ if callable(c.cell_contents))
  ctx=call('browsingContext.getTree')['contexts'][0]['context']
  call('browsingContext.setViewport',context=ctx,viewport=None,devicePixelRatio=None)
  nav()
  log('Firefox',version)
  def expand():
   verify()
   move,button,*_=drv[-1]
   xy=ev("(()=>{const r=document.querySelector('#expand').getBoundingClientRect();return [r.x+r.width/2,r.y+r.height/2]})()")
   move(int(xy[0]),int(xy[1]));button(True);button(False)
  return ev,send,snap,expand
 def exercise(ev,send,snap,expand):
  import hashlib
  log('Release launcher SHA-256',hashlib.sha256(Path('launch.js').read_bytes()).hexdigest())
  for _ in range(200):
   if ev("!document.querySelector('#launch').disabled"):break
   time.sleep(.05)
  ev("document.querySelector('#launch').click()")
  for _ in range(300):
   if ev("document.title==='TempleOS · Live CD'"):break
   time.sleep(.1)
  assert ev("document.title==='TempleOS · Live CD'")
  assert ev("!document.querySelector('#tools').hidden")
  def shot(n):
   snap().save(out/(n+'.png'))
   a=ev("[innerWidth,innerHeight,outerWidth,outerHeight,screen.width,screen.height,document.hasFocus(),document.querySelector('#fill').getAttribute('aria-pressed')]")
   log(n,a)
   return a
  def key(sym,duration=.06):
   verify();assert wm.poll() is None and ev("document.hasFocus()")
   code=lib.XKeysymToKeycode(d,sym)
   assert code>0
   for value in [1,0]:
    verify()
    xt.XTestFakeKeyEvent(d,code,value,0);lib.XSync(d,0);time.sleep(duration if value else .06)
  def read():
   b=ev("document.querySelector('iframe').contentDocument.querySelector('canvas').toDataURL()")
   return h.read_screen(Image.open(io.BytesIO(base64.b64decode(b.split(',')[1]))))
  verify()
  import re
  def prop(*args):return subprocess.check_output(['xprop',*args],env=env,text=True)
  wins=prop('-root','_NET_CLIENT_LIST');log(wins)
  for win in re.findall(r'0x[0-9a-f]+',wins):
   title=prop('-id',win,'WM_CLASS','_NET_WM_NAME');log(title)
   if engine in title.lower() and 'TempleOS' in title:
    verify();lib.XSetInputFocus(d,int(win,16),2,0);lib.XSync(d,0);time.sleep(.4);break
  else:raise AssertionError("No isolated browser window found")
  verify();xt.XTestFakeMotionEvent(d,0,400,450,0);lib.XSync(d,0)
  for val in (1,0):xt.XTestFakeButtonEvent(d,1,val,0);lib.XSync(d,0);time.sleep(.15)
  ev("document.querySelector('iframe').contentWindow.focus()")
  before=shot('before')
  ev('(()=>{window.expandTrusted=false;document.querySelector("#expand").addEventListener("click",e=>window.expandTrusted=e.isTrusted,{once:true})})()')
  send('Clear;\nGetKey;\n');time.sleep(.4)
  expand();time.sleep(.35)
  assert ev('window.expandTrusted && !document.fullscreenElement && document.querySelector("#tools").hidden')
  assert ev('document.activeElement===document.querySelector("iframe")')
  key(0xff1b);time.sleep(.4)
  tab=shot('tab-escape')
  assert tab[:6]==before[:6] and tab[-1]=='true' and '=27' in read(),read()[:240]
  assert ev('!document.fullscreenElement && document.querySelector("#tools").hidden && document.querySelector("#viewport").clientHeight===innerHeight')
  log('PASS trusted Full screen click then physical Escape without add-on or F11. Tab still filled, GetKey returned 27.')
  key(0xffc8);time.sleep(1.2)
  full=shot('full')
  assert full[2:4]==full[4:6] and before[1]<full[1] and ev('!document.fullscreenElement')
  send('Clear;\nGetKey;\n');time.sleep(.4)
  key(0xff1b);time.sleep(.55)
  after=shot('escape');log(read()[:190]);assert '=27' in read()
  assert after==full and after[-1]=='true'
  send('6*7;\n');time.sleep(.3)
  assert '=42' in read()
  log('PASS brief Escape returned 27 then 6*7 returned 42')
  assert ev("document.querySelector('#tools').hidden")
  send('Clear;\nGetKey;\n');time.sleep(.4)
  ev("document.querySelector('iframe').contentWindow.escapeProbe.length=0")
  key(0xff1b,1.75);time.sleep(.55)
  held=shot('held')
  toolbar=ev("!document.querySelector('#tools').hidden && document.querySelector('#tools').getBoundingClientRect().height>0")
  log('Toolbar visible',toolbar,'F11 dimensions unchanged',held[:6]==full[:6])
  events=ev("document.querySelector('iframe').contentWindow.escapeProbe")
  log('Escape keydowns',len(events)-1,'marked repeat',sum(e[1] for e in events))
  assert all(row[2] for row in events)
  assert events[0][0]=='keydown' and sum(row[0]=='keyup' for row in events)<=1
  assert events[-1][3]-events[0][3]>=1000
  visible=read()
  log('After hold',visible[:240])
  assert held[-1]=='false' and toolbar
  assert "GetKey;" in visible and 'ans=' not in visible
  send('q');time.sleep(.45)
  shot('resume')
  log('After q',read()[:240])
  assert '=113' in read()
  log('PASS 1.75 second Escape hold returned the toolbar, GetKey remained pending until q')
  send('Clear;\nGetKey;\n');time.sleep(.4)
  key(0xff1b);time.sleep(.45)
  assert '=27' in read(),read()[:240]
  log('PASS subsequent Escape tap delivered 27')
  if held[2:4]==held[4:6]:
   key(0xffc8);time.sleep(1)
   assert shot('leave')[1]<full[1]
  else:assert held[1]<full[1]
  log('PASS real desktop F11 retained on tap and left via hold or F11 toggle')
 exercise(*open_browser())
