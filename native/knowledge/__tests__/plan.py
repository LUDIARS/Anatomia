"""Read a disposable copy of the real Node fixture with no Node on PATH."""
from contextlib import contextmanager
from pathlib import Path
import json,shutil,subprocess,sys,tempfile

assert not shutil.which('node')
exe,original=map(Path,sys.argv[1:])
root=Path(tempfile.mkdtemp())/'demo'
shutil.copytree(original,root)
data=root/'spec/data'
folder=data/'ontology'
a,b=folder/'a.json',folder/'b.json'
manifest=data/'generated/anatomia/scene-manifest.json'
log=data/'domain-map/demo.knowledge.jsonl'
expected=[json.loads(line) for line in Path(__file__).with_name('plan.golden').read_text().splitlines()]
name='anatomia.knowledge.migration.plan'
def capture(base):
    return {f.relative_to(base):f.read_bytes() for f in base.rglob('*') if f.is_file()}
baseline=capture(original)
def send(p,method,params,notify=False):
    req=dict(jsonrpc='2.0',method=method,params=params)
    if not notify: req['id']=1
    p.stdin.write(json.dumps(req)+'\n')
    p.stdin.flush()
    if not notify: return json.loads(p.stdout.readline())
def plan(p,args=None):
    return send(p,'tools/call',dict(name=name,arguments=args or {}))['result']
failure=dict(isError=True,content=[dict(type='text',text='Migration plan unavailable')])
@contextmanager
def session():
    with subprocess.Popen([exe,'--plan'],cwd=root,text=True,stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE,stderr=subprocess.PIPE) as p:
        try:
            assert 'result' in send(p,'initialize',dict(protocolVersion='2025-11-25',capabilities={},
                                   clientInfo=dict(name='check',version='1')))
            send(p,'notifications/initialized',{},True)
            assert [x['name'] for x in send(p,'tools/list',{})['result']['tools']]==[name]
            yield p
        finally:
            p.stdin.close()
            assert p.wait(timeout=5)==0 and not p.stderr.read() and not p.stdout.read()
def reject_start():
    r=subprocess.run([exe,'--plan'],cwd=root,input=b'',capture_output=True,timeout=5)
    assert r.returncode==2 and not r.stdout and not r.stderr
with session() as p:
    assert plan(p)==expected[1] and plan(p,dict(project='demo'))==expected[1]
    for args in [dict(project='unknown'),dict(project=1),dict(apply=1),dict(path='other')]:
        assert plan(p,args)==failure
    for tool in ['anatomia.knowledge.migration.apply','anatomia.verify','anatomia.projects.analyze']:
        assert 'error' in send(p,'tools/call',dict(name=tool,arguments={}))
assert capture(root)==baseline
held=root.parent/'held'
b.rename(held)
with session() as p: assert plan(p)==expected[0]
held.rename(b)
for f in [a,manifest,log]:
    old=f.read_bytes()
    with session() as p:
        assert plan(p)==expected[1]
        f.write_bytes(old[:-1])
        f.write_bytes(old)
        assert plan(p)==failure and plan(p)==failure
    f.write_bytes(old[:-1])
    with session() as p: assert plan(p)==failure
    f.write_bytes(old)
for bad in [a.read_bytes(),b'{}',b.read_bytes().replace(b'[]',b'[1]')]:
    b.write_bytes(bad)
    with session() as p: assert plan(p)==failure
b.write_bytes(baseline[b.relative_to(root)])
for extra in [data/'demo.taxonomy.json',data/'demo.screens.json',data/'demo.scenes.json',
              root/'.anatomia',folder/'code.js',data/'scene-annotations']:
    extra.write_bytes(b'{}')
    reject_start()
    extra.unlink()
b.rename(held)
b.symlink_to(held)
reject_start()
b.unlink()
held.rename(b)
b.chmod(0)
reject_start()
b.chmod(0o600)
with session() as p: assert plan(p)==expected[1]
assert capture(root)==capture(original)==baseline
print('plan: 2 nonempty goldens, 4 bad arguments, 3 disabled tools, 6 invalid inputs, 8 startup refusals, 3 invalidations, restart and original bytes matched')
