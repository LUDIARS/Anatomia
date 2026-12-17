"""End-to-end local handoff only. No production discovery or atomicity assumed."""
import hashlib, json, os, shutil, subprocess, sys
from contextlib import contextmanager
from pathlib import Path
from tempfile import TemporaryDirectory

here=Path(__file__).resolve().parent
entry=here.parents[2]/'bin/anatomia-mcp.mjs'
data=(here.parents[1]/'cache/__tests__/git.golden').read_text().splitlines()
command=sys.argv[1]
printing=command=='--print'
offline='--offline' in sys.argv[2:]
if offline:
    assert not shutil.which('node')
    recorded=[json.loads(line) for line in (here/'reacquire.golden').read_text().splitlines()]
native_env={'PATH':'/nonexistent','ASAN_OPTIONS':'detect_leaks=1:halt_on_error=1','UBSAN_OPTIONS':'halt_on_error=1'}

def digest(file):
    return hashlib.sha256(file.read_bytes()).hexdigest()

def send(p,method,params,number=None):
    obj=dict(jsonrpc='2.0',method=method,params=params)
    if number is not None: obj['id']=number
    p.stdin.write(json.dumps(obj,separators=(',',':'))+'\n')
    p.stdin.flush()
    if number is not None:
        line=p.stdout.readline()
        assert line, "MCP process closed"
        response=json.loads(line)
        assert response['id']==number and 'result' in response,response
        return response['result']

@contextmanager
def server(args,env,cwd):
    with subprocess.Popen(args,env=env,cwd=cwd,text=True,stdin=subprocess.PIPE,stdout=subprocess.PIPE,
                          stderr=subprocess.PIPE) as p:
        try:
            send(p,'initialize',dict(protocolVersion='2025-11-25',capabilities={},
                 clientInfo=dict(name='local-read',version='1')),1)
            send(p,'notifications/initialized',{})
            yield p
        finally:
            p.stdin.close()
            status=p.wait(timeout=15)
            err=p.stderr.read()
            assert status==0 and not p.stdout.read() and (env!=native_env or not err),err
            if 'SNAPSHOT_EDIT' in env: assert err=='restored\n',err

def analyze(p):
    return send(p,'tools/call',{'name':'anatomia.projects.analyze','arguments':{'project':'sample'}},2)

def read_node():
    # Real Node launcher and normal persisted v1 registry. Never inherit provider settings.
    with server([shutil.which('node'),entry],node_env,home) as p:
        responses=[analyze(p),analyze(p)]
    assert [json.loads(r['content'][0]['text'])['cacheHit'] for r in responses]==[False,True]
    snap=json.loads((home/'cache/sample/snapshot.json').read_text())
    assert snap['version']==7 and snap['projectId']=='sample'
    fp=snap['fingerprint']
    assert len(fp)==32 and int(fp,16)>=0
    # Retain Node-only generated artifacts outside the strict native inventory.
    if (repo/'.anatomia').exists():
        (repo/'.anatomia').rename(temp/('generated-'+str(len(rows))))
    rows.append(responses)
    return fp,responses

def git(*args):
    return subprocess.check_output(['git',*args],cwd=repo,env=node_env).decode()

def acquire(fp):
    # Local test owner obtains stage 0 and checks for concurrent replacement.
    index=repo/'.git/index'
    before=(digest(registry),digest(index))
    pins=[]
    for row in git('ls-files','--stage','-z').split('\0')[:-1]:
        mode,oid,path=row.split(' ',2)
        assert mode=='100644' and path.startswith('0\t')
        pins.append(oid+':'+path[2:])
    assert before==(digest(registry),digest(index))
    return [command,'--isolated-git',before[1],'stub','embed','--registry='+before[0],
            '--project=sample','--fingerprint='+fp,*pins]

def refuse(args):
    r=subprocess.run(args,cwd=work,env=native_env,input=b'',capture_output=True,timeout=10)
    assert r.returncode==2 and not r.stdout and r.stderr==b'Isolated Git snapshot unavailable\n',r

