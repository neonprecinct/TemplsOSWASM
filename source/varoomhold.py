from playwright.async_api import async_playwright
import asyncio,time,sys,json,subprocess,os,hashlib
from pathlib import Path
async def run(url):
 async with async_playwright() as w:
  b=await w.chromium.launch()
  p=await b.new_page(viewport={'width':1280,'height':776})
  await p.add_init_script(Path("inputwatch.js").read_text())

  await p.goto(url)
  await p.locator('output').wait_for(state='detached')
  for text in ['nnClear;','#include "::/Demo/Games/Varoom";']:
   await p.keyboard.type(text);await p.keyboard.press('Enter')
  await p.wait_for_timeout(450)
  print(await p.evaluate("inputWatch.start('Varoom')[1]"))
  c=await p.context.new_cdp_session(p)
  tasks=[]
  start=time.monotonic()
  for i in range(101):
   await asyncio.sleep(max(0,start+i*.033-time.monotonic()))
   tasks.append(asyncio.create_task(c.send('Input.dispatchKeyEvent',dict(type='rawKeyDown' if i<100 else 'keyUp',autoRepeat=0<i<100,key='ArrowUp',code='ArrowUp',windowsVirtualKeyCode=38,nativeVirtualKeyCode=38))))
  await asyncio.gather(*tasks)
  await p.wait_for_timeout(500)
  d=await p.evaluate('inputWatch')
  d.update(browser=b.version,adapter=hashlib.sha256(Path('browser.js').read_bytes()).hexdigest(),module=hashlib.sha256(Path('temple.wasm').read_bytes()).hexdigest())
  out=Path('varoom-evidence')
  out.mkdir(exist_ok=True)
  (out/'chromium.json').write_text(json.dumps(d)+'\n')
  assert len(d['events'])==101 and not d['errors']
  assert all(e[2]=='ArrowUp' and e[4] for e in d['events'])
  assert all(e[3] for e in d['events'][1:-1]) and d['events'][-1][1]=='keyup'
  print(len(d['events']),d['errors'])
  t=d['events'][0][0];end=d['events'][-1][0]
  print('held ms',end-t)
  assert end-t>=3000
  for i in range(6):
   during=lambda x:t+i*500<=x[0]<t+(i+1)*500
   calls=[x for x in d['calls'] if during(x)]
   f=[x for x in d['frames'] if during(x)]
   print(i,sum(during(x) for x in d['events']),sum(x[1]=='wakeWorkers' for x in calls),len(f),len(set(x[2] for x in f)),calls[-1][6] if calls else None)
   assert len([x for x in calls if x[1]=='wakeWorkers'])>=2,('stalled',i)
   assert len({tuple(x[3][3:5]) for x in f})>=2,('stationary',i)
   assert len({x[2] for x in f})>=2
  assert (await p.evaluate('inputWatch.info()'))[4]==0
  await p.evaluate('inputWatch.stop()')
  await p.keyboard.press('Escape')
  await p.wait_for_function('inputWatch.info()[1]===0 && inputWatch.workerDelay()<0')
  print('PASS Chromium Varoom repeated ArrowUp, movement in six consecutive half-seconds before release, clean exit')
  await b.close()
with subprocess.Popen(['./start'],env=dict(os.environ,NO_OPEN='1',PORT='0'),stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True) as server:
 try:asyncio.run(run(server.stdout.readline().strip()))
 finally:server.terminate()
