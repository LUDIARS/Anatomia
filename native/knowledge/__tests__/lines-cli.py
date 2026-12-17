"""Offline checks for scene definition lines versus independently pinned code ranges."""
import json, shutil, subprocess, sys, tempfile
from pathlib import Path

assert not shutil.which('node')
exe, original = map(Path,sys.argv[1:])
root=Path(tempfile.mkdtemp())/'trees'
shutil.copytree(original,root)

def load(stem):
    return [json.loads(line) for line in Path(__file__).with_name(stem+'-cli.golden').read_text().splitlines()]

rows=load('lines')
assert len(rows)==12
views={r['name']:json.loads(r['expected']['stdout']) for r in rows[1::2]}
assert len({v['manifest']['knowledgeHead'] for v in views.values()})==6
assert len({v['manifest']['sourceRevision'] for v in views.values()})==3
single=json.loads(load('files')[-1]['expected']['stdout'])['scenes'][0]['entryCodeSymbolIds']
assert len(single)==3
for name,(first,last) in dict(lf=(2,4),crlf=(2,4),fixed=(1,1),shifted=(11,13),reverse=(2,4),duplicate=(2,4)).items():
    scene=views[name]['scenes'][0]
    assert scene['entryCodeSymbolIds']==scene['reachedCodeSymbolIds']==(single[:2] if name=='duplicate' else single)
    span=scene['sourceAnchor']
    assert (span['startLine'],span['endLine'])==(first,last)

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
refused=dict(status=2,stdout='',stderr='')
for row in rows[1::2]:
    for other in views:
        if row['name']!=other: assert run(other,row)==refused
faults=0
def fault(file,old,new):
    global faults
    raw=file.read_bytes()
    assert old in raw and old!=new
    file.write_bytes(raw.replace(old,new,1))
    try:
        for row in rows[:2]:
            assert run('lf',row)==refused
            faults+=1
    finally: file.write_bytes(raw)

base=root/'lf'
for source in (base/'ui').glob('*.ts'):
    fault(source,b'\n',b'\r\n')
    fault(source,b'function',b'\nfunction')
data=base/'spec/data'
log=data/'domain-map/demo.knowledge.jsonl'
generated=data/'generated/anatomia'
for first,last in [(1,3),(2,4),(0,2)]:
    span=f'"sourceRange":{{"endLine":{last},"startLine":{first}}}'.encode()
    for changed in [span.replace(b'endLine":'+str(last).encode(),b'endLine":0'),
                    span.replace(b'startLine":'+str(first).encode(),b'startLine":9')]:
        fault(log,span,changed)
for path,start in [('page',1),('panel',2),('actions',0)]:
    fault(generated/'scene-edges.jsonl',f'ui/{path}.ts:{start}'.encode(),f'ui/{path}.ts:{start+1}'.encode())
manifest=generated/'scene-manifest.json'
fault(manifest,b'"startLine":2',b'"startLine":1')
fault(manifest,b'"endLine":4',b'"endLine":3')
md,=(generated/'scenes').glob('*.md')
fault(md,b'ui/page.ts:2',b'ui/page.ts:1')
assert faults==36
check()
print('lines scenes: 12 matched, 30 cross-head and 36 corruption refusals; restoration and originals matched')
