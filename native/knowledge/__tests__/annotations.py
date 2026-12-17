"""Read a disposable copy of the real Node fixture with no Node on PATH."""
from contextlib import contextmanager
from pathlib import Path
import json,shutil,subprocess,sys,tempfile

assert not shutil.which('node')
exe,original=map(Path,sys.argv[1:])
root=Path(tempfile.mkdtemp())/'demo'
shutil.copytree(original,root)
data=root/'data'
folder=data/'scene-annotations'
a,b=folder/'a.md',folder/'b.md'
manifest=data/'generated/anatomia/scene-manifest.json'
log=data/'domain-map/demo.knowledge.jsonl'
expected=[json.loads(line) for line in Path(__file__).with_name('annotations.golden').read_text().splitlines()]
name='anatomia.scenes'
reference=json.loads(expected[0]['content'][0]['text'])['manifest']
args=['--snapshot',reference['knowledgeHead'],reference['sourceRevision']]
def capture(base):
    return {f.relative_to(base):f.read_bytes() for f in base.rglob('*') if f.is_file()}
baseline=capture(original)
def send(p,method,params,notify=False):
    req=dict(jsonrpc='2.0',method=method,params=params)
    if not notify: req['id']=1
    p.stdin.write(json.dumps(req)+'\n')
    p.stdin.flush()
    if not notify: return json.loads(p.stdout.readline())
def scenes(p,args=None):
    return send(p,'tools/call',dict(name=name,arguments=args or {}))['result']
failure=dict(isError=True,content=[dict(type='text',text='Scene inspection unavailable')])
@contextmanager
def session():
    with subprocess.Popen([exe,*args],cwd=root,text=True,stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE,stderr=subprocess.PIPE) as p:
        try:
            assert 'result' in send(p,'initialize',dict(protocolVersion='2025-11-25',capabilities={},
                                   clientInfo=dict(name='check',version='1')))
            send(p,'notifications/initialized',{},True)
            assert [x['name'] for x in send(p,'tools/list',{})['result']['tools']]==[name,'anatomia.knowledge.status']
            yield p
        finally:
            p.stdin.close()
            assert p.wait(timeout=5)==0 and not p.stderr.read() and not p.stdout.read()
def rejected():
    with session() as p:
        assert scenes(p)==failure
        assert send(p,'tools/call',dict(name='anatomia.knowledge.status',arguments={}))['result']==failure
with session() as p:
    assert scenes(p)==expected[1] and scenes(p,dict(project='demo'))==expected[1]
    assert scenes(p,dict(project='other'))==failure
assert capture(root)==baseline
held=root.parent/'held'
b.rename(held)
with session() as p: assert scenes(p)==expected[0]
held.rename(b)
old=b.read_bytes()
for bad in [a.read_bytes(),old[:-1],old.replace(b'scene:demo',b'scene:other'),
            old.replace(b'  label:',b'  knowledgeHead:'),old.replace(b'Pricing',b'\xff'),
            old.replace(b'Pricing',b'X'*513),old.replace(b'service: "demo"',b'service: "other"'),
            old.replace(b'  label:',b'  label: "x"\n  label:'),b'x'*4097]:
    assert bad!=old
    b.write_bytes(bad)
    rejected()
b.write_bytes(old)
b.rename(held)
b.symlink_to(held)
rejected()
b.rename(root.parent/'saved-link')
held.rename(b)
b.chmod(0)
rejected()
b.chmod(0o600)
for f in [manifest,log]:
    raw=f.read_bytes()
    f.write_bytes(raw[:-1])
    rejected()
    f.write_bytes(raw)
for f in [a,manifest,log]:
    with session() as p:
        assert scenes(p)==expected[1]
        raw=f.read_bytes()
        f.write_bytes(raw[:-1])
        f.write_bytes(raw)
        assert scenes(p)==failure and scenes(p)==failure
with session() as p: assert scenes(p)==expected[1]
assert capture(root)==capture(original)==baseline
print('annotations: 2 nonempty goldens, unknown project refused, 13 faults x scenes/status, 3 invalidations, restart and original bytes matched')
