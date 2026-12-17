"""Rerun both bundled compiler checks after rebuilding the desktop module."""
from playwright.sync_api import sync_playwright
from pathlib import Path
from hashlib import sha256
import os
url=os.getenv('URL','http://127.0.0.1:8101/')
with sync_playwright() as p:
 b=p.chromium.launch()
 t=b.new_page()
 for test in ['project','compiler']:
  t.goto(url+test+'.html')
  t.locator('pre[data-state=failed], pre[data-state=passed]').wait_for(timeout=240000)
  report=t.locator("pre").inner_text()
  print(report,flush=True)
  assert t.locator("pre[data-state=passed]").count()==1,report[-500:]
  if test=='project':assert sha256(Path("temple.wasm").read_bytes()).hexdigest() in report
  print('PASS',test,flush=True)
 b.close()
