from playwright.sync_api import sync_playwright
import json,os
from pathlib import Path
url=os.getenv('URL','http://127.0.0.1:8101/')
data=[]
with sync_playwright() as pw:
 b=pw.chromium.launch()
 for mobile in [False, True]:
  p=b.new_page(viewport={'width':320 if mobile else 1280,'height':568 if mobile else 720},is_mobile=mobile,has_touch=mobile)
  p.set_default_timeout(15000)
  p.goto(url)
  def sample(case):
   p.wait_for_timeout(130)
   r=p.evaluate("""()=>{const q=s=>document.querySelector(s),a=document.activeElement,m=q('dialog[open]');return {element:a.tagName,id:a.id,dialog:m?.querySelector('#heading').innerText,focusInDialog:m?.contains(a),toolbar:!q('#tools').hidden,heading:q('#name').innerText,hidden:q('#session').hidden,display:[...document.querySelectorAll('#content button')].map(b=>[b.innerText,b.getAttribute('aria-pressed')]),overflow:[innerWidth,document.documentElement.scrollWidth,q('#tools').scrollWidth]}}""")
   data.append(dict(mobile=mobile,case=case,**r))
   print(mobile,case,r['element'],r['id'],r.get('dialog'),r['toolbar'],r['overflow'])
  p.click('#launch')
  p.wait_for_function("document.title!=='TempleOS · Launch' && !document.querySelector('#tools').inert")
  sample('activated')
  if not mobile:
   for key in ['Tab','Shift+Tab','Alt+Shift+o','Alt+Shift+o','Tab']:
    p.keyboard.press(key)
    sample(key)
  p.click('#screen')
  sample('screen')
  p.click('#close')
  p.click('#home')
  sample('session')
  for label in ['Dispose session','Keep session','Sync & end session']:
   p.get_by_role('button',name=label,exact=True).click()
   if label.startswith('Sync'):p.wait_for_selector('#landing')
   sample(label)
  p.click('#manage')
  p.wait_for_selector('#controls[open]')
  sample('manage')
  p.keyboard.press('Escape')
  sample('manage-escape')
  p.close()
 b.close()
Path(os.getenv('FILE','focus.json')).write_text(json.dumps(data,indent=1))

for r in data:
 if r['case'] in ('screen','session','Dispose session','Keep session','manage'):
  assert r['focusInDialog'],r
 if r['case']=='screen':assert sum(x[1]=='true' for x in r['display'])==1,r
 if r['case']=='Sync & end session':assert r['id']=='launch',r
 if r['case']=='manage-escape':assert r['id']=='manage',r
assert any(r['case']=='Alt+Shift+o' and r['id']=='home' for r in data)
print("PASS keyboard toolbar reveal, nested dialogs, display selection, launcher and Manage focus")
