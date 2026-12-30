// Test-only adapter. The callback can also drive a future MCP client against
// the isolated project. No installed project, credentials or model required.
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {mkdtemp, mkdir, readFile, writeFile, rm} from 'node:fs/promises';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {deriveCanonicalSceneGraph} from '../../../dist/knowledge/scene/derive.js';
import {resolveSceneIdentity} from '../../../dist/knowledge/scene/inventory.js';
import {syncCanonicalScenes} from '../../../dist/knowledge/scene/sync.js';
import {buildSceneProjection} from '../../../dist/knowledge/scene/projection.js';
import {computeSceneSourceRevision, sceneKnowledgePaths, readProjectSceneInspection}
  from '../../../dist/knowledge/scene/project-reader.js';
import {replayKnowledgeLog} from '../../../dist/knowledge/log.js';
import {canonicalJson} from '../../../dist/knowledge/canonical-json.js';
import {writeGeneratedArtifacts} from '../../../dist/knowledge/artifact-writer.js';

const digest = bytes => 'sha256:' + createHash('sha256').update(bytes).digest('hex');

export async function withSceneFixture(routes, visit) {
  const root = await mkdtemp(join(tmpdir(), 'anatomia-scenes-'));
  try {
    const project = {id:'demo', rootPath:root, knowledgeWriteRoot:join(root,'spec')};
    await mkdir(project.knowledgeWriteRoot);
    const paths = sceneKnowledgePaths(project);
    // Empty source tree keeps the real source revision independent of temp paths.
    const sourceRevision = await computeSceneSourceRevision(project);
    const definitions = routes.map((routeId,i) => ({
      ...resolveSceneIdentity({projectId:project.id,routeId,sourceIdentity:'ui/page.ts'}),
      referenceKeys:[routeId], label:routeId, kind:'page', origin:'route', sourceRevision,
      sourceAnchor:{path:'ui/page.ts',startLine:1,endLine:1,detector:'test',reason:'route'},
      aliases:[], tombstone:false, entryAnchorIds:[], containsRefs:[],
      transitionRefs:i===0 ? routes.slice(1) : [],
    }));
    const graph = await deriveCanonicalSceneGraph({projectId:project.id, sourceRevision,
      definitions, context:{graph:{allNodes:async()=>[]}}, knowledgeState:replayKnowledgeLog('')});
    const result = await syncCanonicalScenes({graph, ...paths, expectedHead:null});
    assert.equal(result.projectionsStale,false);
    const log = await readFile(paths.knowledgeLogPath,'utf8');
    const state = replayKnowledgeLog(log);
    assert.equal(state.head,result.knowledgeHead);
    assert.equal(state.transactions[0].analysisSnapshotId,'scene:'+graph.definitionFingerprint);
    assert.equal(state.transactions[0].sourceRevisions.code,sourceRevision);
    // Independently rebuild from canonical nodes and edges, never from disk projections.
    const owner = 'scene-definition:'+project.id;
    const scenes = [...state.nodes.values()].filter(n=>n.kind==='scene' && n.data.derivedOwner===owner)
      .map(({data:{derivedOwner,...scene}})=>scene).sort((a,b)=>a.id.localeCompare(b.id));
    const edges = [...state.edges.values()].filter(e=>e.evidence.derivedOwner===owner)
      .sort((a,b)=>a.id.localeCompare(b.id));
    assert.deepEqual(scenes,graph.scenes);
    assert.deepEqual(edges,graph.edges);
    const artifacts = buildSceneProjection({projectId:project.id,sourceRevision,
      definitionFingerprint:graph.definitionFingerprint,scenes,edges},state.head).artifacts;
    const entries = artifacts.map(({path,entityId,content})=>({path,entityId,contentHash:digest(content)}))
      .sort((a,b)=>a.path.localeCompare(b.path));
    const reference = {project:project.id, head:state.head, sourceRevision,
      fingerprint:graph.definitionFingerprint, ids:scenes.map(s=>s.id), entries};
    const inspect = () => readProjectSceneInspection(project);
    const full = await inspect();
    assert(!full.stale && full.scenes.length===routes.length);
    const read = async () => {
      const manifest = await readFile(join(paths.generatedRoot,'manifest.json'),'utf8');
      const files = await Promise.all(entries.map(async ({path})=>
        [path,await readFile(join(paths.generatedRoot,path),'utf8')]));
      return {manifest,files};
    };
    const original = await read();
    const stored = JSON.parse(original.manifest);
    assert.deepEqual(stored.files,entries);
    assert.equal(stored.outputFingerprint,digest(canonicalJson(entries)));
    const shorten = async (rewriteInventory=false) => {
      assert(scenes.length>1);
      const content = canonicalJson({...result.manifest,scenes:scenes.slice(0,1)})+'\n';
      if (rewriteInventory) {
        await writeGeneratedArtifacts({generatedRoot:paths.generatedRoot,
          artifacts:artifacts.map(a=>a.path==='scene-manifest.json'?{...a,content}:a),
          knowledgeHead:state.head,sourceRevision,sourceFingerprint:graph.definitionFingerprint,
          generatorSchema:1,projectionSchema:1});
      } else await writeFile(paths.manifestPath,content);
      return read();
    };
    return await visit({project,paths,graph,result,log,reference,original,shorten,inspect,read});
  } finally { await rm(root,{recursive:true,force:true}); }
}

// Emit C++ test constants only. The on-disk inputs above use existing Node formats.
const literal = value => JSON.stringify(value);
const list = rows => '{'+rows.join(',\n')+'}';
const snapshot = ({manifest,files}) => '{'+literal(manifest)+',\n'+
  list(files.map(([path,bytes])=>'{'+literal(path)+','+literal(bytes)+'}'))+'}';
async function golden() {
  let output = '// Generated by scene-fixture.mjs from synthetic Node projections.\n';
  for (const [name,routes] of [['full',['/one','/two']],['later',['/one','/three']],['empty',[]]]) {
    await withSceneFixture(routes,async ({reference:r,original,shorten,inspect})=>{
      output += 'const Reference '+name+'_ref{{'+[r.project,r.head,r.sourceRevision,r.fingerprint].map(literal).join(',')+
        ',1,1,1},true,'+list(r.ids.map(literal))+',\n'+
        list(r.entries.map(e=>'{'+[e.path,e.entityId,e.contentHash].map(literal).join(',')+'}'))+'};\n';
      output += 'const Snapshot '+name+' = '+snapshot(original)+';\n';
      if(name==='full'){
        assert(original.files.find(([p])=>p==='scene-edges.jsonl')[1].length>0);
        for(const rewrite of [false,true]){
          const partial=await shorten(rewrite);
          const old=await inspect();
          console.error('legacy', {rewrite, count:old.scenes.length, stale:old.stale});
          assert.equal(old.scenes.length,1);
          assert.equal(old.stale,false);
          output += 'const Snapshot '+(rewrite?'rehashed':'shortened')+' = '+snapshot(partial)+';\n';
        }
      }
    });
  }
  return output;
}
if (process.argv[1]===fileURLToPath(import.meta.url)) {
  const output=await golden();
  if(process.argv.includes('--print')) process.stdout.write(output);
  else assert.equal(output,await readFile(new URL('scenes.inc',import.meta.url),'utf8'));
}
