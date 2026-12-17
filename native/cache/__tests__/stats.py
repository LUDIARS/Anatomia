"""Only synthetic cache transcripts. No model, service or shared cache."""
from pathlib import Path
import json
import shutil
import subprocess
import sys
import tempfile

assert not shutil.which('node')
here=Path(__file__).resolve().parent
binary=Path(sys.argv[1]).resolve()
root=Path(tempfile.mkdtemp(prefix='stats-',dir=sys.argv[2]))
inputs=json.loads((here/'stats.inputs').read_bytes())
cases=[json.loads(line) for line in (here/'stats.golden').read_text().splitlines()]
for name,body in inputs.items():
    (root/(name+'.jsonl')).write_bytes(body.encode())

def run(args,**settings):
    env=dict(PATH='/nonexistent',HOME=str(root),TMPDIR=str(root),ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',
             UBSAN_OPTIONS='halt_on_error=1',**settings)
    return subprocess.run([binary,'cache-stats',*args],cwd=root,env=env,capture_output=True,timeout=5)

assert len(cases)==12
for case in cases:
    args=['--log',case['key']+'.jsonl']
    if case['json']: args.append('--json')
    result=run(args)
    assert result.returncode==0 and result.stdout==case['stdout'].encode() and not result.stderr,(case,result)
mixed=next(c['stdout'].encode() for c in cases if c['key']=='mixed' and c['json'])
assert run(['-j'],ANATOMIA_CACHE_LOG='mixed.jsonl').stdout==mixed
assert run(['-j','-l','mixed.jsonl'],ANATOMIA_CACHE_LOG='empty.jsonl').stdout==mixed
r=run([])
assert r.returncode==1 and r.stdout.startswith(b'no transcript:') and not r.stderr

def reject(args,**settings):
    r=run(args,**settings)
    assert r.returncode==2 and not r.stdout and r.stderr==b'Cache transcript unavailable or unsupported\n',r

valid=inputs['mixed']
line=valid.splitlines(True)[0]
for i,bad in enumerate([line[:-1],'{\n',line.replace('"kind":','"kind":"get","kind":'),
                        line.replace('true','1'),line.replace('"get"','"unknown"'),
                        line.replace('"s-b"','"constructor"'),line.replace('"s-b"','"123"'),
                        inputs['onlyusage'].replace('"inputTokens":0','"inputTokens":-1'),
                        inputs['onlyusage'].replace('"inputTokens":0','"inputTokens":100000001'),
                        ' '*4097+'\n','\n'*4096]):
    name='invalid'+str(i)+'.jsonl'
    (root/name).write_text(valid+bad)
    reject(['--log',name,'--json'])
(root/'link.jsonl').symlink_to('mixed.jsonl')
for name in ['missing.jsonl','link.jsonl','../mixed.jsonl',str(root/'mixed.jsonl')]:
    reject(['--log',name])
reject(['--log','mixed.jsonl'],ANATOMIA_COST_MODEL='other')
reject(['--log','mixed.jsonl','-l','empty.jsonl'])
for name,body in inputs.items():
    assert (root/(name+'.jsonl')).read_bytes()==body.encode()
print('12 Node CLI outputs matched, 2 log selection checks, no-log exit 1, 11 bad transcripts and 6 unsafe/unsupported requests rejected without stdout, inputs unchanged')
