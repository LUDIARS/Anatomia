import assert from 'node:assert/strict';
import {readFile,writeFile,rename,chmod,stat} from 'node:fs/promises';
import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {InMemoryTransport} from '@modelcontextprotocol/sdk/inMemory.js';
import {StdioClientTransport} from '@modelcontextprotocol/sdk/client/stdio.js';
import {AnatomiaServer} from '../../../dist/adapters/mcp.js';
import {ProjectManager} from '../../../dist/project/manager.js';
import {ProjectRegistry} from '../../../dist/project/registry.js';
import {computeSceneSourceRevision} from '../../../dist/knowledge/scene/project-reader.js';
import {syncCanonicalScenes} from '../../../dist/knowledge/scene/sync.js';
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

// Two independent, private Node writer histories share an identical first commit.
const clear=await withSceneFixture([],async ({graph})=>graph);
const next=await withSceneFixture(['/one','/two'],async ({paths,result,log,project})=>{
  const update=await syncCanonicalScenes({...paths,graph:clear,expectedHead:result.knowledgeHead});
  assert.equal(update.projectionsStale,false);
  const chain=await readFile(paths.knowledgeLogPath,'utf8');
  assert(chain.startsWith(log) && chain.length>log.length);
  return {prefix:log,chain,head:update.knowledgeHead,revision:await computeSceneSourceRevision(project)};
});
await withSceneFixture(['/one','/two'],async ({project,paths,original,read,log})=>{
  const before=await legacy(project);
  assert.equal(log,next.prefix);
  assert.equal(await computeSceneSourceRevision(project),next.revision);
  const c=client();
  try {
    await writeFile(paths.knowledgeLogPath,next.chain);
    const [,reply]=await legacy(project);
    assert(!reply.isError);
    const golden=JSON.stringify(reply)+'\n';
    if(process.argv[2]==='--print-stale') { process.stdout.write(golden); return; }
    assert.equal(golden,await readFile(new URL('stale.golden',import.meta.url),'utf8'));
    assert.deepEqual(JSON.parse(reply.content[0].text),{projectId:'demo',knowledgeHead:next.head,
      sourceRevision:next.revision,rebuildRequired:true,sceneProjection:'stale',staleReasons:['knowledge-head-mismatch']});
    await c.connect(new StdioClientTransport({command:process.argv[2],cwd:project.knowledgeWriteRoot,
      args:['--snapshot',next.head,next.revision],env:{PATH:'/nonexistent'}}));
    assert.deepEqual(await status(c),reply);
    assert((await query(c)).isError);
    const file=paths.manifestPath;
    const mode=(await stat(file)).mode & 0o777;
    await chmod(file,0);
    try {
      await assert.rejects(readFile(file),{code:'EACCES'});
      assert((await status(c)).isError);
    } finally {await chmod(file,mode);}
    await rename(file,file+'.held');
    try {assert((await status(c)).isError);}
    finally {await rename(file+'.held',file);}
    const bytes=await readFile(file);
    await writeFile(file,bytes.subarray(0,-1));
    try {assert((await status(c)).isError);}
    finally {await writeFile(file,bytes);}
    assert.deepEqual(await status(c),reply);
    assert.deepEqual(await read(),original);
    assert.equal(await readFile(paths.knowledgeLogPath,'utf8'),next.chain);
    await writeFile(paths.knowledgeLogPath,log);
    assert((await status(c)).isError); // pinned newer head must not silently follow rollback
  } finally {
    await c.close();
    await writeFile(paths.knowledgeLogPath,log);
  }
  assert.deepEqual(await legacy(project),before);
  assert.equal(await readFile(paths.knowledgeLogPath,'utf8'),log);
  assert.deepEqual(await read(),original);
  console.log('stale disk SDK match; scenes, EACCES, absent, corrupt, rollback rejected; original Node readback matched');
});
