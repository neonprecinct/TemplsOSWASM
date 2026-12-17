"""Exercise the guest SpriteMesh editor routines in both browsers."""
import os, struct, subprocess
from pathlib import Path
from pairedcheck import chromium, firefox, sha

def verify(session):
    for command in Path('meshsteps.HC').read_text().splitlines():
        session.cmd(command)
        if command.startswith('"'):
            label=command.split('%',1)[0].lstrip('"')
            text=session.check(label+"1","T:/Home>")
            for bad in ("Compiler error","Execution budget","memory access","Unhandled HolyC"):
                assert bad not in text, text
    # Independent check of each file in the exported RedSea volume.
    data=session.export()
    assert data[:8]==b"T5RSBK01" and sha(data[:-32])==data[-32:].hex()
    _,count=struct.unpack_from("<II",data,8)
    sectors={}
    for i in range(count):
        pos=48+i*516
        sectors[struct.unpack_from("<I",data,pos)[0]]=data[pos+4:pos+516]
    def find(name):
        for sector in sectors.values():
            for i in range(0,len(sector),64):
                _,label,block,n,_=struct.unpack_from("<H38sQQQ",sector,i)
                if label.split(b'\0')[0]==name.encode() and n==88 and block in sectors:
                    return struct.unpack_from("<22i",sectors[block])
        raise AssertionError(name)
    # The AB-CD quad is retriangulated with B-D as shared edge, then
    # rotated +90 degrees about X. Check every index, colour and point.
    face=(2,0,1,3,4,1,2,3)
    assert find("Surface.BIN")== (4,2,0,0,0,6,0,0,6,8,0,0,8,5)+face
    assert find("Turned.BIN")== (4,2,0,0,0,6,0,0,6,0,8,0,-5,8)+face
    print("PASS", session.name, "guest mesh edge flip, save, reopen, rotation and second reload, both face normals and both binary files", flush=True)

if __name__=="__main__":
    with subprocess.Popen(["./start"],env=dict(os.environ,PORT="0",NO_OPEN="1"),
                          stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True) as server:
        try:
            url=server.stdout.readline().strip()
            assert url.startswith("http://127.0.0.1:")
            for browser in (chromium,firefox):
                with browser(url) as session:
                    verify(session)
        finally:
            server.terminate()
