import assert from 'node:assert/strict';
import {readFile} from 'node:fs/promises';
import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {InMemoryTransport} from '@modelcontextprotocol/sdk/inMemory.js';
import {StdioClientTransport} from '@modelcontextprotocol/sdk/client/stdio.js';
import {AnatomiaServer} from '../../../dist/adapters/mcp.js';
import {ProjectManager} from '../../../dist/project/manager.js';
import {ProjectRegistry} from '../../../dist/project/registry.js';
import {syncCanonicalScenes} from '../../../dist/knowledge/scene/sync.js';
import {withSceneFixture} from './scene-fixture.mjs';

const name = 'anatomia.scenes';
const client = () => new Client({name:'scene-test',version:'1'});
const call = (c,args) => c.callTool({name,arguments:args});
const graphFor = routes => withSceneFixture(routes,async ({graph})=>graph);
const clear = await graphFor([]);
const replacement = await graphFor(['/one','/three']);
const statusName = 'anatomia.knowledge.status';
const status = (c,args) => c.callTool({name:statusName,arguments:args});
const results = [], statuses = [];
await withSceneFixture(['/one','/two'],async ({project,graph,paths,result})=>{
  const registry = new ProjectRegistry();
  registry.add({...project,name:'demo',languages:['typescript']});
  const server = new AnatomiaServer(new ProjectManager(registry));
  const c = client();
  const [a,b] = InMemoryTransport.createLinkedPair();
  try {
    await server.server.connect(b);
    await c.connect(a);
    let head = result.knowledgeHead;
    for(const next of [null,clear,replacement,graph]) {
      if(next) {
        const commit = await syncCanonicalScenes({...paths,graph:next,expectedHead:head});
        assert.equal(commit.projectionsStale,false);
        head = commit.knowledgeHead;
      }
      const response = await call(c,{project:'demo'});
      assert(!response.isError,JSON.stringify(response));
      assert.deepEqual(await call(c,{}),response);
      const inspection = JSON.parse(response.content[0].text);
      assert.equal(inspection.manifest.knowledgeHead,head);
      assert.equal(inspection.stale,false);
      assert.deepEqual(inspection.scenes,inspection.manifest.scenes.map(s=>({...s,annotation:null})));
      const reply = await status(c,{project:'demo'});
      assert(!reply.isError);
      assert.deepEqual(await status(c,{}),reply);
      assert.deepEqual(JSON.parse(reply.content[0].text),{projectId:'demo',knowledgeHead:head,
        sourceRevision:inspection.manifest.sourceRevision,rebuildRequired:false,sceneProjection:'current',staleReasons:[]});
      statuses.push(reply);
      results.push(response);
    }
    assert((await status(c,{project:'unknown'})).isError);
    assert((await call(c,{project:'unknown'})).isError);
  } finally { await c.close(); await server.server.close(); }
});
const golden = results.map(x=>JSON.stringify(x)).join('\n')+'\n';
const statusGolden = statuses.map(x=>JSON.stringify(x)).join('\n')+'\n';
if(process.argv[2]==='--print-status') process.stdout.write(statusGolden);
else if(process.argv[2]==='--print') process.stdout.write(golden);
else {
  assert.equal(statusGolden,await readFile(new URL('status.golden',import.meta.url),'utf8'));
  assert.equal(golden,await readFile(new URL('mcp.golden',import.meta.url),'utf8'));
  for(const [i,fixture] of ['full','clear','replace','restore','partial','unsupported'].entries()) {
    const c = client();
    try {
      await c.connect(new StdioClientTransport({command:process.argv[2],args:['--fixture',fixture],
        env:{PATH:'/nonexistent'}}));
      assert.deepEqual((await c.listTools()).tools.map(t=>t.name),[name,statusName]);
      if(i<statuses.length) {
        assert.deepEqual(await status(c,{project:'demo'}),statuses[i]);
        assert.deepEqual(await status(c,{}),statuses[i]);
      } else assert((await status(c,{})).isError);
      assert((await status(c,{project:'unknown'})).isError);
      if(i<results.length) {
        assert.deepEqual(await call(c,{project:'demo'}),results[i]);
        assert.deepEqual(await call(c,{}),results[i]);
      } else assert((await call(c,{})).isError);
      assert((await call(c,{project:'unknown'})).isError);
    } finally { await c.close(); }
    console.log('SDK stdio verified',fixture);
  }
}
