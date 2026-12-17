"""Compare direct projections and reject mixtures even when displayed counts agree."""
import json,shutil,subprocess,sys,tempfile
from pathlib import Path

assert not shutil.which('node')
named=sys.argv[-1]=='--names'
international=sys.argv[-1]=='--unicode'
files=sys.argv[-1]=='--files'
stem='files' if files else 'unicode' if international else 'named' if named else 'direct'
exe,original=map(Path,sys.argv[1:3])
root=Path(tempfile.mkdtemp())/'trees'
shutil.copytree(original,root)
rows=[json.loads(line) for line in Path(__file__).with_name(stem+'-cli.golden').read_text().splitlines()]
assert len(rows)==(10 if files else 18 if international else 14 if named else 8)
views=[json.loads(row['expected']['stdout']) for row in rows[1::2]]
assert views[0]['scenes']==views[1]['scenes']==views[2]['scenes']
assert len({v['manifest']['definitionFingerprint'] for v in views})==len(views)-int(international)
if international:
    assert views[3]['manifest']['definitionFingerprint']==views[6]['manifest']['definitionFingerprint']
    assert views[3]['scenes']!=views[6]['scenes']
    assert len(views[4]['scenes'][0]['entryCodeSymbolIds'])==1
    assert len(views[5]['scenes'][0]['entryCodeSymbolIds'])==3
assert len({v['manifest']['knowledgeHead'] for v in views})==len(views)
assert len({v['manifest']['sourceRevision'] for v in views})==1

if files:
    page,panel,actions=views[-1]['scenes'][0]['entryCodeSymbolIds']
    assert '/load-ui-page.ts-' in page and '/load-ui-panel.ts-' in panel
    assert '/save-ui-actions.ts-' in actions
    assert views[3]['scenes'][0]['entryCodeSymbolIds']==[panel,actions]
    assert all(v['scenes'][0]['sourceAnchor']['path']=='ui/page.ts' for v in views)

def capture(base):
    return {f.relative_to(base):f.read_bytes() for f in base.rglob('*') if f.is_file()}
baseline=capture(original)
def run(name,row):
    proc=subprocess.run([exe,*row['pin'],*row['args']],cwd=root/name,input=b'',capture_output=True,timeout=5)
    return dict(status=proc.returncode,stdout=proc.stdout.decode(),stderr=proc.stderr.decode())
def check():
    for row in rows:
        assert run(row['name'],row)==row['expected'],row['name']
    assert capture(root)==capture(original)==baseline
check()
def reject(name,row):
    assert run(name,row)==dict(status=2,stdout='',stderr='')
for row in rows[1::2]:
    for other in rows[1::2]:
        if row!=other: reject(row['name'],other)
if named:
    assert views[4]['scenes']==views[5]['scenes']
    assert len(views[4]['scenes'][0]['entryCodeSymbolIds'])==1
    assert len(views[3]['scenes'][0]['entryCodeSymbolIds'])==3
def fault(file,changed):
    raw=file.read_bytes()
    assert raw!=changed
    file.write_bytes(changed)
    try:
        for row in rows[-2:]: reject('triple',row)
    finally: file.write_bytes(raw)
data=root/'triple/spec/data'
generated=data/'generated/anatomia'
manifest=generated/'scene-manifest.json'
ids=views[-1]['scenes'][0]['entryCodeSymbolIds']
assert len(ids)==3
for field in ['entryCodeSymbolIds','reachedCodeSymbolIds']:
    for change in [ids[::-1],ids[:-1],[ids[0],ids[0],ids[2]]]:
        obj=json.loads(manifest.read_bytes())
        obj['scenes'][0][field]=change
        fault(manifest,(json.dumps(obj,separators=(',',':'))+'\n').encode())
edges=generated/'scene-edges.jsonl'
lines=edges.read_bytes().splitlines(keepends=True)
assert len(lines)==6
for change in [lines[1:],lines[:-1],lines[::-1],lines[:5]+lines[:1]]:
    fault(edges,b''.join(change))
source=root/'triple/ui/page.ts'
fault(source,source.read_bytes().replace(b'return 2',b'return 4'))
log=data/'domain-map/demo.knowledge.jsonl'
fault(log,log.read_bytes().replace(b'"direct"',b'"reached"',1))
md,=(generated/'scenes').glob('*.md')
fault(md,md.read_bytes().replace(ids[1].encode(),ids[0].encode()))
if named:
    # Swapping the persisted edge order to match the display is invalid.
    targets=[json.loads(line)['to'] for line in lines[:3]]
    assert targets==[ids[1],ids[0],ids[2]]
    fault(edges,b''.join(lines[i] for i in (1,0,2,4,3,5)))
    for case in ('collision','swapped'):
        path=root/case/'spec/data/domain-map/demo.knowledge.jsonl'
        raw=path.read_bytes()
        anchors=sorted(set(s.split('"')[0] for s in
            Path(__file__).with_name('named.inc').read_text().split('{"load","')[1:]))
        assert len(anchors)==2 and ('anchor:'+anchors[-1]).encode() in raw
        path.write_bytes(raw.replace(anchors[-1].encode(),anchors[0].encode()))
        try:
            for row in rows:
                if row['name']==case: reject(case,row)
        finally: path.write_bytes(raw)
if international:
    for case,old,new in [('dotted','Panel.show','Panel::show'),('scoped','Panel::保存','保存'),
                         ('pair','表示','読込'),('accents','café','cafe\u0301'),
                         ('accents','ｌｏａｄ','load'),('pair','読込',b'\xff')]:
        path=root/case/'spec/data/domain-map/demo.knowledge.jsonl'
        raw=path.read_bytes()
        assert old.encode() in raw
        path.write_bytes(raw.replace(old.encode(),new if isinstance(new,bytes) else new.encode()))
        try:
            for row in rows:
                if row['name']==case: reject(case,row)
        finally: path.write_bytes(raw)
if files:
    ui=root/'triple/ui'
    panel=ui/'panel.ts'
    actions=ui/'actions.ts'
    fault(panel,actions.read_bytes())
    fault(actions,panel.read_bytes())
    fault(edges,edges.read_bytes().replace(b'ui/panel.ts:0',b'ui/page.ts:0'))
    fault(log,log.read_bytes().replace(b'ui/actions.ts',b'ui/page.ts'))
    for f in (panel,actions):
        held=root.parent/'held'
        f.rename(held)
        try:
            for row in rows[-2:]: reject('triple',row)
            f.symlink_to(held)
            try:
                for row in rows[-2:]: reject('triple',row)
            finally: f.unlink()
        finally: held.rename(f)
        mode=f.stat().st_mode
        f.chmod(0)
        try:
            for row in rows[-2:]: reject('triple',row)
        finally: f.chmod(mode)
    extra=ui/'extra.ts'
    extra.write_bytes(actions.read_bytes())
    try:
        for row in rows[-2:]: reject('triple',row)
    finally: extra.unlink()
    # The whole source revision is pinned, including files without an entry.
    action=root/'pair/ui/actions.ts'
    original_bytes=action.read_bytes()
    action.write_bytes(original_bytes+b' ')
    try:
        for row in rows[:2]: reject('pair',row)
    finally: action.write_bytes(original_bytes)
check()
print(stem,'scenes:',len(rows),'matched,',len(views)*(len(views)-1),'cross-head and',
      50 if files else 38 if international else 32 if named else 26,'corruption refusals; restoration and originals matched')
