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
import {domainEntityId} from '../../../dist/knowledge/identity.js';
import {replayKnowledgeLog,writeKnowledgeTransaction} from '../../../dist/knowledge/log.js';

const q = JSON.stringify;
const rows = values => '{'+values.join(',\n')+'}';
let output = '// Generated from synthetic scene sync revisions by revision-fixture.mjs.\n';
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
  const domain = domainEntityId('demo','first');
  const ownership = join(paths.writeRoot,'data','ownership-test.jsonl');
  let ownerHead = null;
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
    // Independent Node control. Human approval events are outside native scene replay.
    const revision = {sourceRevision,contentFingerprint:'anchor:'+symbol.anchorId};
    const ops = [{op:'upsert-node',record:{id:symbol.symbolId,kind:'code-symbol',revision}}];
    if(!ownerHead) ops.push({op:'upsert-node',record:{id:domain,kind:'domain',
      revision:{sourceRevision,contentFingerprint:sourceRevision}}},
      {op:'upsert-edge',record:{id:'edge:owner',kind:'domain-owns-code',from:domain,to:symbol.symbolId}});
    const tx = await writeKnowledgeTransaction(ownership,{transactionId:'tx:'+name,
      analysisSnapshotId:sourceRevision,sourceRevisions:{code:sourceRevision,spec:null,trace:null},
      origin:'human-approval',operations:ops,provenance:{proposalIds:[],
        approval:{kind:'human',reviewRef:'synthetic-fixture'},generatorSchema:1}},ownerHead);
    ownerHead = tx.transactionHash;
    const owned = replayKnowledgeLog(await readFile(ownership,'utf8'));
    assert.deepEqual([...owned.edges.values()].map(e=>[e.kind,e.from,e.to]),
      [['domain-owns-code',domain,symbol.symbolId]]);
    assert.deepEqual(owned.nodes.get(symbol.symbolId).revision,revision);
    console.error(name,sourceRevision,symbol.anchorId,symbol.symbolId,domain);
    const manifest = await readFile(join(paths.generatedRoot,'manifest.json'),'utf8');
    const entries = JSON.parse(manifest).files;
    const files = await Promise.all(entries.map(async e=>
      rows([q(e.path),q(await readFile(join(paths.generatedRoot,e.path),'utf8'))])));
    output += 'const std::string '+name+'_line = '+q(appended)+';\n';
    output += 'const std::string '+name+'_source = '+q(source)+';\n';
    output += 'const CodeEvidence '+name+'_code'+rows([sourceRevision,symbol.qualifiedName,
      symbol.anchorId].map(q))+';\n';
    output += 'const Reference '+name+'_ref{{'+
      [graph.projectId,state.head,sourceRevision,graph.definitionFingerprint].map(q).join(',')+
      ',1,1,1},true,'+rows([q(definition.sceneId)])+',\n'+
      rows(entries.map(e=>rows([e.path,e.entityId,e.contentHash].map(q))))+'};\n';
    output += 'const Snapshot '+name+'_snapshot{'+q(manifest)+',\n'+rows(files)+'};\n';
  }
} finally { process.chdir(cwd); await rm(root,{recursive:true,force:true}); }
if(process.argv.includes('--print')) process.stdout.write(output);
else assert.equal(output,await readFile(new URL('revision.inc',import.meta.url),'utf8'));
