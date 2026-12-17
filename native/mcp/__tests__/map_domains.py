"""No Node. Use the exact stored catalogs emitted by the Node SDK fixture."""
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import uuid
from contextlib import contextmanager
from pathlib import Path

assert not shutil.which('node')
binary,base,probe=map(lambda v:Path(v).resolve(),sys.argv[1:4])
root=Path(tempfile.mkdtemp(dir=base,prefix='map-'))
env=dict(PATH='/nonexistent',HOME=str(root),TMPDIR=str(root),ASAN_OPTIONS='detect_leaks=1:halt_on_error=1',
         UBSAN_OPTIONS='halt_on_error=1')
rows=[json.loads(s) for s in Path(__file__).with_name('map_domains.golden').read_text().splitlines()]
assert len(rows)==3
registry=root/'projects.json'
projects=[]
for project in ['sample','other']:
    (root/project).mkdir()
    projects.append(dict(id=project,name='Same',rootPath=str(root/project),addedAt='2026-01-02T03:04:05.000Z'))
registry.write_text(json.dumps(dict(version=1,selected='sample',projects=projects)))
digest=hashlib.sha256(registry.read_bytes()).hexdigest()
paths=[]
for row in rows:
    locator=root/'cache'/row['project']/'domain-locator'
    generation=str(uuid.uuid4())
    folder=locator/generation
    folder.mkdir(parents=True)
    catalog=folder/'catalog.json'
    catalog.write_text(row['catalog'])
    paths.append((locator/'current.json',json.dumps(dict(generation=generation),separators=(',',':')),catalog))
for pointer,value,_ in paths[:2]: pointer.write_text(value)
pointer,initial,catalog=paths[0]
def args(project='sample',stamp=None):
    if stamp is None: stamp=digest
    return ['--isolated-map','--registry='+stamp,'--project='+project]
def reject(options=None):
    r=subprocess.run([binary,*(options or args())],input=b'',capture_output=True,env=env,cwd=root,timeout=5)
    assert r.returncode==2 and not r.stdout and r.stderr==b'Prepared catalog unavailable\n',r

def send(p,method,params,n=1):
    q=dict(jsonrpc='2.0',method=method,params=params)
    if n: q['id']=n
    p.stdin.write(json.dumps(q,separators=(',',':'))+'\n')
    p.stdin.flush()
    if n:
        reply=json.loads(p.stdout.readline())
        assert reply['id']==n
        return reply

@contextmanager
def server(project='sample',exe=binary):
    with subprocess.Popen([exe,*args(project)],env=env,cwd=root,stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True) as p:
        try:
            hello=send(p,'initialize',dict(protocolVersion='2025-11-25',capabilities={},
                       clientInfo=dict(name='map',version='1')))
            assert hello['result']['serverInfo']['name']=='anatomia-isolated-map'
            send(p,'notifications/initialized',{},None)
            assert [t['name'] for t in send(p,'tools/list',{})['result']['tools']]==['anatomia.map.domains','anatomia.map.functions','anatomia.map.function']
            yield p
        finally:
            p.stdin.close()
            assert p.wait(timeout=5)==0 and not p.stdout.read()
            assert p.stderr.read()==('injected\n' if exe==probe else '')

def read(p,arguments):
    return send(p,'tools/call',dict(name='anatomia.map.domains',arguments=arguments))['result']
failure=dict(isError=True,content=[dict(type='text',text='Prepared catalog unavailable')])
for row in rows[:2]:
    with server(row['project']) as p:
        assert read(p,row['args'])==row['result']
        for invalid in [dict(project='unknown'),dict(project='Same'),dict(project=1),dict(limit=1),
                        dict(project='other' if row['project']=='sample' else 'sample')]:
            assert read(p,invalid)==failure
        if row['project']=='other': assert read(p,{})==failure
        for op in ['verify','projects.analyze','map.unknown']:
            assert 'error' in send(p,'tools/call',dict(name='anatomia.'+op,arguments={}))
        assert read(p,dict(project=row['project']))==row['result']
        assert hashlib.sha256(registry.read_bytes()).hexdigest()==digest
        assert all(f.read_text()==r['catalog'] for (_,_,f),r in zip(paths,rows))
        assert all(f.read_text()==s for f,s,_ in paths[:2])

