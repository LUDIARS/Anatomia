from pathlib import Path
import subprocess as sp,sys,tempfile
git='/usr/bin/git'
exe=Path(sys.argv[1]).resolve()
env=dict(PATH='/nonexistent',GIT_CONFIG_GLOBAL='/dev/null',GIT_CONFIG_NOSYSTEM='1',
         GIT_AUTHOR_NAME='fixture',GIT_COMMITTER_NAME='fixture',
         GIT_AUTHOR_EMAIL='fixture@example.invalid',GIT_COMMITTER_EMAIL='fixture@example.invalid')
with tempfile.TemporaryDirectory() as tmp:
    def run(*cmd,code=0):
        p=sp.run(cmd,cwd=tmp,env=env,capture_output=True,timeout=10)
        if p.returncode!=code: raise RuntimeError(cmd,p.returncode,p.stderr)
        return p
    def g(*args):
        return run(git,'-c','core.hooksPath=/dev/null',*args).stdout.decode().strip()
    root=Path(tmp)
    src=root/'same.cpp'
    def commit(text):
        src.write_text(text)
        g('add','same.cpp')
        g('commit','-qm','fixture')
        return g('rev-parse','HEAD')
    g('init','--template=','-q','-b','main')
    (root/'.git/config').write_text('')
    fork=commit('int same(int x){return x+1;}\nint gone(){return 2;}\n')
    g('branch','topic')
    tip=commit('int same(int x){return x;}\nint gone(){return 2;}\n')
    g('switch','-q','topic')
    text='int same(int x){return x;}\nint caller(int x){return same(x);}\n'
    head=commit(text)
    if exe.name=='unit':
        for ref in ['main',tip]:
            print(run(exe,tmp,ref,fork,head).stdout.decode().strip(),ref[:6])
        sys.exit()
    def reject(label,*args,missing=False):
        p=run(exe,*args,code=2)
        expected=b'domain, spec and architecture evidence incomplete' if missing else b'unsupported command or unverified input'
        if p.stdout or expected not in p.stderr: raise RuntimeError(label,p)
        print('PASS reject',label,'exit 2 stdout 0')
    args=['pr-review','--repo',tmp,'--base','main','--json']
    reject('advisory incomplete',*args,missing=True)
    reject('enforced incomplete',*args,'--enforce-dual-layer-domain-gate',missing=True)
    reject('unknown ref',*args[:4],'unknown','--json')
    reject('option as ref',*args[:4],'--help','--json')
    reject('missing JSON',*args[:-1])
    reject('project option',*args,'--project','fake')
    reject('registry', 'project','list')
    reject('review','review','--repo',tmp,'--json')
    src.write_text(text+'\n')
    reject('dirty',*args)
    g('add','same.cpp')
    src.write_text(text)
    reject('index only',*args)
    g('add','same.cpp')
    commit('int same(int x){return unknown(x); }\n')
    reject('unresolved call',*args)
    commit('int broken( {\n')
    reject('syntax error',*args)
    commit(text)
    (root/'other.cpp').write_text('int f(){return 4;}\n')
    reject('untracked',*args)
    g('add','other.cpp')
    g('commit','-qm','added')
    reject('file set changed',*args)