def check_worktree(args):
    assert offline and sys.argv[3]=='--worktree'
    error={'isError':True,'content':[{'type':'text','text':'Project analysis unavailable'}]}
    for mode,path in [('worktree',source),('index',repo/'.git/index')]:
        before=digest(path)
        with server([sys.argv[4],*args[1:]],{**native_env,'SNAPSHOT_EDIT':mode},work) as p:
            assert analyze(p)==error and analyze(p)==error
        assert before==digest(path)
    for i,value in [(2,'0'*64),(4,'unknown'),(5,'0'*32),(6,'0'*64+':spec/domains/cache.json'),
                    (7,'0'*64+':src/cache/a.cpp'),(7,digest(source)+':src/../outside.cpp')]:
        bad=args.copy()
        bad[i]=value
        refuse(bad)
    refuse(args[:-1])
    other=source.with_name('not-approved.cpp')
    other.write_bytes(source.read_bytes())
    refuse(args)
    other.unlink()
    outside=temp/'outside.cpp'
    source.rename(outside)
    source.symlink_to(outside)
    refuse(args)
    source.unlink()
    source.hardlink_to(outside)
    refuse(args)
    source.unlink()
    outside.rename(source)
    source.chmod(0)
    try:
        assert not os.access(source,os.R_OK)
        refuse(args)
    finally:
        source.chmod(0o600)
    # No read of the card store or index required. Newly pinned, same bytes.
    (work/'cache').rename(temp/'cards')
    index=repo/'.git/index'
    index.chmod(0)
    with server(args,native_env,work) as p:
        assert [analyze(p),analyze(p)]==recorded[0]
        old=source.read_bytes()
        source.write_bytes(old+b' ')
        assert analyze(p)==error
        source.write_bytes(old)
        assert analyze(p)==error
    with server(args,native_env,work) as p:
        assert analyze(p)==recorded[0][0]
    print('8 worktree cases with 16 golden responses, 8 verify refusals, 4 strict refusals')
    print('11 startup refusals, 2 transient invalidations, warm invalidation and cold reacquisition')

def compare_trees():
    # Each row uses a new Node process so an old in-memory context cannot
    # explain which path was read. Only the private synthetic repo is staged.
    alt=source.with_name('renamed.cpp')
    initial=source.read_text()
    edited=initial+'int count() { return 42; }\n'
    project=dict(id='sample',name='Sample',rootPath=str(repo),addedAt='2026-01-02T03:04:05.000Z')
    registry.write_text(json.dumps(dict(version=1,selected='sample',projects=[project]),indent=2)+'\n')
    (home/'projects.json').write_bytes(registry.read_bytes())
    def update(path,body):
        other=alt if path==source else source
        if other.exists(): other.rename(path)
        path.write_text(body)
    table=[]
    if offline:
        oracle=[json.loads(line) for line in (here/'trees.golden').read_text().splitlines()]
        fingerprints=set()
        fingerprints_seen=[]
    for label,staged,worktree in [
        ('base',(source,initial),(source,initial)),
        ('worktree-only',(source,initial),(source,edited)),
        ('index-only',(source,edited),(source,initial)),
        ('both-edited',(source,edited),(source,edited)),
        ('rename-worktree',(source,initial),(alt,initial)),
        ('rename-index',(alt,initial),(source,initial)),
        ('rename-both',(alt,initial),(alt,initial)),
        ('restored',(source,initial),(source,initial))]:
        update(*staged)
        git('add','-A','--','src')
        update(*worktree)
        index=repo/'.git/index'
        prior=digest(index)
        if offline:
            path,body=worktree
            row=oracle[len(fingerprints_seen)]
            assert (label,path.name)==(row['case'],row['file'])
            expected=recorded[row['functions']-1]
            fp=hashlib.sha256((str(path)+'\0'+digest(path)+'\n').encode()).hexdigest()[:32]
            fingerprints.add(fp)
            fingerprints_seen.append(label)
            args=[command,'--isolated-worktree',digest(registry),'stub','sample',fp,
                  digest(ontology)+':spec/domains/cache.json',digest(path)+':'+str(path.relative_to(repo))]
            strict=acquire(fp)
            if staged!=worktree: refuse(strict)
            else:
                with server(strict,native_env,work) as p:
                    assert [analyze(p),analyze(p)]==expected
            with server(args,native_env,work) as p:
                assert [analyze(p),analyze(p)]==expected
                result=send(p,'tools/call',dict(name='anatomia.verify',arguments=dict(
                    project='sample',diff=json.loads(data[10]))),3)
                assert result.get('isError') is True,result
            assert digest(index)==prior and path.read_text()==body
            print(label,row['functions'],fp,'matched', 'strict matched' if staged==worktree else 'strict refused')
            continue
        fp,expected=read_node()
        assert digest(index)==prior
        actual=json.loads(expected[0]['content'][0]['text'])
        snap=json.loads((home/'cache/sample/snapshot.json').read_text())
        path,body=worktree
        assert actual['functions']==(1 if body==initial else 2)
        assert fp==hashlib.sha256((str(path)+'\0'+digest(path)+'\n').encode()).hexdigest()[:32]
        item=dict(case=label,file=path.name,functions=actual['functions'],merkle=snap['merkleHash'])
        table.append(item)
        if printing: continue
        args=acquire(fp)
        if staged!=worktree: refuse(args)
        else:
            with server(args,native_env,work) as p:
                assert [analyze(p),analyze(p)]==expected
        print(label,actual['functions'],'matched' if staged==worktree else 'rejected')
    if offline:
        assert len(fingerprints)==3 and len(fingerprints_seen)==len(oracle)==8
        check_worktree(args)
        return
    assert len({row['merkle'] for row in table})==3
    result=''.join(json.dumps(r,separators=(',',':'))+'\n' for r in table)
    if printing: sys.stdout.write(result)
    else:
        assert result==(here/'trees.golden').read_text()
        for mode,path in [('worktree',source),('index',repo/'.git/index')]:
            before=digest(path)
            with server([sys.argv[3],*args[1:]],{**native_env,'SNAPSHOT_EDIT':mode},work) as p:
                for _ in range(2):
                    assert analyze(p)=={'isError':True,'content':[{'type':'text','text':'Project analysis unavailable'}]}
            assert before==digest(path)
        print('8 Node tree/index cases, 4 matched, 4 refused, 2 mid-read edits restored and invalidated')

