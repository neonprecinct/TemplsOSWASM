from pathlib import Path
import editorplan,gameplan,json,graphicsplan,charplan,docplan
def emit(quote):
    items=list(gameplan.plans())+list(graphicsplan.plans())+list(charplan.plans())+list(docplan.plans())+list(editorplan.plans())
    raw=Path("T/Misc/OSTestSuite.HC").read_bytes().decode("latin1")
    assert len(items)>0
    assert len(items)==len(set(x["label"] for x in items))
    items.sort(key=lambda x: raw.index('TS("'+x["label"]+'")'))
    with Path("tourplay.inc").open("w") as f:
        print('static const char tourSuiteText[]='+quote(raw)+';',file=f)
        print('static const PlayAction actions[]={', file=f)
        for row in items:
            assert 'TS("'+row['label']+'")' in raw and (row['path'] in raw or (row['label'] in editorplan.EDITOR_CASES and row['path']=='::/Misc/OSTestSuite'))
            for act in row['events']:
                assert len(act)==4
                print('{'+','.join(map(str,act))+'},',file=f)
        print('};\nstatic const PlayDemo playlist[]={',file=f)
        offset=0
        for row in items:
            name=row['path']
            original=Path('T',name[3:]+'.HC').read_bytes().decode('latin1')
            print('{'+','.join((quote(row['label']),quote(name),quote(original),str(len(original)),str(offset),str(len(row['events']))))+'},',file=f)
            offset+=len(row['events'])
        print('};',file=f)
    Path("tourplay.json").write_text(json.dumps(items,indent=1)+"\n")