reject(args(stamp='0'*64))
reject(args('unknown'))
for field,value in [('version',2),('projectId','other'),('freshness','fresh'),('fingerprint','bad'),
                    ('preparedAt','bad'),('domains',[{}])]:
    obj=json.loads(rows[0]['catalog'])
    obj[field]=value
    catalog.write_text(json.dumps(obj,separators=(',',':'),ensure_ascii=False))
    reject()
for key,value in [('functionCount',-1),('layer','other'),('shard','a'*24+'.json')]:
    obj=json.loads(rows[0]['catalog'])
    obj['domains'][0][key]=value
    catalog.write_text(json.dumps(obj,separators=(',',':'),ensure_ascii=False))
    reject()
obj=json.loads(rows[0]['catalog'])
obj['domains'].append(obj['domains'][0])
catalog.write_text(json.dumps(obj,separators=(',',':'),ensure_ascii=False))
reject()
catalog.write_text(rows[0]['catalog'][:-1])
reject()
catalog.write_text(rows[0]['catalog'])
for bad in ['{"generation":"../other"}','{}','{"generation":"00000000-0000-4000-8000-000000000000"}']:
    pointer.write_text(bad)
    reject()
pointer.write_text(initial)
held=catalog.with_name('held')
catalog.rename(held)
catalog.symlink_to(held)
reject()
catalog.rename(catalog.with_name('unused-link'))
held.rename(catalog)
with server(exe=probe) as p:
    assert read(p,{})==failure and read(p,{})==failure
with server() as p:
    assert read(p,{})==rows[0]['result']
    catalog.write_text(rows[0]['catalog']+' ')
    catalog.write_text(rows[0]['catalog'])
    assert read(p,{})==failure
with server() as p:
    assert read(p,{})==rows[0]['result']
    pending=pointer.with_name('next')
    pending.write_text(paths[2][1])
    pending.replace(pointer)
    assert read(p,{})==failure and read(p,{})==failure
with server() as p:
    assert read(p,rows[2]['args'])==rows[2]['result']
print('map-domains: 3 nonempty Node SDK replies, 11 argument/ID refusals, 6 unavailable tool calls, 17 startup refusals, 3 invalidations and fresh generation matched')

fixture,*pages=[json.loads(s) for s in Path(__file__).with_name('map_functions.golden').read_text().splitlines()]
assert len(pages)==9
pointer,active,catalog=paths[2]
catalog.write_text(fixture['catalog'])
for filename,data in fixture['shards'].items():
    catalog.with_name(filename).write_text(data)
def functions(p,args):
    return send(p,'tools/call',dict(name='anatomia.map.functions',arguments=args))['result']
def compare():
    with server() as p:
        for page in pages:
            assert functions(p,page['args'])==page['result'],page['args']
compare()
q=pages[0]['args']
bad_args=[{},dict(domainId='pricing'),dict(domainId='unknown')]+[dict(q,**patch) for patch in [
    dict(project='unknown'),dict(project='other'),dict(project=1),dict(layer=''),dict(layer='other'),
    dict(layer=1),dict(domainId=1),dict(name=2),dict(offset='0'),dict(limit='1'),dict(limit=0),dict(path='a')]]
with server() as p:
    for bad in bad_args: assert functions(p,bad)==failure,bad
    assert functions(p,q)==pages[0]['result']
key=json.loads(fixture['catalog'])['domains'][0]['shard']
file=catalog.with_name(key)
raw=fixture['shards'][key]
def invalid():
    with server() as p:
        assert functions(p,dict(q,limit=1))==failure
        assert read(p,{})==failure
malformed=[raw[:-1],raw+'{}',raw.replace('pricing','unknown'),raw.replace('},{','},{} ,{',1),
           '{"id":"pricing","functions":[]}', 'x'*65537]
for field,value in [('anchor','x'),('line','1'),('line',-1),('name',1),('comment',{}),('specRefs',[2]),
                    ('extra',1),('path','../a'),('path','/a'),('path','src/.git/info'),('path','dist/a')]:
    data=json.loads(raw)
    data['functions'][-1][field]=value
    malformed.append(json.dumps(data,ensure_ascii=False,separators=(',',':')))
for data in malformed:
    file.write_text(data)
    invalid()
file.write_text(raw)
saved=file.with_name('saved')
file.rename(saved)
invalid()
file.symlink_to(saved)
invalid()
file.rename(file.with_name('link'))
saved.rename(file)
with server(exe=probe) as p:
    assert functions(p,q)==failure and functions(p,q)==failure
