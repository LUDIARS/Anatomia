"""Synthetic Git index, fixed old Node responses, no production configuration."""
import hashlib, json, os, subprocess, sys
from pathlib import Path
from tempfile import TemporaryDirectory
from contextlib import contextmanager

binary,probe=map(lambda p: str(Path(p).resolve()),sys.argv[1:3])
measure=len(sys.argv)==4
history_size=int(sys.argv[3]) if measure else 196608
assert history_size in (196608,2097152,8388608)
data=(Path(__file__).resolve().parents[2]/'cache/__tests__/git.golden').read_text().splitlines()
patches=[json.loads(s) for s in data[10:19]+data[28:49]]
results=[json.loads(s) for s in data[19:28]]
error={'isError':True,'content':[{'type':'text','text':'Cached verification unavailable'}]}
env={'PATH':'/nonexistent','ASAN_OPTIONS':'detect_leaks=1:halt_on_error=1','UBSAN_OPTIONS':'halt_on_error=1'}

def git(*args):
    return subprocess.check_output(['git',*args],cwd=repo,env={'HOME':str(root),'PATH':os.environ['PATH'],
        'GIT_CONFIG_NOSYSTEM':'1','GIT_CONFIG_GLOBAL':'/dev/null'})

def sha(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()

def send(p,method,params,i=None):
    obj={'jsonrpc':'2.0','method':method,'params':params}
    if i is not None: obj['id']=i
    p.stdin.write(json.dumps(obj,separators=(',',':'))+'\n')
    p.stdin.flush()
    if i is not None:
        reply=json.loads(p.stdout.readline())
        assert reply['id']==i
        return reply['result']

analysis_error={'isError':True,'content':[{'type':'text','text':'Project analysis unavailable'}]}
analysis=[json.loads(line) for line in Path(__file__).with_name('analyze.golden').read_text().splitlines()]

def analyze(p,arguments=None):
    return send(p,'tools/call',{'name':'anatomia.projects.analyze',
                                'arguments':{} if arguments is None else arguments},4)

def verify(p,i):
    return send(p,'tools/call',{'name':'anatomia.verify','arguments':{'diff':patches[i]}},2)

@contextmanager
def session(exe=binary,opts=None,warm=False):
    p=subprocess.Popen([exe,*(args if opts is None else opts)],cwd=root,env=({**env,'WARM_VERIFY':'1'} if warm else env),
        stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
    try:
        hello=send(p,'initialize',{'protocolVersion':'2025-11-25','capabilities':{},
            'clientInfo':{'name':'probe','version':'1'}},1)
        assert hello['serverInfo']['name']=='anatomia-isolated-git'
        send(p,'notifications/initialized',{})
        tools=['anatomia.verify','anatomia.projects.analyze']
        if opts and any(v.startswith('--registry=') for v in opts): tools.extend(['anatomia.projects.list','anatomia.find','anatomia.callers','anatomia.callees','anatomia.impact'])
        assert [t['name'] for t in send(p,'tools/list',{},3)['tools']]==tools
        yield p
    finally:
        p.stdin.close()
        status=p.wait(timeout=10)
        err=p.stderr.read()
        assert status==0 and not p.stdout.read() and err==('injected\n' if exe==probe else ''),(status,err)

denied=0
def refuse(opts):
    global denied
    r=subprocess.run([binary,*opts],cwd=root,env=env,input=b'',capture_output=True,timeout=10)
    assert r.returncode==2 and not r.stdout and r.stderr in (b'',b'Isolated Git snapshot unavailable\n'),r
    denied+=1

with TemporaryDirectory() as tmp:
    root=Path(tmp)
    repo=root/'repo'
    cache=root/'cache'
    cache.mkdir()
    src=repo/'src/cache'
    src.mkdir(parents=True)
    domain=repo/'spec/domains/cache.json'
    domain.parent.mkdir(parents=True)
    domain.write_text(data[0])
    for name,body in zip('abc',[data[1:4],data[4:8],data[8:10]]):
        (src/(name+'.cpp')).write_text('\n'.join(body)+'\n')
    for r in data[49:]:
        name,body=r.split(' ',1)
        (cache/name).write_text(body)
    git('init','-q','--object-format=sha1')
    git('add','--','src','spec')
    index=repo/'.git/index'
    digest=sha(index)
    pins=[]
    for item in git('ls-files','--stage','-z').decode().split('\0')[:-1]:
        mode,oid,path=item.split(' ',2)
        assert mode=='100644' and path.startswith('0\t')
        pins.append(oid+':'+path[2:])
    assert sha(index)==digest
    args=['--isolated-git',digest,'stub','embed',*pins]
    originals={p:sha(p) for p in [index,domain,*src.iterdir(),*cache.iterdir()]}
    with session() as p:
        for i,expected in enumerate(results): assert verify(p,i)==expected
        for i in range(9,len(patches)): assert verify(p,i)==error
        assert verify(p,8)==results[8]
        assert analyze(p)==analysis[5]
    with session() as p:
        for bad in [{'project':'unknown'},{'project':''},{'project':1},{'path':'src/cache/a.cpp'}]:
            assert analyze(p,bad)==analysis_error
        assert analyze(p)==analysis[4]
        assert verify(p,0)==results[0]
        assert analyze(p,{'project':'demo'})==analysis[5]
    with session(probe) as p:
        assert analyze(p)==analysis_error
        assert analyze(p)==analysis_error
        assert verify(p,0)==error
    assert all(sha(p)==expected for p,expected in originals.items())
    print('9 exact verdicts, 21 rejected, 1 reread, inputs unchanged')
    registry=root/'projects.json'
    other=root/'other'
    other.mkdir()
    def listing(p,options=None):
        return send(p,'tools/call',{'name':'anatomia.projects.list','arguments':options or {}},5)
    def registered():
        return [*args[:4],'--registry='+sha(registry),*pins]
    unavailable={'isError':True,'content':[{'type':'text','text':'Project registry unavailable'}]}
    fixture=Path(__file__).with_name('projects.golden').read_text().splitlines()
    # Relocate both absolute paths and Node's SHA-256 collision suffix.
    suffix=hashlib.sha256(str(repo).encode()).hexdigest()[:12]
    bound='alpha-team-'+suffix
    for i,row in enumerate(fixture):
        case=json.loads(row.replace('/synthetic',str(root)).replace('2287a0720027',suffix))
        raw=case['bytes']
        registry.write_text(raw)
        options=registered()
        with session(opts=options) as p:
            assert listing(p)==case['result']
            assert listing(p,{'path':'repo'})==unavailable
            for wrong in ['demo','Alpha Team','alpha-team','unknown','../repo','']:
                assert analyze(p,{'project':wrong})==analysis_error
                assert send(p,'tools/call',{'name':'anatomia.verify',
                    'arguments':{'diff':patches[0],'project':wrong}},6)==error
            if not i:
                assert analyze(p)==analysis_error and verify(p,0)==error
            assert analyze(p,{'project':bound})==json.loads(json.dumps(analysis[4]).replace('demo',bound))
            assert send(p,'tools/call',{'name':'anatomia.verify',
                'arguments':{'diff':patches[0],'project':bound}},7)==results[0]
            if i:
                assert analyze(p)==json.loads(json.dumps(analysis[5]).replace('demo',bound))
                assert verify(p,0)==results[0]
            assert listing(p)==case['result']
        assert registry.read_text()==raw
    with session(probe,options) as p:
        assert listing(p)==unavailable and analyze(p)==analysis_error and verify(p,0)==error
    with session(opts=options) as p:
        assert listing(p)==case['result']
        registry.write_text(raw.replace('Alpha Team','changed'))
        registry.write_text(raw)
        assert listing(p)==unavailable and analyze(p)==analysis_error and verify(p,0)==error
    # The registered path must bind all three sources of evidence at once.
    # Avoid relying on a mismatch of the caller-provided SHA-256 alone.
    strict=[*registered()[:5],'--project='+bound,*pins]
    gitdir=repo/'.git'
    oid=next(pin[:40] for pin in pins if pin.endswith(':src/cache/a.cpp'))
    obj=gitdir/'objects'/oid[:2]/oid[2:]
    assert git('cat-file','blob',oid)==(src/'a.cpp').read_bytes()
    baseline=denied
    saved_index=index.read_bytes()
    def fresh_index():
        return [strict[0],sha(index),*strict[2:]]
    index.write_bytes(saved_index[:-1]+bytes([saved_index[-1]^1]))
    refuse(fresh_index())
    index.write_bytes(saved_index)
    for flag in ['--assume-unchanged','--skip-worktree']:
        git('update-index',flag,'src/cache/a.cpp')
        refuse(fresh_index())
        index.write_bytes(saved_index)
    for file in (src/'a.cpp',domain):
        before_file=file.read_bytes()
        file.write_bytes(before_file+b' ')
        git('add','--',str(file.relative_to(repo)))
        file.write_bytes(before_file)
        # The old OID still exists and matches disk, but no longer the stage.
        refuse(fresh_index())
        index.write_bytes(saved_index)
    for file in [obj,gitdir/'config']:
        held=root/'preserved'
        file.rename(held)
        refuse(strict)
        file.write_bytes(b'not a loose object or a supported config')
        refuse(strict)
        file.unlink()
        held.rename(file)
    assert denied-baseline==9
    denied=baseline
    for target in [obj,gitdir/'config',domain,registry,index]:
        with session(opts=strict) as p:
            assert verify(p,0)==results[0]
            target.rename(root/'preserved')
            (root/'preserved').rename(target)
            assert verify(p,0)==error and verify(p,8)==error and analyze(p)==analysis_error
    with session(opts=strict) as p:
        assert verify(p,0)==results[0]
        def by_id(name):
            return send(p,'tools/call',{'name':'anatomia.verify',
                        'arguments':{'diff':patches[0],'project':name}},7)
        for wrong in ['alpha-team','unknown','Alpha Team']:
            assert by_id(wrong)==error
        assert by_id(bound)==results[0]
    with session(probe,strict,warm=True) as p:
        assert verify(p,0)==results[0]
        assert verify(p,0)==error and verify(p,8)==error and analyze(p)==analysis_error
    with session(opts=strict) as p:
        assert verify(p,0)==results[0]
    assert sha(index)==digest and registry.read_text()==raw
    assert all(sha(p)==expected for p,expected in originals.items())
    print('registered verify: 9 preimage refusals, 5 restored inputs invalidated, 3 wrong IDs, warm mid-verdict invalidation, cold restart OK')
    # Pack a separate synthetic checkout. Keep the original loose fixture
    # untouched for the existing registry and multi-project tests below.
    import shutil
    loose=root/'loose'
    repo.rename(loose)
    for tree in ['src','spec']:
        shutil.copytree(loose/tree,repo/tree)
    git('init','-q','--object-format=sha1')
    git('add','--','src','spec')
    git('-c','user.name=Fixture','-c','user.email=test@example.invalid',
        '-c','core.hooksPath=/dev/null','commit','-qm','fixture')
    git('-c','pack.writeReverseIndex=true','repack','-ad')
    packs=gitdir/'objects/pack'
    pack,=packs.glob('*.pack')
    idx,rev=pack.with_suffix('.idx'),pack.with_suffix('.rev')
    info=gitdir/'objects/info/packs'
    files=[pack,idx,rev,info]
    fingerprint={item:sha(item) for item in [*files,index,registry,domain,*src.iterdir(),*cache.iterdir()]}
    for pin in pins:
        key,path=pin.split(':',1)
        assert not (gitdir/'objects'/key[:2]/key[2:]).exists()
        assert git('cat-file','blob',key)==(repo/path).read_bytes()
    packed=fresh_index()
    with session(opts=packed) as p:
        for i,expected in enumerate(results):
            assert verify(p,i)==expected
        assert verify(p,8)==results[8]
        for i in range(9,len(patches)):
            assert verify(p,i)==error
    start=denied
    for item in files:
        held=root/'preserved'
        item.rename(held)
        if item in (idx,pack):
            refuse(packed)
        item.symlink_to(held)
        refuse(packed)
        item.unlink()
        body=held.read_bytes()
        mid=len(body)//2
        item.write_bytes(body[:mid]+bytes([body[mid]^1])+body[mid+1:])
        refuse(packed)
        item.unlink()
        held.rename(item)
    for item in (packs/'unlisted.idx',pack.with_suffix('.promisor'),info.with_name('alternates')):
        item.write_bytes(b'forbidden\n')
        refuse(packed)
        item.unlink()
    refuse([*packed[:-1],pins[-1][:41]+'../outside.cpp'])
    # No loose copy to fall back to when the entire collection disappears.
    packs.rename(root/'saved-pack')
    packs.mkdir()
    info.rename(root/'saved-info')
    refuse(packed)
    packs.rmdir()
    (root/'saved-pack').rename(packs)
    (root/'saved-info').rename(info)
    # A valid SHA-1 trailer cannot authorize a bogus reverse mapping.
    rev.rename(root/'held-rev')
    body=(root/'held-rev').read_bytes()
    altered=body[:12]+body[16:20]+body[16:-20]
    rev.write_bytes(altered+hashlib.sha1(altered).digest())
    refuse(packed)
    rev.unlink()
    info.rename(root/'held-info')
    with session(opts=packed) as p:
        assert verify(p,0)==results[0]
    assert not rev.exists() and not info.exists()
    (root/'held-rev').rename(rev)
    (root/'held-info').rename(info)
    # A matching pack must never excuse a symlink in a loose lookup.
    obj.parent.mkdir(exist_ok=True)
    obj.symlink_to(loose/'.git/objects'/oid[:2]/oid[2:])
    refuse(packed)
    obj.unlink()
    assert denied-start==17
    denied=start
    for item in files:
        with session(opts=packed) as p:
            assert verify(p,0)==results[0]
            item.rename(root/'preserved')
            (root/'preserved').rename(item)
            assert verify(p,0)==error and analyze(p)==analysis_error
    with session(probe,packed,warm=True) as p:
        assert verify(p,0)==results[0] and verify(p,0)==error and verify(p,8)==error
    with session(opts=packed) as p:
        assert verify(p,8)==results[8]
    assert all(sha(item)==value for item,value in fingerprint.items())
    # New uncommitted membership JSON is loose alongside packed C++ blobs.
    domain.write_bytes(domain.read_bytes()+b' ')
    git('add','--','spec')
    mixed=git('ls-files','--stage','-z').decode().split('\0')[:-1]
    now=[row.split()[1]+':'+row.split('\t')[1] for row in mixed]
    assert len(set(now)-set(pins))==1
    new_oid=next(iter(set(now)-set(pins)))[:40]
    assert (gitdir/'objects'/new_oid[:2]/new_oid[2:]).is_file()
    refuse(fresh_index())
    with session(opts=[*fresh_index()[:-len(pins)],*now]) as p:
        assert verify(p,0)==results[0]
    denied=start
    midx=packs/'multi-pack-index'
    git('multi-pack-index','write')
    midx.rename(root/'older-index')
    # A large incompressible blob belongs only to history. The stage remains
    # exactly four authorized entries, split across two actual Git packs.
    def commit():
        git('-c','user.name=Fixture','-c','user.email=test@example.invalid',
            '-c','core.hooksPath=/dev/null','-c','gc.auto=0','commit','-qm','packed history')
    history=repo/'history.bin'
    history.write_bytes(hashlib.shake_256(b'fixed local history').digest(history_size))
    git('add','--','history.bin')
    commit()
    history.unlink()
    git('add','-u','--','history.bin')
    commit()
    git('-c','pack.writeReverseIndex=true','repack','-d')
    second,=set(packs.glob('*.pack'))-{pack}
    assert second.stat().st_size>65536
    def packed_args():
        return [*fresh_index()[:-len(pins)],*now]
    def check_objects():
        locations=set()
        for pin in now:
            key,path=pin.split(':',1)
            assert not (gitdir/'objects'/key[:2]/key[2:]).exists()
            assert git('cat-file','blob',key)==(repo/path).read_bytes()
            found,=[item for item in packs.glob('*.idx') if bytes.fromhex(key) in item.read_bytes()]
            locations.add(found)
        return len(locations)
    assert check_objects()==2
    multi=packed_args()
    before={f:sha(f) for f in [*packs.iterdir(),info,registry,index,domain,*src.iterdir(),*cache.iterdir()]}
    with session(opts=multi) as p:
        for i,expected in enumerate(results):
            assert verify(p,i)==expected
        assert verify(p,0)==results[0]
        for i in range(9,len(patches)):
            assert verify(p,i)==error
    for item in (pack,second,second.with_suffix('.idx')):
        with session(opts=multi) as p:
            assert verify(p,0)==results[0]
            item.rename(root/'temporarily-away')
            (root/'temporarily-away').rename(item)
            assert verify(p,0)==error and analyze(p)==analysis_error
    with session(probe,multi,warm=True) as p:
        assert verify(p,0)==results[0] and verify(p,0)==error
    start=denied
    for item in (pack,second,second.with_suffix('.idx'),second.with_suffix('.rev')):
        saved=root/'previous'
        item.rename(saved)
        if item.suffix!='.rev':
            refuse(multi)
        item.symlink_to(saved)
        refuse(multi)
        item.unlink()
        raw_pack=saved.read_bytes()
        offset=70000 if item==second else len(raw_pack)//2
        item.write_bytes(raw_pack[:offset]+bytes([raw_pack[offset]^1])+raw_pack[offset+1:])
        refuse(multi)
        item.unlink()
        saved.rename(item)
    second.rename(root/'previous')
    with second.open('wb') as sparse:
        sparse.truncate(128*1024*1024+1)
    refuse(multi)
    second.unlink()
    (root/'previous').rename(second)
    info.rename(root/'previous')
    info.write_text('P '+pack.name+'\nP '+pack.name+'\n\n')
    refuse(multi)
    info.unlink()
    (root/'previous').rename(info)
    refuse([*multi[:-1],now[-1][:41]+'../outside.cpp'])
    # Recomputing the trailer must not conceal invalid index tables.
    side=second.with_suffix('.idx')
    side.rename(root/'previous')
    raw_index=(root/'previous').read_bytes()
    n=int.from_bytes(raw_index[1028:1032],'big')
    for pos in (8,1032+24*n):
        changed=raw_index[:pos]+bytes([255])*4+raw_index[pos+4:-20]
        side.write_bytes(changed+hashlib.sha1(changed).digest())
        refuse(multi)
    side.unlink()
    (root/'previous').rename(side)
    assert denied-start==16
    denied=start
    assert all(sha(f)==value for f,value in before.items())
    with session(opts=multi) as p:
        assert verify(p,8)==results[8]
    print('two packs:',pack.stat().st_size,second.stat().st_size,
          'bytes, 4 blobs, 9 exact verdicts, 21 rejected, 16 startup refusals, 3 changes, warm invalidation and restart')
    # Use Git's own non-incremental writer and verifier on two actual packs.
    git('multi-pack-index','write')
    assert git('multi-pack-index','verify','--no-progress')==b''
    raw_midx=midx.read_bytes()
    if measure:
        from time import perf_counter_ns
        from statistics import median
        pack_bytes=sum(f.stat().st_size for f in packs.glob('*.pack'))
        for op in ['analyze','verify']:
            with session(opts=multi) as p:
                def rchar():
                    return int(Path(f'/proc/{p.pid}/io').read_text().splitlines()[0].split()[1])
                samples=[]
                for turn in range(24):
                    start_read=rchar()
                    t=perf_counter_ns()
                    output=analyze(p) if op=='analyze' else verify(p,8)
                    elapsed=perf_counter_ns()-t
                    amount=rchar()-start_read
                    if op=='analyze':
                        response=json.loads(output['content'][0]['text'])
                        assert response==dict(project=bound,files=3,functions=4,cacheHit=turn>0)
                    else:
                        assert output==results[8]
                    assert amount>=2*pack_bytes
                    samples.append((elapsed,amount))
                warm=sorted(t for t,_ in samples[3:])
                print('MEASURE',json.dumps(dict(op=op,pack_bytes=pack_bytes,
                    cold_ms=samples[0][0]/1e6,warm_median_ms=median(warm)/1e6,
                    warm_p95_ms=warm[19]/1e6,rchar_median=median(n for _,n in samples[3:]),
                    samples_ns_rchar=samples)))
        sys.exit(0)
    with session(opts=multi) as p:
        for i,expected in enumerate(results):
            assert verify(p,i)==expected
        for i in range(9,len(patches)):
            assert verify(p,i)==error
        assert verify(p,0)==results[0]
    assert midx.read_bytes()==raw_midx and all(sha(f)==value for f,value in before.items())
    start=denied
    midx.rename(root/'valid-index')
    midx.symlink_to(root/'valid-index')
    refuse(multi)
    midx.unlink()
    off=int.from_bytes(raw_midx[52:60],'big')
    for pos in [4,12,72,off+7]:
        body=bytearray(raw_midx[:-20])
        body[pos]^=1
        midx.write_bytes(body+hashlib.sha1(body).digest())
        if pos==off+7:
            # Layout and checksum are still valid. This rejection must
            # depend on the actual Git verifier and cannot fall back.
            try:
                git('multi-pack-index','verify','--no-progress')
            except subprocess.CalledProcessError as exc:
                assert exc.returncode!=0
            else:
                raise AssertionError('Git accepted the changed offset')
        refuse(multi)
    for bad in [raw_midx[:-1],raw_midx[:-1]+bytes([raw_midx[-1]^1]),
                (root/'older-index').read_bytes()]:
        midx.write_bytes(bad)
        refuse(multi)
    midx.unlink()
    (root/'valid-index').rename(midx)
    chain=packs/'multi-pack-index.d'
    chain.mkdir()
    refuse(multi)
    chain.rmdir()
    assert denied-start==9
    denied=start
    for target in [midx,second]:
        with session(opts=multi) as p:
            assert verify(p,8)==results[8]
            target.rename(root/'held-file')
            (root/'held-file').rename(target)
            assert verify(p,8)==error and analyze(p)==analysis_error
    with session(probe,multi,warm=True) as p:
        assert verify(p,0)==results[0] and verify(p,0)==error and verify(p,8)==error
    with session(opts=multi) as p:
        assert verify(p,0)==results[0]
        # A new generation of the MIDX cannot replace a bound one.
        midx.write_bytes((root/'older-index').read_bytes())
        assert verify(p,0)==error
        midx.write_bytes(raw_midx)
        assert verify(p,0)==error
    with session(opts=multi) as p:
        assert verify(p,8)==results[8]
    assert midx.read_bytes()==raw_midx
    midx.rename(root/'final-index')
    print('MIDX: 9 exact verdicts, 21 rejected, 9 startup refusals, 2 restores, warm mid-read invalidation, generation change, restart OK')
    git('-c','pack.writeReverseIndex=true','repack','-ad')
    single,=packs.glob('*.pack')
    assert single.stat().st_size>65536 and check_objects()==1
    with session(opts=packed_args()) as p:
        for i,expected in enumerate(results):
            assert verify(p,i)==expected
    print('large single pack:',single.stat().st_size,'bytes, 9 exact verdicts')
    repo.rename(root/'packed')
    loose.rename(repo)
    print('packed: 4 blobs, 9 exact verdicts, 21 rejected, reread, 17 startup refusals, optional metadata absent OK, 4 restored changes, warm invalidation, restart, mixed stale refused and fresh matched')
    # A second full Git index with the same relative source path but fewer files.
    second_src=other/'src/cache'
    second_src.mkdir(parents=True)
    (second_src/'a.cpp').write_bytes((src/'a.cpp').read_bytes())
    (other/'spec/domains').mkdir(parents=True)
    (other/'spec/domains/cache.json').write_bytes(domain.read_bytes())
    def secondary(*cmd):
        return git('-C',str(other),*cmd)
    secondary('init','-q','--object-format=sha1')
    secondary('add','--','src','spec')
    index2=other/'.git/index'
    digest2=sha(index2)
    blobs2=[row.split()[1]+':'+row.split('\t')[1] for row in
            secondary('ls-files','--stage','-z').decode().split('\0')[:-1]]
    first=[*registered()[:5],'--project='+bound,*pins]
    both=[*first,'--project=alpha-team',digest2,*blobs2]
    baseline=denied
    for tag,ident,files in [(bound,digest,pins),('unknown',digest2,blobs2),
                            ('alpha-team',digest,blobs2),('alpha-team',digest2,pins),
                            ('alpha-team',digest2,[]),('alpha-team',digest2,blobs2[:-1])]:
        refuse([*first,'--project='+tag,ident,*files])
    def summary(project,files,functions,hit):
        body=dict(project=project,files=files,functions=functions,cacheHit=hit)
        return {'content':[{'type':'text','text':json.dumps(body,separators=(',',':'))}]}
    a={'project':'alpha-team'}
    with session(opts=both) as p:
        assert verify(p,0)==results[0]
        assert analyze(p,a)==summary('alpha-team',1,1,False)
        assert analyze(p)==summary(bound,3,4,True)
        assert analyze(p,a)==summary('alpha-team',1,1,True)
        assert listing(p)==case['result']
        # Changing even the inactive root invalidates the fixed set.
        victim2=second_src/'a.cpp'
        old=victim2.read_bytes()
        victim2.write_bytes(old+b' ')
        victim2.write_bytes(old)
        assert analyze(p)==analysis_error and listing(p)==unavailable and verify(p,0)==error
    for change in [False,True]:
        with session(probe,both) as p:
            def enqueue(num,options):
                msg=dict(jsonrpc='2.0',id=num,method='tools/call',
                         params=dict(name='anatomia.projects.analyze',arguments=options))
                p.stdin.write(json.dumps(msg)+'\n')
                p.stdin.flush()
            enqueue(81,a)
            assert p.stderr.readline()=='resolved\n'
            if change:
                registry.write_text(raw.replace('Alpha Team','Changed'))
                registry.write_text(raw)
            enqueue(82,{})
            enqueue(83,a)
            expected=[summary('alpha-team',1,1,False),summary(bound,3,4,False),summary('alpha-team',1,1,True)]
            for i,value in enumerate(expected,81):
                result=json.loads(p.stdout.readline())
                assert result['id']==i and result['result']==(analysis_error if change else value)
            if change:
                assert listing(p)==unavailable and verify(p,0)==error
    assert sha(index)==digest and sha(index2)==digest2 and registry.read_text()==raw
    print('switch:',denied-baseline,'group refusals, queued A/B/A, restored config and inactive source refused')
    denied=baseline
    other.rename(root/'unused')
    other.mkdir()
    # The second same-name project now owns the complete staged tree.
    # Do not permit a missing index to silently reuse the first root.
    baseline=denied
    def repin(project):
        return [*registered()[:5],'--project='+project,*pins]
    for bad in ['alpha-team','Alpha Team','unknown','../repo','']:
        refuse(repin(bad))
    other.rmdir()
    repo.rename(other)
    repo.mkdir()
    spec=str(other/'spec')
    config=json.loads(raw)
    config['selected']='alpha-team'
    entry=config['projects'][0]
    entry.update(languages=['typescript'],specDirs=[spec],specDirsAuto=True,
                 knowledgeWriteRoot=spec,ontologyDir=spec+'/domains')
    encoded=json.dumps(config)
    registry.write_text(encoded)
    chosen=repin('alpha-team')
    refuse(repin(bound))
    refuse(registered())
    refuse([chosen[0],'0'*64,*chosen[2:]])
    refuse([*chosen[:-1],'0'*40+chosen[-1][40:]])
    for key,bad in [('languages',['unknown']),('languages',['cpp','cpp']),('languages','cpp'),
                    ('specDirs',[spec,spec]),('specDirs',[str(repo/'spec')]),('specDirsAuto',1),
                    ('ontologyDir',spec+'/ontology'),('ontologyDir',spec+'/../domains'),
                    ('knowledgeWriteRoot',str(repo/'spec')),('pluginDir',spec)]:
        saved=entry.copy()
        entry[key]=bad
        registry.write_text(json.dumps(config))
        refuse(repin('alpha-team'))
        entry.clear()
        entry.update(saved)
    registry.write_text(encoded.replace('"languages":','"languages":["tsx"],"languages":'))
    refuse(repin('alpha-team'))
    registry.write_text(encoded)
    with session(opts=chosen) as p:
        assert json.loads(listing(p)['content'][0]['text'])['projects']==config['projects']
        assert analyze(p,{'project':bound})==analysis_error
        assert json.loads(analyze(p)['content'][0]['text'])==dict(project='alpha-team',files=3,functions=4,cacheHit=False)
        registry.write_text(encoded.replace('typescript','cpp'))
        registry.write_text(encoded)
        assert analyze(p)==analysis_error and listing(p)==unavailable and verify(p,0)==error
    with session(probe,chosen) as p:
        assert analyze(p)==analysis_error and listing(p)==unavailable and verify(p,0)==error
    with session(opts=chosen) as p:
        assert verify(p,0)==results[0]
        cfg=other/'spec/domains/cache.json'
        prior=cfg.read_bytes()
        cfg.write_bytes(prior+b' ')
        cfg.write_bytes(prior)
        assert analyze(p)==analysis_error and verify(p,0)==error
    repo.rmdir()
    other.rename(repo)
    other.mkdir()
    registry.write_text(raw)
    print('repin:',denied-baseline,'startup refusals, mid-analysis root swap and restored registry/ontology refused')
    denied=baseline
    before=denied
    refuse(args)
    refuse([*args[:4],'--registry='+'0'*64,*pins])
    for bad in [raw[:-5],raw+'{}','',raw.replace('"version": 1','"version": 2'),
                raw.replace('"version": 1','"version": 1,"version": 1'),
                raw.replace(bound,'unknown',1),raw.replace(bound,'alpha-team'),
                raw.replace(str(other),str(repo)),raw.replace(str(other),'/outside'),
                raw.replace(str(other),str(root)+'/../other'),raw.replace(str(other),str(cache)),
                raw.replace(str(other),str(root)+'/missing'),raw.replace('2026-01-02','2026-02-30'),
                raw.replace('"name":','"specDirs":[],"name":'),raw.replace('"projects":','"items":')]:
        registry.write_text(bad)
        refuse(registered())
    registry.write_text(raw)
    other.rmdir()
    other.symlink_to(repo)
    refuse(options)
    other.unlink()
    other.mkdir()
    registry.rename(root/'saved')
    registry.symlink_to(root/'saved')
    refuse(options)
    registry.unlink()
    refuse(options)
    (root/'saved').unlink()
    other.rmdir()
    print('2 projects.list goldens, selected/explicit IDs, 6 refusals per operation,',
          denied-before,'startup refusals, mid-list replacement and restored bytes refused')
    denied=before
    refuse([])
    refuse(['--fixture','verify-config'])
    refuse([args[0],'0'*64,*args[2:]])
    refuse(args+[pins[-1]])
    refuse(args[:-1])
    refuse([*args[:-1],'0'*40+pins[-1][40:]])
    for path in ['../outside.cpp','/tmp/other.cpp','src/../outside.cpp','src//cache/a.cpp',
                 'src/.git/index.cpp','src/cache/a.ts']:
        refuse([*args[:-1],pins[-1][:41]+path])
    lock=repo/'.git/index.lock'
    lock.touch()
    refuse(args)
    lock.unlink()
    for path in [src,src/'a.cpp',domain,index,cache,next(cache.iterdir())]:
        saved=root/'held'
        path.rename(saved)
        path.symlink_to(saved)
        refuse(args)
        path.unlink()
        saved.rename(path)
    alias=root/'alias'
    os.link(src/'a.cpp',alias)
    refuse(args)
    alias.unlink()
    saved=root/'held'
    victim=src/'c.cpp'
    victim.rename(saved)
    os.mkfifo(victim)
    refuse(args)
    victim.unlink()
    saved.rename(victim)
    print(denied,'startup refusals')
    for i in (2,3):
        opts=args.copy()
        opts[i]='other'
        with session(opts=opts) as p:
            assert verify(p,0)==error
            assert analyze(p)==analysis[4]
            assert analyze(p)==analysis[5]
    for file in [victim,domain,index,next(cache.iterdir())]:
        before=file.read_bytes()
        with session() as p:
            assert verify(p,0)==results[0]
            assert analyze(p)==analysis[5]
            file.write_bytes(before+b' ')
            assert analyze(p)==analysis_error
            assert verify(p,0)==error
            file.write_bytes(before)
            assert analyze(p)==analysis_error
            assert verify(p,0)==error
    with session() as p:
        victim.write_bytes(victim.read_bytes()+b' ')
        refuse(args)
        victim.write_bytes(victim.read_bytes()[:-1])
        assert verify(p,0)==error
    with session() as p:
        victim.rename(saved)
        victim.symlink_to(saved)
        assert verify(p,8)==error
        victim.unlink()
        saved.rename(victim)
    with session(probe) as p:
        assert verify(p,8)==error
        assert verify(p,0)==error
    with session() as p: assert verify(p,8)==results[8]
    assert all(sha(p)==expected for p,expected in originals.items())
    # A different, consistently staged generation must not inherit the old
    # in-memory hit or return partial counts for an unparseable third file.
    def restage(body):
        victim.write_text(body)
        git('add','--','src')
        new=git('ls-files','--stage','-z').decode().split('\0')[:-1]
        return ['--isolated-git',sha(index),'stub','embed',
                *(row.split()[1]+':'+row.split('\t')[1] for row in new)]
    for bad in ['int broken( {\n','int unsupported(int v){return unknown(v); }\n',
                'int declaration(int v);\n','int a(){return 1;}\nint a(){return 2;}\n']:
        with session(opts=restage(bad)) as p:
            assert analyze(p)==analysis_error
            assert analyze(p)==analysis_error
            assert verify(p,0)==error
    with session(opts=restage('int edited(int value){return value + 19;}\n')) as p:
        summary=json.loads(analyze(p)['content'][0]['text'])
        assert summary=={'project':'demo','files':3,'functions':3,'cacheHit':False}
        assert verify(p,0)==error
        victim.unlink()
        assert analyze(p)==analysis_error
    print('projects.analyze: cold/warm, verify sharing, 4 bad arguments, 4 unsupported trees, drift, mid-analysis rejection and new generation')
    print('2 model misses, 6 live drift scenarios, 1 separate mid-verdict probe, restart OK')

# Strict registered lookup. The same absolute location is substituted in the
# old replies. IDs, fan counts, rows, signatures and hit order stay verbatim.
with TemporaryDirectory() as tmp:
    root=Path(tmp)
    repo=root/'repo'
    src=repo/'src/cache'
    src.mkdir(parents=True)
    registry=root/'projects.json'
    (repo/'spec/domains').mkdir(parents=True)
    (repo/'spec/domains/cache.json').write_text(data[0])
    cache=root/'cache'
    cache.mkdir()
    for r in data[49:]:
        (cache/r[:69]).write_text(r[70:])
    project=dict(id='sample',name='Sample',rootPath=str(repo),addedAt='2026-01-02T03:04:05.000Z')
    registry.write_text(json.dumps(dict(version=1,selected='sample',projects=[project])))
    fixture=Path(__file__).with_name('find.golden').read_text().replace('<ROOT>',str(repo))
    inputs,*queries=map(json.loads,fixture.splitlines())
    for path,lines in inputs['sources'].items():
        (src/path).write_text('\n'.join(lines)+'\n')
    git('init','-q','--object-format=sha1')
    def staged():
        git('add','-A','--','src','spec')
        blobs=[row.split()[1]+':'+row.split('\t')[1] for row in
               git('ls-files','--stage','-z').decode().split('\0')[:-1]]
        return ['--isolated-git',sha(repo/'.git/index'),'stub','embed',
                '--registry='+sha(registry),'--project=sample',*blobs]
    def find(p,args):
        return send(p,'tools/call',{'name':'anatomia.find','arguments':args},8)
    failure={'isError':True,'content':[{'type':'text','text':'Symbol lookup unavailable'}]}
    options=staged()
    with session(opts=options) as p:
        for q in queries:
            reply=find(p,q['args'])
            assert reply==q['result'],(q,reply)
        assert json.loads(analyze(p)['content'][0]['text'])==dict(project='sample',files=10,functions=30,cacheHit=True)
        for bad in [{},{'name':''},{'name':1},{'name':'../a.cpp'},{'name':'a','mode':'regex'},
                    {'name':'a','limit':0},{'name':'a','limit':'2'},{'name':'a','project':'unknown'},
                    {'name':'a','project':'Sample'},{'name':'a','path':'src/cache/a.cpp'}]:
            assert find(p,bad)==failure
        assert find(p,queries[2]['args'])==queries[2]['result']
        (src/'a.cpp').rename(root/'held')
        (root/'held').rename(src/'a.cpp')
        assert find(p,{'name':'count'})==failure and analyze(p)==analysis_error
    with session(probe,options) as p:
        assert find(p,{'name':'count'})==failure and find(p,{'name':'offset'})==failure
    for bad in ['int other() { return count(); }\n','int bad( {\n',
                'int a(){return 1;} int b(){return 2;}\n']:
        (src/'k.cpp').write_text(bad)
        with session(opts=staged()) as p:
            assert find(p,{'name':'count'})==failure and find(p,{'name':'absent'})==failure
    print('find: 10 Node replies, 10 bad arguments, cache reuse, 2 invalidations, 3 unsupported units refused atomically')

    # Use a fresh source inventory, retaining only the synthetic registry and cards.
    src.rename(root/'find-inputs')
    src.mkdir()
    fixture=Path(__file__).with_name('graph.golden').read_text().replace('<ROOT>',str(repo))
    inputs,*queries=map(json.loads,fixture.splitlines())
    for path,lines in inputs['sources'].items():
        (src/path).write_text('\n'.join(lines)+'\n')
    def graph(p,op,args):
        return send(p,'tools/call',dict(name='anatomia.'+op,arguments=args),9)
    options=staged()
    with session(opts=options) as p:
        for q in queries:
            reply=graph(p,q['op'],q['args'])
            assert reply==q['result'],(q,reply)
        assert analyze(p)==analysis_error and verify(p,0)==error
        for op,bad in [('callers',dict(symbol='base',project='missing')),
                       ('callees',dict(symbol='entry',limit=0)),('callers',dict(symbol='twin',mode='prefix')),
                       ('impact',dict(anchor='entry')),('impact',dict(anchor='f'*16,limit=1)),
                       ('callees',dict(symbol='../entry')),('callers',dict(symbol=1))]:
            assert graph(p,op,bad)==failure
        assert graph(p,'impact',queries[-4]['args'])==queries[-4]['result']
        original=(src/'b.cpp').read_bytes()
        (src/'b.cpp').write_bytes(original+b' ')
        (src/'b.cpp').write_bytes(original)
        assert graph(p,'callees',dict(symbol='entry'))==failure
        assert graph(p,'impact',queries[-4]['args'])==failure
    with session(probe,options) as p:
        assert graph(p,'callers',dict(symbol='base'))==failure
    with session(opts=options) as p:
        assert graph(p,'impact',queries[-4]['args'])==queries[-4]['result']
    for expr in ['twin(x)','absent(x)','x(x)','base(base(x))','obj.base(x)','base(x,x)']:
        (src/'d.cpp').write_text('int other(int x) { return '+expr+'; }\n')
        with session(opts=staged()) as p:
            assert graph(p,'callers',dict(symbol='base'))==failure
            assert graph(p,'callees',dict(symbol='missing'))==failure
            assert graph(p,'impact',queries[-4]['args'])==failure
    print('graph: 31 Node replies, 7 argument refusals, 6 incomplete graphs rejected, 2 invalidations, restart, analysis/verify separated')
