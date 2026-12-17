"""Compare direct projections and reject mixtures even when displayed counts agree."""
import json,shutil,subprocess,sys,tempfile
from pathlib import Path

assert not shutil.which('node')
exe,original=map(Path,sys.argv[1:])
root=Path(tempfile.mkdtemp())/'trees'
shutil.copytree(original,root)
rows=[json.loads(line) for line in Path(__file__).with_name('direct-cli.golden').read_text().splitlines()]
assert len(rows)==8
views=[json.loads(row['expected']['stdout']) for row in rows[1::2]]
assert views[0]['scenes']==views[1]['scenes']==views[2]['scenes']
assert len({v['manifest']['definitionFingerprint'] for v in views})==4
assert len({v['manifest']['knowledgeHead'] for v in views})==4
assert len({v['manifest']['sourceRevision'] for v in views})==1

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
check()
print('direct scenes: 8 matched, 12 cross-head and 13 x 2 corruption refusals; restoration and originals matched')
