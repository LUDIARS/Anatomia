"""Compare project list and saved spec settings using one pinned v1 registry."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

here=Path(__file__).resolve().parent
golden=here/'project_cli.golden'
data=(here.parents[1]/'cache/__tests__/git.golden').read_text().splitlines()
root=Path(tempfile.mkdtemp(prefix='registry-',dir=Path(sys.argv[2]).resolve()))
repo=root/'repo'
registry=root/'projects.json'
env=dict(PATH=os.environ['PATH'],HOME=str(root),TMPDIR=str(root),ANATOMIA_HOME=str(root),
         ANATOMIA_VESTIGIUM='0',ANATOMIA_LLM_BACKEND='stub',GIT_CONFIG_NOSYSTEM='1',GIT_CONFIG_GLOBAL='/dev/null')
for d in [root/'other',repo/'src/cache',repo/'spec/domains',root/'cache']: d.mkdir(parents=True)
source=repo/'src/cache/a.cpp'
source.write_text('\n'.join(data[1:4])+'\n')
ontology=repo/'spec/domains/cache.json'
ontology.write_text(data[0])
for r in data[49:]: (root/'cache'/r[:69]).write_text(r[70:])

def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

def save(kind):
    first=dict(id='other',name='Same, [Name]',rootPath=str(root/'other'),addedAt='2026-01-02T03:04:05.000Z')
    second=dict(id='sample',name=first['name'],rootPath=str(repo),addedAt=first['addedAt'])
    if kind!='plain':
        second.update(languages=['cpp','typescript'],specDirs=[str(repo/'spec')],specDirsAuto=kind=='auto',
                      ontologyDir=str(ontology.parent),knowledgeWriteRoot=str(repo/'spec'))
    registry.write_text(json.dumps(dict(version=1,selected='other' if kind=='configured' else 'sample',
                                        projects=[first,second]),indent=2)+'\n')

def run(args):
    return subprocess.run(args,env=env,cwd=root,input=b'',capture_output=True,timeout=25)

cases=[]
for kind in ['plain','configured','auto']:
    cases.extend((kind,['project','list',*flags]) for flags in [[],['--json']])
    if kind!='plain':
        cases.extend((kind,['project','spec',*flags]) for flags in
                     [['sample'],['-j','sample'] if kind=='configured' else ['--json']])

if sys.argv[1] in ('--node','--print'):
    rows=[]
    for kind,args in cases:
        save(kind)
        before=digest(registry)
        r=run(['node',here.parents[2]/'bin/anatomia.mjs',*args])
        assert r.returncode==0 and r.stdout.endswith(b'\n') and digest(registry)==before,r
        rows.append(json.dumps([kind,args,r.stdout.decode().replace(str(root),'<ROOT>')],separators=(',',':')))
    result='\n'.join(rows)+'\n'
    if sys.argv[1]=='--print': sys.stdout.write(result)
    else: assert result==golden.read_text()
    sys.exit(0)

assert not shutil.which('node')
binary=Path(sys.argv[1]).resolve()
probe=Path(sys.argv[3]).resolve()
env.update(ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',UBSAN_OPTIONS='halt_on_error=1')
def git(*args):
    return subprocess.check_output(['git',*args],cwd=repo,env=env)
git('init','-q','--object-format=sha1')
git('add','--','src','spec')
index=repo/'.git/index'
blobs=[r.split()[1]+':'+r.split('\t')[1] for r in
       git('ls-files','--stage','-z').decode().split('\0')[:-1]]
def pins():
    return ['--isolated-git',digest(index),'stub','embed','--registry='+digest(registry),'--project=sample',*blobs]
def state():
    return [digest(f) for f in [source,index,ontology,*sorted((root/'cache').iterdir())]]
before=state()
oracle=[json.loads(r) for r in golden.read_text().splitlines()]
assert [(k,a) for k,a,_ in oracle]==cases and len(oracle)==10
for kind,args,expected in oracle:
    save(kind)
    prior=digest(registry)
    r=run([binary,*pins(),'--',*args])
    assert not r.returncode and not r.stderr and r.stdout==expected.replace('<ROOT>',str(root)).encode(),r
    assert digest(registry)==prior and before==state()

def refuse(args,options=None,exe=binary):
    prior=digest(registry)
    r=run([exe,*(options or pins()),'--','project',*args])
    assert r.returncode==2 and not r.stdout and r.stderr in (
        b'',b'Project metadata unavailable\n',b'injected\nProject metadata unavailable\n'),r
    if exe==probe: assert r.stderr.startswith(b'injected\n')
    assert digest(registry)==prior

save('configured')
for bad in [[],['add'],['remove','sample'],['analyze','sample'],['list','other'],
            ['list','--json','-j'],['spec'],['spec','other'],['spec','absent'],
            ['spec','sample','--clear'],['spec','sample','--set','spec'],['spec','sample','sample']]:
    refuse(bad)
old=pins()
save('plain')
refuse(['spec','sample'])
refuse(['list'],old)
save('auto')
for action in [['list'],['spec','sample']]:
    refuse(action,exe=probe)
    bad=pins()
    bad[1]='0'*64
    refuse(action,bad)
    refuse(action,['--isolated-worktree',digest(registry),'stub','sample','0'*32,
                   digest(source)+':src/cache/a.cpp',digest(ontology)+':spec/domains/cache.json'])
    saved=source.read_bytes()
    source.write_bytes(saved+b' ')
    refuse(action)
    source.write_bytes(saved)
for invalid in [registry.read_text().replace('"other"','"sample"',1),
                registry.read_text().replace(str(repo/'spec')+'"',str(root/'other')+'"'),
                registry.read_text()[:-5]]:
    registry.write_text(invalid)
    refuse(['list'])
    refuse(['spec','sample'])
save('auto')
r=run([binary,*pins(),'--',*oracle[-1][1]])
assert r.returncode==0 and r.stdout==oracle[-1][2].replace('<ROOT>',str(root)).encode()
assert before==state()
print('project-cli: 10 exact Node outputs, 12 argument/binding refusals, no settings and stale registry, 6 malformed/out-of-scope refusals, 2 transient swaps, 6 index/worktree/drift refusals, fresh restart and unchanged inputs')
