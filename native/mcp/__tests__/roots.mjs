import assert from 'node:assert/strict';
import {execFileSync,spawnSync} from 'node:child_process';
import {createHash} from 'node:crypto';
import {mkdirSync,mkdtempSync,readFileSync,writeFileSync,rmSync} from 'node:fs';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {InMemoryTransport} from '@modelcontextprotocol/sdk/inMemory.js';
import {StdioClientTransport} from '@modelcontextprotocol/sdk/client/stdio.js';
import {ProjectRegistry} from '../../../dist/project/registry.js';
import {saveRegistry,loadRegistry} from '../../../dist/project/store.js';
import {ProjectManager} from '../../../dist/project/manager.js';
import {AnatomiaServer} from '../../../dist/adapters/mcp.js';
import {effectiveConfigDirs} from '../../../dist/project/config-paths.js';
import {resolveKnowledgeWriteRoot} from '../../../dist/knowledge/write-root.js';

const text=url=>readFileSync(new URL(url,import.meta.url),'utf8');
const data=text('../../cache/__tests__/git.golden').trimEnd().split('\n');
const bodies=[data.slice(1,4),data.slice(4,8),data.slice(8,10)];

const home=mkdtempSync(join(tmpdir(),'roots-'));
const digest=path=>createHash('sha256').update(readFileSync(path)).digest('hex');
const git=(cwd,...args)=>execFileSync('git',args,{cwd,encoding:'utf8',
  env:{PATH:process.env.PATH,HOME:home,GIT_CONFIG_NOSYSTEM:'1',GIT_CONFIG_GLOBAL:'/dev/null'}});
