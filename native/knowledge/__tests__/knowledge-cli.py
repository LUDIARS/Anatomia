"""Offline CLI assertions using copies of real Node writer outputs."""
import json,shutil,subprocess,sys,tempfile
from pathlib import Path

assert not shutil.which('node')
exe,original=map(Path,sys.argv[1:])
root=Path(tempfile.mkdtemp())/'snapshots'
shutil.copytree(original,root)
rows=[json.loads(x) for x in Path(__file__).with_name('knowledge-cli.golden').read_text().splitlines()]
assert len(rows)==9 and len({r['expected']['stdout'] for r in rows})==6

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
cmd=['knowledge','status']
refused=dict(status=2,stdout='',stderr='')
for extra in [['--project','other'],['-p'],['--apply'],['-j','--json'],['--project','demo','-p','demo'],['--path','../']]:
    assert run('current',pin,cmd+extra)==refused
assert run('current',pin,['knowledge','migration-plan'])==refused
assert run('current',pin[:2]+['sha256:'+'0'*64,'--'],cmd)==refused
assert run('stale',pin,cmd)==refused
assert run('current',rows[-1]['pin'],cmd)==refused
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
compare()
assert capture(original)==capture(root)==baseline
print('knowledge status CLI: 9 calls, 6 distinct stdout, 7 argument and 3 pin refusals, 9 corrupt/permission/link refusals, restoration and original bytes matched')
