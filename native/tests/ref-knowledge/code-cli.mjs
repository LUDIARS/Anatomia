import assert from 'node:assert/strict';
import {mkdtemp,mkdir,readFile,writeFile,rm} from 'node:fs/promises';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {analyze} from '../../../dist/core.js';
import {describeCodeSymbol} from '../../../dist/knowledge/code-symbol.js';
import {deriveCanonicalSceneGraph} from '../../../dist/knowledge/scene/derive.js';
import {resolveSceneIdentity} from '../../../dist/knowledge/scene/inventory.js';
import {syncCanonicalScenes} from '../../../dist/knowledge/scene/sync.js';
import {computeSceneSourceRevision, sceneKnowledgePaths, readProjectSceneInspection}
  from '../../../dist/knowledge/scene/project-reader.js';
import {replayKnowledgeLog} from '../../../dist/knowledge/log.js';
import {spawnSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {cp,readdir} from 'node:fs/promises';

const cli=fileURLToPath(new URL('../../../bin/anatomia.mjs',import.meta.url));
const home=await mkdtemp(join(tmpdir(),'code-home-'));
const rows=[];
process.env.VESTIGIUM_LOGS_DIR=home;
async function capture(dir) {
  const files={};
  for (const path of (await readdir(dir,{recursive:true,withFileTypes:true}))) {
    if (path.isFile()) {
      const file=join(path.parentPath,path.name);
      files[file]=await readFile(file);
    }
  }
  return files;
}
const cwd = process.cwd();
const root = await mkdtemp(join(tmpdir(),'revision-'));
try {
  // Node fingerprints include the supplied path. Keep its spelling stable across temp roots.
  process.chdir(root);
  const project = {id:'demo',rootPath:'.',knowledgeWriteRoot:join(root,'spec')};
  const paths = sceneKnowledgePaths(project);
  await mkdir(join(root,'ui'));
  await mkdir(project.knowledgeWriteRoot);
  let log = '';
  const registry=JSON.stringify({version:1,selected:'demo',projects:[{...project,name:'demo',
    languages:['typescript'],addedAt:'2026-01-02T03:04:05.000Z'}]});
  await writeFile(join(home,'projects.json'),registry);
  let prior;
  for (const [name,value] of [['base',1],['literal',2],['edit','2+1']]) {
    const source = 'function view(){return '+value+';}\n';
    await writeFile(join(root,'ui/page.ts'),source);
    const context = await analyze(root,{quiet:true,scope:{domains:false}});
    const sourceRevision = await computeSceneSourceRevision(project);
    const [node] = await context.graph.allNodes();
    const symbol = describeCodeSymbol('demo',root,node,sourceRevision);
    const knowledgeState = replayKnowledgeLog(log);
    const definition = {
      ...resolveSceneIdentity({projectId:'demo',routeId:'/one',sourceIdentity:'ui/page.ts'}),
      referenceKeys:['/one'],label:'/one',kind:'page',origin:'route',sourceRevision,
      sourceAnchor:{path:'ui/page.ts',startLine:1,endLine:1,detector:'test',reason:'route'},
      aliases:[],tombstone:false,entryAnchorIds:[node.id],containsRefs:[],transitionRefs:[],
    };
    const graph = await deriveCanonicalSceneGraph({projectId:'demo',sourceRevision,
      definitions:[definition],context,knowledgeState});
    if(log) assert.equal((await readProjectSceneInspection(project)).stale,true);
    const result = await syncCanonicalScenes({graph,...paths,expectedHead:knowledgeState.head,
      readCurrentSourceRevision:()=>computeSceneSourceRevision(project)});
    assert.equal(result.projectionsStale,false);
    const next = await readFile(paths.knowledgeLogPath,'utf8');
    assert(next.startsWith(log));
    const appended = next.slice(log.length);
    log = next;
    const state = replayKnowledgeLog(log);
    assert.equal(result.knowledgeHead,state.head);
    assert.equal(state.nodes.get(symbol.symbolId).revision.contentFingerprint,'anchor:'+symbol.anchorId);
    assert.deepEqual([...state.edges.values()].map(e=>[e.kind,e.from,e.to]),
      ['scene-activates-code','scene-has-entry'].map(kind=>[kind,definition.sceneId,symbol.symbolId]));
    assert.equal((await readProjectSceneInspection(project)).stale,false);
    if(prior) {
      assert.notEqual(symbol.sourceRevision,prior.sourceRevision);
      assert.equal(symbol.symbolId,prior.symbolId);
      assert.equal(symbol.anchorId===prior.anchorId,name==='literal');
    }
    prior = symbol;
    const before=await capture(root);
    const pin=['--code-snapshot',result.knowledgeHead,sourceRevision,'--'];
    if(process.argv[2]==='--export') await cp(root,join(process.argv[3],name),{recursive:true});
    const run=(exe,args)=>{
      const r=spawnSync(exe,args,{cwd:root,encoding:'utf8',timeout:15000,
        env:{VESTIGIUM_LOGS_DIR:home,HOME:home,ANATOMIA_HOME:home,TMPDIR:home,PATH:'/nonexistent',ANATOMIA_VESTIGIUM:'0'}});
      assert.equal(r.error,undefined);
      return {status:r.status,stdout:r.stdout,stderr:r.stderr};
    };
    for(const flags of [['--project','demo'],['-j','-p','demo']]) {
      const args=['scenes',...flags];
      const expected=run(process.execPath,[cli,...args]);
      assert.equal(expected.status,0,JSON.stringify(expected));
      assert.equal(expected.stderr,'');
      if(flags.includes('-j')) {
        const view=JSON.parse(expected.stdout);
        assert.equal(view.stale,false);
        assert.equal(view.manifest.knowledgeHead,result.knowledgeHead);
        assert.equal(view.scenes.length,1);
        assert.deepEqual(view.scenes[0].entryCodeSymbolIds,[symbol.symbolId]);
        assert.deepEqual(view.scenes[0].reachedCodeSymbolIds,[symbol.symbolId]);
      } else assert.match(expected.stdout,/direct 1 \/ reached 1/);
      if(!process.argv[2].startsWith('--')) assert.deepEqual(run(process.argv[2],[...pin,...args]),expected);
      rows.push({name,pin,args,expected});
    }
    assert.deepEqual(await capture(root),before);
    assert.equal(await readFile(join(home,'projects.json'),'utf8'),registry);
  }
} finally { process.chdir(cwd); await rm(root,{recursive:true,force:true}); }
const golden=rows.map(r=>JSON.stringify(r)).join('\n')+'\n';
if(process.argv[2]==='--print') process.stdout.write(golden);
else {
  assert.equal(golden,await readFile(new URL('code-cli.golden',import.meta.url),'utf8'));
  console.log('code scenes',process.argv[2]==='--export'?'Node export':'Node/native parity',rows.length,'calls; original bytes matched');
}