def approved():
    project=dict(id='sample',name='Sample',rootPath=str(repo),addedAt='2026-01-02T03:04:05.000Z')
    registry.write_text(json.dumps(dict(version=1,selected='sample',projects=[project]),indent=2)+'\n')
    (home/'projects.json').write_bytes(registry.read_bytes())
    git('-c','user.name=fixture','-c','user.email=test@example.invalid','-c','core.hooksPath=/dev/null','commit','-qm','base')
    source.write_text(source.read_text()+'int count() { return 42; }\n')
    git('add','--','src')
    source.write_text(source.read_text()+'int third() { return 3; }\n')
    assert len({git('show','HEAD:src/cache/a.cpp'),git('show',':src/cache/a.cpp'),source.read_text()})==3
    new=source.with_name('new.cpp')
    ignored=source.with_name('ignored.cpp')
    rules=repo/'.gitignore'
    oracle=here/'approved.golden'
    cases=[] if printing else [json.loads(s) for s in oracle.read_text().splitlines()]
    def pin(path):
        return digest(path)+':'+str(path.relative_to(repo))
    for n in range(3):
        if n==1:
            new.write_text('int extra() { return 4; }\n')
        if n==2:
            rules.write_text('/src/cache/ignored.cpp\n/src/cache/skip/\n/src/cache/a.cpp\n')
            git('-c','core.hooksPath=/dev/null','worktree','add','-q','--detach','src/linked','HEAD')
            for path in [ignored,source.parent/'skip/b.cpp',repo/'src/dist/b.cpp',
                         repo/'node_modules/b.cpp',repo/'src/.anatomia/b.cpp']:
                path.parent.mkdir(exist_ok=True)
                path.write_text('int excluded() { return 9; }\n')
            assert git('ls-files','--others','--exclude-standard','--','src/cache')=='src/cache/new.cpp\n'
        paths=[source,new] if n else [source]
        fp=hashlib.sha256(''.join(str(f)+'\0'+digest(f)+'\n' for f in paths).encode()).hexdigest()[:32]
        before=digest(repo/'.git/index')
        if not offline:
            actual,response=read_node()
            assert actual==fp,(actual,fp)
            assert json.loads(response[0]['content'][0]['text'])==dict(project='sample',files=len(paths),
                functions=len(paths)+2,cacheHit=False)
            if printing: print(json.dumps(response,separators=(',',':')))
            else: assert response==cases[n]
        else:
            args=[command,'--isolated-worktree',digest(registry),'stub','sample',fp,pin(ontology),*map(pin,paths)]
            if not n: refuse(acquire(fp))
            else: refuse(args[:-1])
            with server(args,native_env,work) as p:
                assert [analyze(p),analyze(p)]==cases[n]
                for name,params in [('verify',dict(project='sample',diff=json.loads(data[10]))),
                                    ('projects.analyze',dict(project='unknown'))]:
                    assert send(p,'tools/call',dict(name='anatomia.'+name,arguments=params),3).get('isError') is True
        assert before==digest(repo/'.git/index')
    if not offline: return
    for path in [ignored,repo/'src/dist/b.cpp',repo/'src/linked/src/cache/a.cpp']:
        refuse([*args,pin(path)])
    for path in [new,rules,repo/'src/linked/.git']:
        with server(args,native_env,work) as p:
            assert analyze(p)==cases[-1][0]
            saved=path.read_bytes()
            path.write_bytes(saved+b' ')
            path.write_bytes(saved)
            for _ in range(2):
                assert analyze(p)==dict(isError=True,content=[dict(type='text',text='Project analysis unavailable')])
    with server(args,native_env,work) as p:
        assert analyze(p)==cases[-1][0]
    # Keep the digest and fingerprint valid so each rejection exercises selection.
    saved=rules.read_bytes()
    rules.write_text('/src/cache/new.cpp\n/src/cache/ignored.cpp\n/src/cache/skip/\n')
    refuse(args)
    rules.write_bytes(saved)
    index=repo/'.git/index'
    for path in [index,rules,new]:
        mode=path.stat().st_mode
        path.chmod(0)
        try: refuse(args)
        finally: path.chmod(mode)
    new.write_text('int extra() { return 5; }\n')
    refuse(args)
    refuse([*args[:-1],pin(new)])
    args[5]=hashlib.sha256(''.join(str(f)+'\0'+digest(f)+'\n' for f in paths).encode()).hexdigest()[:32]
    refuse(args)
    with server([*args[:-1],pin(new)],native_env,work) as p:
        assert [analyze(p),analyze(p)]==cases[-1]
    print('selection: ignored with valid pins, three denied reads, stale fingerprint or digest refused, fresh pair accepted')
    print('approved: distinct HEAD/index/worktree, new, ignored, tracked override, generated, linked; 6 replies, 3 restorations, reacquisition')

