"""Offline CLI assertions using copies of real Node writer outputs."""
import json,shutil,subprocess,sys,tempfile
from pathlib import Path

assert not shutil.which('node')
exe,original=map(Path,sys.argv[1:])
root=Path(tempfile.mkdtemp())/'snapshots'
shutil.copytree(original,root)
rows=[json.loads(x) for x in Path(__file__).with_name('scenes-cli.golden').read_text().splitlines()]
assert len(rows)==6 and len({r['expected']['stdout'] for r in rows})==5

def capture(base):
    return {f.relative_to(base):f.read_bytes() for f in base.rglob('*') if f.is_file()}
baseline=capture(original)
def run(state,pin,args):
    r=subprocess.run([exe,*pin,*args],cwd=root/state,input=b'',capture_output=True,timeout=5)
    assert not r.stderr,r.stderr
    return dict(status=r.returncode,stdout=r.stdout.decode(),stderr='')
def compare():
    for row in rows:
        assert run(row['state'],row['pin'],row['args'])==row['expected'],row
compare()
assert capture(root)==baseline
pin=rows[0]['pin']
cmd=['scenes','--project','demo']
refused=dict(status=2,stdout='',stderr='')
for options in [[],['-j'],['-p'],['-p','unknown'],['-p','demo','-j','--json'],
                ['-p','demo','--project','demo'],['-p','demo','--sync'],['-p','demo','../']]:
    assert run('current',pin,['scenes',*options])==refused
assert run('current',pin[:2]+['sha256:'+'0'*64,'--'],cmd)==refused
assert run('clear',pin,cmd)==refused
assert run('current',rows[-1]['pin'],cmd)==refused
# A verified previous generation is diagnostic-only.
stale=root/'stale'
shutil.copytree(root/'current',stale)
shutil.copyfile(root/'clear/data/domain-map/demo.knowledge.jsonl',stale/'data/domain-map/demo.knowledge.jsonl')
for options in [[],['--json']]:
    assert run('stale',rows[-1]['pin'],cmd+options)==refused
stale.rename(root.parent/'retired')
data=root/'current/data'
for file in [data/'domain-map/demo.knowledge.jsonl',data/'generated/anatomia/manifest.json',
             data/'generated/anatomia/scene-manifest.json']:
    raw=file.read_bytes()
    file.write_bytes(raw[:-1])
    assert run('current',pin,cmd+['--json'])==refused
    file.write_bytes(raw)
    mode=file.stat().st_mode & 0o777
    file.chmod(0)
    try: assert run('current',pin,cmd)==refused
    finally: file.chmod(mode)
    held=file.with_name(file.name+'.held')
    file.rename(held)
    file.symlink_to(held)
    try: assert run('current',pin,cmd)==refused
    finally:
        file.unlink()
        held.rename(file)
    file.rename(held)
    try: assert run('current',pin,cmd)==refused
    finally: held.rename(file)
note=root/'annotated/data/scene-annotations/note.md'
old=note.read_bytes()
note.write_bytes(old.replace(b'  label:',b'  knowledgeHead:'))
assert run('annotated',pin,cmd+['--json'])==refused
note.write_bytes(old)
compare()
assert capture(original)==capture(root)==baseline
print('scenes CLI: 6 calls, 5 distinct stdout, 8 arguments, 3 pins, 2 stale, 12 file faults, 1 annotation refused; restoration and original bytes matched')
