// Exercise bin/anatomia.mjs itself in a private home. No provider or user registry.
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {cp,mkdtemp,readFile,rename,writeFile} from 'node:fs/promises';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {withSceneFixture} from './scene-fixture.mjs';
import {syncCanonicalScenes} from '../../../dist/knowledge/scene/sync.js';
import {computeSceneSourceRevision} from '../../../dist/knowledge/scene/project-reader.js';

const home=await mkdtemp(join(tmpdir(),'status-'));
const cli=fileURLToPath(new URL('../../../bin/anatomia.mjs',import.meta.url));
const clear=await withSceneFixture([],async ({graph})=>graph);
const next=await withSceneFixture(['/one','/two'],async ({paths,result,log})=>{
  const update=await syncCanonicalScenes({...paths,graph:clear,expectedHead:result.knowledgeHead});
  assert.equal(update.projectionsStale,false);
  return {prefix:log,chain:await readFile(paths.knowledgeLogPath,'utf8'),head:update.knowledgeHead};
});
const rows=[];
await withSceneFixture(['/one','/two'],async ({project,paths,result,read,original,log})=>{
  assert.equal(next.prefix,log);
  assert(next.chain.startsWith(log));
  const registry=JSON.stringify({version:1,selected:'demo',projects:[{...project,name:'demo',
    languages:['typescript'],addedAt:'2026-01-02T03:04:05.000Z'}]});
  await writeFile(join(home,'projects.json'),registry);
  const revision=await computeSceneSourceRevision(project);
  const run=(exe,args)=> {
    const proc=spawnSync(exe,args,{cwd:paths.writeRoot,encoding:'utf8',timeout:15000,
      env:{HOME:home,ANATOMIA_HOME:home,TMPDIR:home,PATH:'/nonexistent',ANATOMIA_VESTIGIUM:'0'}});
    assert.equal(proc.error,undefined);
    return {status:proc.status,stdout:proc.stdout,stderr:proc.stderr};
  };
  const check=async (state,head)=>{
    const pin=['--snapshot',head,revision,'--'];
    if(process.argv[2]==='--export') await cp(paths.writeRoot,join(process.argv[3],state),{recursive:true});
    for(const options of [[],['--project','demo','--json'],['-j','-p','demo']]) {
      const args=['knowledge','status',...options];
      const expected=run(process.execPath,[cli,...args]);
      assert.equal(expected.status,state==='current'?0:1,JSON.stringify(expected));
      assert(expected.stdout.includes(state),JSON.stringify(expected));
      if(!process.argv[2].startsWith('--')) assert.deepEqual(run(process.argv[2],[...pin,...args]),expected);
      rows.push({state,pin,args,expected});
    }
  };
  await check('current',result.knowledgeHead);
  await rename(paths.manifestPath,paths.manifestPath+'.held');
  try {await check('missing',result.knowledgeHead);}
  finally {await rename(paths.manifestPath+'.held',paths.manifestPath);}
  await writeFile(paths.knowledgeLogPath,next.chain);
  try {await check('stale',next.head);}
  finally {await writeFile(paths.knowledgeLogPath,log);}
  assert.deepEqual(run(process.execPath,[cli,'knowledge','status']),rows[0].expected);
  assert.deepEqual(await read(),original);
  assert.equal(await readFile(paths.knowledgeLogPath,'utf8'),log);
  assert.equal(await readFile(join(home,'projects.json'),'utf8'),registry);
});
const golden=rows.map(r=>JSON.stringify(r)).join('\n')+'\n';
if(process.argv[2]==='--print') process.stdout.write(golden);
else {
  assert.equal(golden,await readFile(new URL('knowledge-cli.golden',import.meta.url),'utf8'));
  console.log('knowledge CLI',process.argv[2]==='--export'?'Node export':'Node/native parity',rows.length,'calls; original bytes matched');
}
