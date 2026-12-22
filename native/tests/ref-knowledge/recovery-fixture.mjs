import assert from 'node:assert/strict';
import {readFile,writeFile,rename,chmod,stat} from 'node:fs/promises';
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
  const saved=paths.manifestPath+'.held';
  async function absent(action) {
    await rename(paths.manifestPath,saved);
    try { return await action(); }
    finally { await rename(saved,paths.manifestPath); }
  }
  const missing=await absent(async ()=>{
    const [,reply]=await legacy(project);
    assert(!reply.isError);
    assert.deepEqual(JSON.parse(reply.content[0].text),{projectId:'demo',knowledgeHead:result.knowledgeHead,
      sourceRevision:null,rebuildRequired:true,sceneProjection:'missing',staleReasons:['manifest-missing']});
    assert.equal(await readFile(paths.knowledgeLogPath,'utf8'),log);
    return reply;
  });
  const golden=JSON.stringify(missing)+'\n';
  if(process.argv[2]==='--print-missing') { process.stdout.write(golden); return; }
  assert.equal(golden,await readFile(new URL('missing.golden',import.meta.url),'utf8'));
  const c = client();
  try {
    await c.connect(new StdioClientTransport({command:process.argv[2],cwd:project.knowledgeWriteRoot,
      args:['--snapshot',result.knowledgeHead,await computeSceneSourceRevision(project)],
      env:{PATH:'/nonexistent'}}));
    assert.deepEqual(await query(c),before);
    assert.deepEqual(await status(c),expected);
    assert.deepEqual(await read(),original);
    await absent(async ()=>{
      assert.deepEqual(await status(c),missing);
      assert((await query(c)).isError);
      assert.equal(await readFile(paths.knowledgeLogPath,'utf8'),log);
      await assert.rejects(stat(paths.manifestPath),{code:'ENOENT'});
    });
    assert.deepEqual(await status(c),expected);
    const mode=(await stat(paths.manifestPath)).mode & 0o777;
    await chmod(paths.manifestPath,0);
    try {
      await assert.rejects(readFile(paths.manifestPath),{code:'EACCES'});
      assert((await status(c)).isError);
      assert((await query(c)).isError);
    } finally { await chmod(paths.manifestPath,mode); }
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
  console.log('scenes + status, same disk snapshot: Node -> native -> confirmed missing -> restored -> EACCES rejected -> partial rejected -> fixture restored -> native -> fresh Node server matched');
});
