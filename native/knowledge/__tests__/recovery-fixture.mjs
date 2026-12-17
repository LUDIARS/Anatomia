import assert from 'node:assert/strict';
import {readFile,writeFile} from 'node:fs/promises';
import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {InMemoryTransport} from '@modelcontextprotocol/sdk/inMemory.js';
import {StdioClientTransport} from '@modelcontextprotocol/sdk/client/stdio.js';
import {AnatomiaServer} from '../../../dist/adapters/mcp.js';
import {ProjectManager} from '../../../dist/project/manager.js';
import {ProjectRegistry} from '../../../dist/project/registry.js';
import {computeSceneSourceRevision} from '../../../dist/knowledge/scene/project-reader.js';
import {withSceneFixture} from './scene-fixture.mjs';

const client = () => new Client({name:'recovery',version:'1'});
const query = c => c.callTool({name:'anatomia.scenes',arguments:{project:'demo'}});
const status = c => c.callTool({name:'anatomia.knowledge.status',arguments:{project:'demo'}});
async function legacy(project) {
  const registry = new ProjectRegistry();
  registry.add({...project,name:'demo',languages:['typescript']});
  const server = new AnatomiaServer(new ProjectManager(registry));
  const c = client();
  const [a,b] = InMemoryTransport.createLinkedPair();
  try {
    await server.server.connect(b);
    await c.connect(a);
    return [await query(c),await status(c)];
  } finally { await c.close(); await server.server.close(); }
}

await withSceneFixture(['/one','/two'],async ({project,paths,result,original,read,log,shorten})=>{
  const [before,expected] = await legacy(project);
  assert(!expected.isError && JSON.parse(expected.content[0].text).sceneProjection==="current");
  assert(!before.isError);
  const c = client();
  try {
    await c.connect(new StdioClientTransport({command:process.argv[2],cwd:project.knowledgeWriteRoot,
      args:['--snapshot',result.knowledgeHead,await computeSceneSourceRevision(project)],
      env:{PATH:'/nonexistent'}}));
    assert.deepEqual(await query(c),before);
    assert.deepEqual(await status(c),expected);
    assert.deepEqual(await read(),original);
    const partial = await shorten(false);
    const failed = await query(c);
    assert(failed.isError);
    assert((await status(c)).isError);
    assert.deepEqual(failed.content,[{type:'text',text:'Scene inspection unavailable'}]);
    assert.deepEqual(await read(),partial);
    // Restore the injected damage in the disposable fixture, before switching back.
    const [,bytes] = original.files.find(([path])=>path==='scene-manifest.json');
    await writeFile(paths.manifestPath,bytes);
    assert.deepEqual(await query(c),before);
    assert.deepEqual(await status(c),expected);
  } finally { await c.close(); }
  assert.deepEqual(await legacy(project),[before,expected]);
  assert.deepEqual(await read(),original);
  assert.equal(await readFile(paths.knowledgeLogPath,'utf8'),log);
  console.log('scenes + status, same disk snapshot: Node -> native -> partial rejected -> fixture restored -> native -> fresh Node server matched');
});