for target,changed,original in [(file,raw.replace('sum','add'),raw),(pointer,initial,active)]:
    with server() as p:
        assert functions(p,q)==pages[0]['result']
        target.write_text(changed)
        target.write_text(original)
        assert functions(p,q)==failure and read(p,{})==failure
compare()
print(f'map-functions: 9 golden pages (7 nonempty), {len(bad_args)} bad arguments, {len(malformed)+2} shard refusals, 3 invalidations, restart matched')

anchor_data,*answers=[json.loads(s) for s in Path(__file__).with_name('map_anchor.golden').read_text().splitlines()]
assert len(answers)==4
catalog.write_text(anchor_data['catalog'])
for filename,data in anchor_data['shards'].items():
    catalog.with_name(filename).write_text(data)
def lookup(p,args):
    return send(p,'tools/call',dict(name='anatomia.map.function',arguments=args))['result']
def reverse_compare():
    with server() as p:
        for answer in answers:
            assert lookup(p,answer['args'])==answer['result']
reverse_compare()
query=answers[0]['args']
negative=[{},dict(anchor=1),dict(anchor='x'),dict(anchor='A'*16),dict(anchor='0'*17),
          dict(query,project=1),dict(query,project='other'),dict(query,project='unknown'),dict(query,limit=1)]
with server() as p:
    for bad in negative: assert lookup(p,bad)==failure
    assert lookup(p,query)==answers[0]['result']
# The last shard contains no match for query. Even an empty answer requires it.
last_name=list(anchor_data['shards'])[-1]
last=catalog.with_name(last_name)
original=last.read_text()
def broken():
    with server() as p:
        assert lookup(p,query)==failure and read(p,{})==failure
    with server() as p:
        assert lookup(p,answers[-1]['args'])==failure
for corrupt in [original[:-1],original.replace('src/z.cpp','../z.cpp'),original.replace('extra','bad')]:
    assert corrupt!=original
    last.write_text(corrupt)
    broken()
last.write_text(original)
backup=last.with_name('last-held')
last.rename(backup)
broken()
last.symlink_to(backup)
broken()
last.rename(last.with_name('last-link'))
backup.rename(last)
with server(exe=probe) as p:
    assert lookup(p,query)==failure and lookup(p,query)==failure
for target,changed,prior in [(last,original[:-1],original),(pointer,initial,active)]:
    with server() as p:
        assert lookup(p,query)==answers[0]['result']
        target.write_text(changed)
        target.write_text(prior)
        assert lookup(p,query)==failure and read(p,{})==failure
reverse_compare()
print('map-anchor: 4 SDK matches (3 nonempty), 9 argument refusals, 5 last-shard faults x 2 queries, 3 invalidations and restart matched')

# Optional direct parity pass on the untouched home generated by map_domains.mjs.
if len(sys.argv)>=5:
    root=Path(sys.argv[4]).resolve()
    registry=root/'projects.json'
    expected=[dict(id=id,name='Same',rootPath=str(root/id),addedAt='2026-01-02T03:04:05.000Z')
              for id in ['sample','other']]
    assert json.loads(registry.read_bytes())==dict(version=1,selected='sample',projects=expected)
    digest=hashlib.sha256(registry.read_bytes()).hexdigest()
    def contents():
        return {p:hashlib.sha256(p.read_bytes()).hexdigest() for p in root.rglob('*') if p.is_file()}
    before=contents()
    for row in rows[1:]:
        with server(row['project']) as p:
            assert read(p,row['args'])==row['result']
    assert before==contents()
    print('direct: 2 active Node writer generations matched in place; registry, pointers, catalogs and shards unchanged')
if len(sys.argv)>=6:
    root=Path(sys.argv[5]).resolve()
    digest=hashlib.sha256((root/'projects.json').read_bytes()).hexdigest()
    before=contents()
    compare()
    assert before==contents()
    print('direct: all 9 pages matched in place, Node registry and all prepared files unchanged')
if len(sys.argv)==7:
    root=Path(sys.argv[6]).resolve()
    digest=hashlib.sha256((root/'projects.json').read_bytes()).hexdigest()
    before=contents()
    reverse_compare()
    assert before==contents()
    print('direct: 4 anchor responses matched original Node files, all file hashes unchanged')
