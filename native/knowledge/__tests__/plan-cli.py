"""Use only a private copy of the Node writer inputs."""
import json,shutil,subprocess,sys,tempfile
from pathlib import Path

assert not shutil.which('node')
exe,original=map(Path,sys.argv[1:])
root=Path(tempfile.mkdtemp())/'snapshots'
shutil.copytree(original,root)
rows=[json.loads(line) for line in Path(__file__).with_name('plan-cli.golden').read_text().splitlines()]
assert len(rows)==6 and len({row['expected']['stdout'] for row in rows})==2

def capture(base):
    return {f.relative_to(base):f.read_bytes() for f in base.rglob('*') if f.is_file()}
baseline=capture(original)
def run(count,args):
    r=subprocess.run([exe,'--plan','--',*args],cwd=root/str(count),input=b'',capture_output=True,timeout=5)
    assert not r.stderr,r.stderr
    return dict(status=r.returncode,stdout=r.stdout.decode(),stderr='')
def compare():
    for row in rows:
        assert run(row['count'],row['args'])==row['expected']
compare()
assert capture(root)==baseline
cmd=['knowledge','migration-plan']
refused=dict(status=2,stdout='',stderr='')
for args in [cmd+['--apply'],cmd+['-p','other'],cmd+['-p'],cmd+['--json','-j'],
             cmd+['--project','demo','-p','demo'],cmd+['--path','../'],
             ['knowledge','status'],['knowledge','migration-apply'],['scenes','--project','demo']]:
    assert run(2,args)==refused
data=root/'2/spec/data'
a,b=data/'ontology/a.json',data/'ontology/b.json'
for file in [b,data/'domain-map/demo.knowledge.jsonl',data/'generated/anatomia/manifest.json',
             data/'generated/anatomia/scene-manifest.json']:
    raw=file.read_bytes()
    file.write_bytes(raw[:-1])
    assert run(2,cmd)==refused
    file.write_bytes(raw)
    mode=file.stat().st_mode & 0o777
    file.chmod(0)
    try: assert run(2,cmd)==refused
    finally: file.chmod(mode)
    held=root.parent/'held'
    file.rename(held)
    file.symlink_to(held)
    try: assert run(2,cmd)==refused
    finally:
        file.unlink()
        held.rename(file)
for extra in [data/'demo.scenes.json',data/'demo.taxonomy.json',data/'demo.screens.json',
              data/'ontology/script.js',root/'2/.anatomia']:
    extra.write_bytes(b'{}')
    try: assert run(2,cmd)==refused
    finally: extra.unlink()
old=b.read_bytes()
for bad in [a.read_bytes(),b'[]',old.replace(b'[]',b'[1]')]:
    b.write_bytes(bad)
    assert run(2,cmd)==refused
b.write_bytes(old)
compare()
assert capture(original)==capture(root)==baseline
print('plan CLI: 6 calls, 2 distinct drafts; 9 argument, 12 file, 5 inventory and 3 definition refusals; restored bytes and originals matched')
