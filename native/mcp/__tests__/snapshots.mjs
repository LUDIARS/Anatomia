// Use the actual historical reader/writer with a shared analysis context.
// Only module locations are redirected to the existing build. No checkout edits.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdirSync,mkdtempSync,readFileSync,writeFileSync,rmSync} from 'node:fs';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import ts from 'typescript';
import {ProjectManager} from '../../../dist/project/manager.js';
import {ProjectRegistry} from '../../../dist/project/registry.js';
import {AnalysisCache} from '../../../dist/project/cache.js';

const revision='33b49130b613f963fac9d3cd7b55e8c3f1668a1a:src/project/cache.ts';
const git=(...args)=>execFileSync('git',args,{encoding:'utf8'});
assert.equal(git('rev-parse',revision).trim(),'0e813c4e6fbe1c341355dd4d1484057e7893af8c');
const js=ts.transpileModule(git('show',revision),{compilerOptions:{
  module:ts.ModuleKind.ESNext,target:ts.ScriptTarget.ES2022}}).outputText;
const base=new URL('../../../dist/project/',import.meta.url);
const source=js.replace(/from "(\.\.?\/[^"]+)"/g,(_,path)=>'from "'+new URL(path,base).href+'"');
const old=await import('data:text/javascript;base64,'+Buffer.from(source).toString('base64'));
const root=mkdtempSync(join(tmpdir(),'snapshots-'));
try {
  for(const key of Object.keys(process.env)) if(key.startsWith('ANATOMIA_')) delete process.env[key];
  process.env.HOME=root;
  process.chdir(root);
  const repo=join(root,'repo'),home=join(root,'home'),id='sample';
  const data=readFileSync(new URL('../../cache/__tests__/git.golden',import.meta.url),'utf8').split('\n');
  mkdirSync(join(repo,'src/cache'),{recursive:true});
  mkdirSync(join(repo,'spec/domains'),{recursive:true});
  writeFileSync(join(repo,'src/cache/a.cpp'),data.slice(1,4).join('\n')+'\n');
  writeFileSync(join(repo,'spec/domains/cache.json'),data[0]);
  git('-C',repo,'init','-q');
  const registry=new ProjectRegistry();
  registry.add({name:id,rootPath:repo});
  const manager=()=>new ProjectManager(registry,{homeDir:home,analyzeOptions:{quiet:true,builtins:'none'}});
  const mgr=manager(),ctx=await mgr.analyzeProject(id),fp=await mgr.fingerprint(id);
  const readers=[new old.AnalysisCache(home),new AnalysisCache(home)];
  const path=join(home,'cache',id,'snapshot.json');
  const rows=[];
  const file=join(repo,'src/cache/a.cpp');
  const original=readFileSync(file,'utf8');
  const inspect=(bytes,status)=>{
    if(process.argv[2]==='--print') return;
    const result=execFileSync(process.argv[2],[original,id,fp],{
      input:bytes,encoding:'utf8',env:{PATH:'/nonexistent',ASAN_OPTIONS:'detect_leaks=1:halt_on_error=1',
        UBSAN_OPTIONS:'halt_on_error=1'}});
    assert.equal(result,status+' 1 1\n');
  };
  for(const writer of readers){
    const snapshot=await writer.put(id,fp,ctx);
    assert.deepEqual(snapshot,JSON.parse(readFileSync(path,'utf8')));
    inspect(readFileSync(path),snapshot.version===7?'matched':'rebuilt');
    const accepted=[];
    for(const reader of readers) accepted.push((await reader.readSnapshot(id))?.version??null);
    assert.deepEqual(accepted,snapshot.version===3?[3,null]:[null,7]);
    const check=manager();
    await check.summary(id);
    assert.equal(check.cache.misses,snapshot.version===3?2:1);
    assert.equal(JSON.parse(readFileSync(path,'utf8')).version,7);
    await writer.put(id,fp,ctx);
    const cold=manager();
    await cold.analyzeProject(id);
    assert.equal(cold.cache.hits,0);
    await cold.analyzeProject(id);
    assert.equal(cold.cache.hits,1);
    rows.push({snapshot:{...snapshot,fingerprint:'<fingerprint>',analyzedAt:'<time>'},accepted});
  }
  const actual=JSON.parse(readFileSync(path,'utf8'));
  for(const [input,readable,rebuild] of [
    [{...actual,summary:undefined},true,true],
    [{...actual,fingerprint:'0'.repeat(32)},true,true],
    [{...actual,projectId:'wrong'},true,false],
    [{...actual,version:8},false,true],
    [null,false,true]
  ]){
    writeFileSync(path,input?JSON.stringify(input):'{');
    inspect(readFileSync(path),'rebuilt');
    const check=manager();
    assert.equal(Boolean(await check.cache.readSnapshot(id)),readable);
    await check.summary(id);
    assert.equal(check.cache.misses,rebuild?2:1);
  }
  for(const altered of [{...actual,merkleHash:'0'.repeat(64)},{...actual,fileCount:2},
    {...actual,summary:{...actual.summary,functions:2}},{...actual,summary:{...actual.summary,domainHealth:null}},
    {...actual,analyzedAt:'invalid'}]) inspect(JSON.stringify(altered),'rebuilt');
  inspect('','rebuilt');
  inspect(JSON.stringify(actual).replace('{','{"version":7,'),'rebuilt');
  // A test-owned getter on the public options is evaluated by buildAnalysis
  // after the fingerprint lookup and before the real parser reads this file.
  const second=original+'int count() { return 42; }\n';
  const index=join(repo,'.git/index');
  git('-C',repo,'add','--','src','spec');
  const baseIndex=readFileSync(index);
  const oid=execFileSync('git',['-C',repo,'hash-object','-w','--stdin'],{input:second,encoding:'utf8'}).trim();
  for(const kind of ['index','worktree']){
    let changed=0;
    const injected=new ProjectManager(registry,{homeDir:join(root,kind),analyzeOptions:{
      builtins:'none',get quiet(){
        changed++;
        if(kind==='index') git('-C',repo,'update-index','--cacheinfo','100644,'+oid+',src/cache/a.cpp');
        else writeFileSync(file,second);
        return true;
      }
    }});
    const during=await injected.analyzeProject(id);
    const saved=await injected.cache.readSnapshot(id);
    assert.equal(changed,1);
    assert.equal(saved.fingerprint,fp);
    assert.equal(saved.functionCount,kind==='index'?1:2);
    assert.equal(during.functions.length,saved.functionCount);
    if(kind==='index') writeFileSync(index,baseIndex);
    else writeFileSync(file,original);
    const after=await injected.analyzeProject(id);
    assert.equal(injected.cache.hits,1);
    assert.equal(after.functions.length,saved.functionCount);
    inspect(JSON.stringify(saved),kind==='index'?'matched':'rebuilt');
    rows.push({kind,during:saved.functionCount,restored:after.functions.length,hit:true});
  }
  const output=rows.map(row=>JSON.stringify(row)).join('\n')+'\n';
  if(process.argv[2]==='--print') process.stdout.write(output);
  else {
    assert.equal(output,readFileSync(new URL('snapshots.golden',import.meta.url),'utf8'));
    console.log('v3/v7 writers, 4 reader pairs, summary rebuild vs cold/warm analysis, 5 altered inputs');
  }
} finally {rmSync(root,{recursive:true,force:true});}