with TemporaryDirectory() as tmp:
    temp=Path(tmp)
    home=temp/'home'
    work=temp/'isolated'
    repo=work/'repo'
    source=repo/'src/cache/a.cpp'
    ontology=repo/'spec/domains/cache.json'
    registry=work/'projects.json'
    for d in [home,source.parent,ontology.parent,work/'cache']: d.mkdir(parents=True)
    for r in data[49:]: (work/'cache'/r[:69]).write_text(r[70:])
    node_env=dict(PATH=os.environ['PATH'],HOME=tmp,GIT_CONFIG_NOSYSTEM='1',GIT_CONFIG_GLOBAL='/dev/null',
                  ANATOMIA_HOME=str(home),ANATOMIA_LLM_BACKEND='stub',ANATOMIA_VESTIGIUM='0')
    source.write_text('\n'.join(data[1:4])+'\n')
    ontology.write_text(data[0])
    git('init','-q','--object-format=sha1')
    git('add','--','src','spec')
    rows=[]
    if "--approved" in sys.argv[2:]:
        approved()
        sys.exit(0)
    if "--matrix" in sys.argv[2:] or "--worktree" in sys.argv[2:]:
        compare_trees()
        sys.exit(0)
    previous=None
    for phase in range(5):
        if phase in (0,3):
            project=dict(id='sample',name='Sample',rootPath=str(repo))
            if phase==3:
                project.update(ontologyDir=str(ontology.parent),specDirs=[str(repo/'spec')])
            project['addedAt']='2026-01-02T03:04:05.000Z'
            registry.write_text(json.dumps(dict(version=1,selected='sample',projects=[project]),indent=2)+'\n')
            (home/'projects.json').write_bytes(registry.read_bytes())
        inputs=[source] if phase<3 else [source,ontology]
        stamps=''.join(str(f)+'\0'+digest(f)+'\n' for f in sorted(inputs))
        local=hashlib.sha256(stamps.encode()).hexdigest()[:32]
        if offline:
            fp,expected=local,recorded[phase]
            rows.append(expected)
        else:
            fp,expected=read_node()
            assert fp==local
        assert registry.read_bytes()==(home/'projects.json').read_bytes()
        if previous:
            assert (fp==previous)==(phase==2),phase
        print('phase',phase,'offline fingerprint' if offline else 'Node v7 fingerprint',fp,'files/functions',json.loads(expected[0]['content'][0]['text']),file=sys.stderr)
        args=acquire(fp)
        if not printing:
            if previous:
                refuse(old)
                if previous!=fp: refuse(acquire(previous))
            refuse(acquire('0'*32))
            with server(args,native_env,work) as p:
                assert [analyze(p),analyze(p)]==expected
                if phase==4: break
                if phase==0: source.write_text(source.read_text()+'int count() { return 42; }\n')
                elif phase in (1,3): ontology.write_text(ontology.read_text()+' ')
                else: registry.write_text(registry.read_text()+' ')
                rejected=analyze(p)
                assert rejected=={'isError':True,'content':[{'type':'text','text':'Project analysis unavailable'}]}
                assert analyze(p)==rejected
        elif phase==0: source.write_text(source.read_text()+'int count() { return 42; }\n')
        elif phase in (1,3): ontology.write_text(ontology.read_text()+' ')
        git('add','--','src','spec')
        previous,old=fp,args
    result=''.join(json.dumps(r,separators=(',',':'))+'\n' for r in rows)
    if printing: sys.stdout.write(result)
    else:
        assert result==(here/'reacquire.golden').read_text()
        print('5 local acquisitions, 10 exact Node stdio responses, 4 invalidations, stale pins and 8 fingerprint mismatches rejected')
