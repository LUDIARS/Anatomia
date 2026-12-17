"""Exercise the registered code pages without a runtime Node installation."""
import json,shutil,subprocess,sys,tempfile
from pathlib import Path

assert not shutil.which('node')
exe,original=map(Path,sys.argv[1:])
root=Path(tempfile.mkdtemp())/'trees'
shutil.copytree(original,root)
rows=[json.loads(line) for line in Path(__file__).with_name('code-cli.golden').read_text().splitlines()]
assert len(rows)==6 and len({r['expected']['stdout'] for r in rows})==6

def capture(base):
    return {f.relative_to(base):f.read_bytes() for f in base.rglob('*') if f.is_file()}
baseline=capture(original)
def run(name,pin,args):
    proc=subprocess.run([exe,*pin,*args],cwd=root/name,input=b'',capture_output=True,timeout=5)
    return dict(status=proc.returncode,stdout=proc.stdout.decode(),stderr=proc.stderr.decode())
def check():
    for row in rows:
        assert run(row['name'],row['pin'],row['args'])==row['expected'],row['name']
    assert capture(root)==capture(original)==baseline
check()
pin=rows[-1]['pin']
args=rows[-1]['args']
def reject(p=pin,a=args):
    assert run('edit',p,a)==dict(status=2,stdout='',stderr='')
for prior in rows[0:4:2]:
    reject(prior['pin'])
    reject([pin[0],prior['pin'][1],*pin[2:]])
    reject([*pin[:2],prior['pin'][2],pin[3]])
for bad in [['scenes'],['scenes','-p','other'],['knowledge','status'],args+['-j']]:
    reject(pin,bad)
files=list((root/'edit').rglob('*'))
files=[f for f in files if f.is_file()]
assert len(files)==6
for f in files:
    raw=f.read_bytes()
    f.write_bytes(raw[:-1])
    reject()
    f.write_bytes(raw)
    mode=f.stat().st_mode & 0o777
    f.chmod(0)
    try: reject()
    finally: f.chmod(mode)
    held=root.parent/'held'
    f.rename(held)
    f.symlink_to(held)
    try: reject()
    finally:
        f.unlink()
        held.rename(f)
mixed=0
for path in files:
    raw=path.read_bytes()
    other=(root/'literal'/path.relative_to(root/'edit')).read_bytes()
    if raw==other: continue
    path.write_bytes(other)
    reject()
    mixed+=1
    path.write_bytes(raw)
assert mixed>=4
extra=root/'edit/ui/other.ts'
extra.write_text('function other() {}')
reject()
extra.unlink()
check()
print('code scenes: 6 goldens, 6 pin, 4 argument, 18 file, 1 extra source and',mixed,'mixed refusals; restoration and originals matched')
