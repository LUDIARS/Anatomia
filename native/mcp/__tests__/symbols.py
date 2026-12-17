"""Compare registered symbol CLI stdout byte-for-byte against bin/anatomia.mjs."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory

here=Path(__file__).resolve().parent
fixture=here/'symbols.golden'
source=json.loads((here/'graph.golden').read_text().splitlines()[0])['sources']
data=(here.parents[1]/'cache/__tests__/git.golden').read_text().splitlines()
queries=[
    ['find','twin','--project','sample'],
    ['find','--mode','prefix','T','--limit','1','-j','-p','sample'],
    ['find','WIN','--project','sample','--mode','substring','--json'],
    ['find','absent','-p','sample'],
    ['callers','twin','-p','sample','--json'],
    ['callers','931946c26ba048eb','-p','sample'],
    ['callers','base','--limit','1','--project','sample'],
    ['callees','entry','--project','sample','--json'],
    ['callees','entry','--project','sample','--limit','1'],
    ['callees','ffffffffffffffff','-p','sample','--json'],
]
def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

def run(cmd):
    return subprocess.run(cmd,env=env,cwd=root,input=b'',capture_output=True,timeout=30)

with TemporaryDirectory() as tmp:
    root=Path(tmp)
    repo=root/'repo'
    registry=root/'projects.json'
    env=dict(PATH=os.environ['PATH'],HOME=tmp,TMPDIR=tmp,GIT_CONFIG_NOSYSTEM='1',GIT_CONFIG_GLOBAL='/dev/null')
    def git(*args):
        return subprocess.check_output(['git',*args],env=env,cwd=repo)
    for d in [repo/'src/cache',repo/'spec/domains',root/'cache']: d.mkdir(parents=True)
    for name,lines in source.items():
        (repo/'src/cache'/name).write_text('\n'.join(lines)+'\n')
    (repo/'spec/domains/cache.json').write_text(data[0])
    for r in data[49:]: (root/'cache'/r[:69]).write_text(r[70:])
    project=dict(id='sample',name='Sample',rootPath=str(repo),addedAt='2026-01-02T03:04:05.000Z')
    registry.write_text(json.dumps(dict(version=1,selected='sample',projects=[project])))
    git('init','-q','--object-format=sha1')
    git('add','--','src','spec')
    if sys.argv[1] in ('--print','--node'):
        home=root/'home'
        home.mkdir()
        (home/'projects.json').write_bytes(registry.read_bytes())
        env.update(ANATOMIA_HOME=str(home),ANATOMIA_LLM_BACKEND='stub',ANATOMIA_VESTIGIUM='0')
        rows=[]
        for args in queries:
            result=run(['node',here.parents[2]/'bin/anatomia.mjs',*args])
            assert result.returncode==0 and result.stdout.endswith(b'\n'),result
            rows.append(json.dumps([args,result.stdout.decode().replace(str(repo),'<ROOT>')],separators=(',',':')))
        text='\n'.join(rows)+'\n'
        if sys.argv[1]=='--print': sys.stdout.write(text)
        else: assert text==fixture.read_text()
        sys.exit(0)

    assert not shutil.which('node')
    binary,probe=map(lambda p: str(Path(p).resolve()),sys.argv[1:3])
    def snapshot():
        git('add','-A','--','src','spec')
        pins=[row.split()[1]+':'+row.split('\t')[1] for row in
              git('ls-files','--stage','-z').decode().split('\0')[:-1]]
        return ['--isolated-git',digest(repo/'.git/index'),'stub','embed',
                '--registry='+digest(registry),'--project=sample',*pins]
    opts=snapshot()
    env.update(ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',UBSAN_OPTIONS='halt_on_error=1')
    golden=[json.loads(line) for line in fixture.read_text().splitlines()]
    assert [args for args,_ in golden]==queries
    def state():
        return {p:digest(p) for p in [registry,repo/'.git/index',*(root/'cache').iterdir(),
                                     *(repo/'src/cache').iterdir()]}
    original=state()
    for args,expected in golden:
        res=run([binary,*opts,'--',*args])
        assert res.returncode==0 and not res.stderr and res.stdout==expected.replace('<ROOT>',str(repo)).encode(),res
    def denied(args,pins=opts,exe=binary):
        res=run([exe,*pins,'--',*args])
        assert res.returncode==2 and not res.stdout and res.stderr in (
            b'',b'Symbol lookup unavailable\n',b'Isolated Git snapshot unavailable\n',
            b'injected\nSymbol lookup unavailable\n'),res
        if exe==probe: assert res.stderr.startswith(b'injected\n')
    ok=queries[0]
    for bad in [[],['find','twin'],['find','twin','-p','other'],['find','twin','-p','Sample'],
                [*ok,'--repo',str(repo)],[*ok,'-p','sample'],[*ok,'--limit','0'],
                [*ok,'--limit','1x'],[*ok,'--mode','regex'],[*ok,'second'],
                ['impact','931946c26ba048eb','-p','sample'],[*ok,'--json','-j']]:
        denied(bad)
    denied(ok,exe=probe)
    assert original==state()
    denied(ok,[*opts[:1],'0'*64,*opts[2:]])
    file=repo/'src/cache/a.cpp'
    fingerprint=hashlib.sha256(''.join(str(p)+'\0'+digest(p)+'\n' for p in
                               sorted((repo/'src/cache').iterdir())).encode()).hexdigest()[:32]
    paths=[repo/'spec/domains/cache.json',*sorted((repo/'src/cache').iterdir())]
    wt=['--isolated-worktree',digest(registry),'stub','sample',fingerprint,
        *(digest(p)+':'+str(p.relative_to(repo)) for p in paths)]
    denied(ok,wt)
    saved=file.read_bytes()
    file.write_bytes(saved+b' ')
    denied(ok)
    file.write_bytes(saved)
    assert run([binary,*opts,'--',*ok]).stdout==golden[0][1].replace('<ROOT>',str(repo)).encode()
    (repo/'src/cache/bad.cpp').write_text('int bad(int x) { return unresolved(x); }\n')
    denied(ok,snapshot())
    print('symbols: 10 exact Node CLI outputs, 12 argument refusals, registry swap, index, worktree, drift and incomplete graph refused, fresh restart, cards unchanged')
