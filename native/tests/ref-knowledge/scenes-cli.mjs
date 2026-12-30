// Exercise bin/anatomia.mjs itself in a private home. No provider or user registry.
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {cp,mkdtemp,readFile,mkdir,writeFile} from 'node:fs/promises';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {withSceneFixture} from './scene-fixture.mjs';
import {syncCanonicalScenes} from '../../../dist/knowledge/scene/sync.js';
import {computeSceneSourceRevision} from '../../../dist/knowledge/scene/project-reader.js';

const home=await mkdtemp(join(tmpdir(),'scenes-'));
const cli=fileURLToPath(new URL('../../../bin/anatomia.mjs',import.meta.url));
const clear=await withSceneFixture([],async ({graph})=>graph);
const rows=[];
await withSceneFixture(['/one','/two'],async ({project,paths,result,read,original,log})=>{
  const registry=JSON.stringify({version:1,selected:'demo',projects:[{...project,name:'demo',
    languages:['typescript'],addedAt:'2026-01-02T03:04:05.000Z'}]});
  await writeFile(join(home,'projects.json'),registry);
  const revision=await computeSceneSourceRevision(project);
  const {run,check}=runner(paths,revision);
  await check('current',result.knowledgeHead);
  const dir=join(paths.writeRoot,'data','scene-annotations');
  await mkdir(dir);
  const file=join(dir,'note.md');
  const note=['---','type: data','title: "Scene display"','service: "demo"','x-anatomia:',
    '  kind: scene-annotation','  scene-id: "'+result.manifest.scenes[1].id+'"',
    '  label: "料金: [A, B]"','---','','# Scene display annotation',''].join('\n');
  await writeFile(file,note);
  await check('annotated',result.knowledgeHead);
  assert.equal(await readFile(file,'utf8'),note);
  assert.deepEqual(await read(),original);
  assert.equal(await readFile(paths.knowledgeLogPath,'utf8'),log);
  assert.equal(await readFile(join(home,'projects.json'),'utf8'),registry);
  assert.deepEqual(run(process.execPath,[cli,...rows[3].args]),rows[3].expected);
});
// A separate disposable tree isolates the writer's empty replacement.
await withSceneFixture(['/one','/two'],async ({project,paths,result})=>{
  const update=await syncCanonicalScenes({...paths,graph:clear,expectedHead:result.knowledgeHead});
  assert.equal(update.projectionsStale,false);
  const registry=JSON.stringify({version:1,selected:'demo',projects:[{...project,name:'demo',
    languages:['typescript'],addedAt:'2026-01-02T03:04:05.000Z'}]});
  await writeFile(join(home,'projects.json'),registry);
  const revision=await computeSceneSourceRevision(project);
  const log=await readFile(paths.knowledgeLogPath,'utf8');
  const manifest=await readFile(paths.manifestPath,'utf8');
  const {check}=runner(paths,revision);
  await check('clear',update.knowledgeHead);
  assert.equal(await readFile(paths.knowledgeLogPath,'utf8'),log);
  assert.equal(await readFile(paths.manifestPath,'utf8'),manifest);
  assert.equal(await readFile(join(home,'projects.json'),'utf8'),registry);
});
function runner(paths,revision) {
  const run=(exe,args)=> {
    const proc=spawnSync(exe,args,{cwd:paths.writeRoot,encoding:'utf8',timeout:15000,
      env:{HOME:home,ANATOMIA_HOME:home,TMPDIR:home,PATH:'/nonexistent',ANATOMIA_VESTIGIUM:'0'}});
    assert.equal(proc.error,undefined);
    return {status:proc.status,stdout:proc.stdout,stderr:proc.stderr};
  };
  const check=async (state,head)=>{
    const pin=['--snapshot',head,revision,'--'];
    if(process.argv[2]==='--export') await cp(paths.writeRoot,join(process.argv[3],state),{recursive:true});
    for(const options of [['--project','demo'],['-j','-p','demo']]) {
      const args=['scenes',...options];
      const expected=run(process.execPath,[cli,...args]);
      assert.equal(expected.status,0,JSON.stringify(expected));
      assert.equal(expected.stderr,'');
      if(options.includes('-j')) {
        const inspection=JSON.parse(expected.stdout);
        assert.equal(inspection.scenes.length,state==='clear'?0:2);
        assert.equal(inspection.manifest.knowledgeHead,head);
        assert.equal(inspection.stale,false);
        assert.equal(inspection.scenes.filter(s=>s.annotation).length,state==='annotated'?1:0);
      }
      if(!process.argv[2].startsWith('--')) assert.deepEqual(run(process.argv[2],[...pin,...args]),expected);
      rows.push({state,pin,args,expected});
    }
  };
  return {run,check};
}
const golden=rows.map(r=>JSON.stringify(r)).join('\n')+'\n';
if(process.argv[2]==='--print') process.stdout.write(golden);
else {
  assert.equal(golden,await readFile(new URL('scenes-cli.golden',import.meta.url),'utf8'));
  console.log('scenes CLI',process.argv[2]==='--export'?'Node export':'Node/native parity',rows.length,'calls; original bytes matched');
}