const client=()=>new Client({name:'roots',version:'1'});
const call=(c,args)=>c.callTool({name:'anatomia.projects.analyze',arguments:args});
const list=c=>c.callTool({name:'anatomia.projects.list',arguments:{}});
const reg=new ProjectRegistry();
const fixed=[];
const replies=[];
const stages=[];
const printing=process.argv[2]?.startsWith('--print');
async function sequence(c){
  const rows=[];
  for(const args of [{project:'east'},{},{project:'east'},{project:'west'}]){
    const reply=await call(c,args);
    assert(!reply.isError);
    rows.push(reply);
  }
  assert.deepEqual(rows.map(r=>JSON.parse(r.content[0].text).cacheHit),[false,false,true,true]);
  return rows;
}
try {
  for(const key of Object.keys(process.env)) if(key.startsWith('ANATOMIA_')) delete process.env[key];
  process.env.HOME=home;
  mkdirSync(join(home,'cache'));
  for(const r of data.slice(49)) writeFileSync(join(home,'cache',r.slice(0,69)),r.slice(70));
  for(const [id,leaf,n] of [['east','one',1],['west','two',3]]){
    const rootPath=join(home,leaf);
    const spec=join(rootPath,'spec');
    mkdirSync(join(rootPath,'src/cache'),{recursive:true});
    mkdirSync(join(spec,'domains'),{recursive:true});
    const config={};
    if(id==='west'){
      Object.assign(config,{languages:['typescript','cpp'],ontologyDir:join(spec,'ontology'),
        specDirs:[spec],knowledgeWriteRoot:spec});
      mkdirSync(config.ontologyDir);
      writeFileSync(join(config.ontologyDir,'cache.json'),data[0]);
    }
    writeFileSync(join(spec,'domains/cache.json'),id==='east'?data[0]:data[0].replace('"cache"','"fallback"'));
    for(let i=0;i<n;i++) writeFileSync(join(rootPath,'src/cache','abc'[i]+'.cpp'),bodies[i].join('\n')+'\n');
    git(rootPath,'init','-q','--object-format=sha1');
    git(rootPath,'add','--','src','spec');
    reg.add({id,name:'Same',rootPath,...config});
  }
  reg.select('west');
  const file=await saveRegistry(reg,home);
  const before=digest(file);
  const loaded=await loadRegistry(home);
  const manager=new ProjectManager(loaded,{homeDir:home,analyzeOptions:{builtins:'none',quiet:true}});
  for(const project of loaded.list()){
    const {rootPath,id}=project;
    const index=join(rootPath,'.git/index');
    const sha=digest(index);
    const pins=git(rootPath,'ls-files','--stage','-z').split('\0').filter(Boolean).map(s=>{
      const [,oid,path]=/^100644 ([a-f0-9]{40}) 0\t(.+)$/.exec(s);
      return oid+':'+path;
    });
    assert.equal(digest(index),sha);
    fixed.push({id,config:effectiveConfigDirs(project),knowledge:resolveKnowledgeWriteRoot(project)});
    stages.push({id,sha,pins,index,fp:await manager.fingerprint(id)});
    if(printing) continue;
    const cpp=client();
    try {
      await cpp.connect(new StdioClientTransport({command:process.argv[2],cwd:home,env:{PATH:'/nonexistent'},
        args:['--isolated-git',sha,'stub','embed','--registry='+before,'--project='+id,...pins]}));
      if(id==='east') assert((await call(cpp,{})).isError);
      assert((await call(cpp,{project:id==='east'?'west':'east'})).isError);
      assert((await call(cpp,{project:'Same'})).isError);
      replies.push(await list(cpp),await call(cpp,{project:id}),await call(cpp,id==='west'?{}:{project:id}));
      if(id==='west') assert.deepEqual(await cpp.callTool({name:'anatomia.verify',
        arguments:{diff:JSON.parse(data[10])}}),JSON.parse(data[19]));
      assert.equal(digest(index),sha);
      assert.equal(digest(file),before);
    } finally {await cpp.close();}
  }
  let switched;
  if(!printing){
    const [east,west]=stages;
    const cpp=client();
    const launch=['--isolated-git',east.sha,'stub','embed','--registry='+before,
      '--project=east','--fingerprint='+east.fp,...east.pins,
      '--project=west',west.sha,'--fingerprint='+west.fp,...west.pins];
    assert.notEqual(east.fp,west.fp);
    for(const bad of [launch.filter(arg=>arg!=='--fingerprint='+west.fp),
        launch.map(arg=>arg==='--fingerprint='+east.fp?'--fingerprint='+west.fp:arg)]){
      const denied=spawnSync(process.argv[2],bad,{cwd:home,env:{PATH:'/nonexistent'},encoding:'utf8'});
      assert.equal(denied.status,2);
      assert.equal(denied.stdout,'');
      assert.equal(denied.stderr,'Isolated Git snapshot unavailable\n');
    }
    try {
      await cpp.connect(new StdioClientTransport({command:process.argv[2],cwd:home,env:{PATH:'/nonexistent'},args:launch}));
      console.log('2 real manager fingerprints matched, partial and wrong-root pins rejected');
      const saved=await list(cpp);
      assert.deepEqual(saved,replies[0]);
      assert((await call(cpp,{project:'Same'})).isError);
      switched=await sequence(cpp);
      const verify=project=>cpp.callTool({name:'anatomia.verify',arguments:{project,diff:JSON.parse(data[10])}});
      assert.deepEqual(await verify('west'),JSON.parse(data[19]));
      assert((await verify('east')).isError);
      assert.deepEqual(await verify('west'),JSON.parse(data[19]));
      const burst=await Promise.all([call(cpp,{}),call(cpp,{project:'east'}),call(cpp,{project:'unknown'}),call(cpp,{})]);
      assert(burst[2].isError);
      assert.deepEqual([burst[0],burst[1],burst[3]],[switched[3],switched[2],switched[3]]);
      assert.deepEqual(await list(cpp),saved);
      for(const item of stages) assert.equal(digest(item.index),item.sha);
      assert.equal(digest(file),before);
    } finally {await cpp.close();}
  }
  // Node can write analysis artifacts. Run it last on the same disposable trees.
  const server=new AnatomiaServer(manager),peer=client();
  const [a,b]=InMemoryTransport.createLinkedPair();
  try {
    await server.server.connect(b);
    await peer.connect(a);
    for(const id of ['east','west']){
      const result=[await list(peer),await call(peer,{project:id}),await call(peer,id==='west'?{}:{project:id})];
      assert(result.every(r=>!r.isError));
      if(!printing) assert.deepEqual(replies.splice(0,3),result);
      const ctx=await manager.analyzeProject(id);
      fixed.push({responses:result.slice(1),domains:ctx.domains.map(d=>d.domain)});
    }
  } finally {await peer.close();await server.server.close();}
  assert.equal(before,digest(file));
  const fresh=new ProjectManager(await loadRegistry(home),{homeDir:home,analyzeOptions:{builtins:'none',quiet:true}});
  const old=new AnatomiaServer(fresh),oracle=client();
  const [left,right]=InMemoryTransport.createLinkedPair();
  try {
    await old.server.connect(right);
    await oracle.connect(left);
    const rows=await sequence(oracle);
    const encoded=rows.map(r=>JSON.stringify(r)).join('\n')+'\n';
    if(process.argv[2]==='--print-switch') process.stdout.write(encoded);
    else if(!printing){
      assert.deepEqual(switched,rows);
      assert.equal(encoded,text('switch.golden'));
      console.log('single process A/B/A/B matches Node, pipelined IDs, verify B/miss A/B, unchanged selection');
    }
  } finally {await oracle.close();await old.server.close();}
  const output=JSON.stringify(fixed).replaceAll(home,'/synthetic')+'\n';
  if(process.argv[2]==='--print') process.stdout.write(output);
  else if(!printing){
    assert.equal(output,text('roots.golden'));
    console.log('2 pinned roots, 2 exact lists, 4 exact analyses, explicit ontology verify, registry/index unchanged');
  }
} finally {rmSync(home,{recursive:true,force:true});}
