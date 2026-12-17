import assert from 'node:assert/strict';
import {readFile,writeFile,cp,mkdir} from 'node:fs/promises';
import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {InMemoryTransport} from '@modelcontextprotocol/sdk/inMemory.js';
import {StdioClientTransport} from '@modelcontextprotocol/sdk/client/stdio.js';
import {AnatomiaServer} from '../../../dist/adapters/mcp.js';
import {ProjectManager} from '../../../dist/project/manager.js';
import {ProjectRegistry} from '../../../dist/project/registry.js';
import {computeSceneSourceRevision} from '../../../dist/knowledge/scene/project-reader.js';
import {withSceneFixture} from './scene-fixture.mjs';
import {join} from 'node:path';
const name='anatomia.knowledge.migration.plan';
const client=()=>new Client({name:'plan',version:'1'});
const call=(c,args={})=>c.callTool({name,arguments:args});
async function legacy(project) {
  const registry=new ProjectRegistry();
  registry.add({...project,name:'demo',languages:['typescript']});
  const server=new AnatomiaServer(new ProjectManager(registry));
  const c=client();
  const [a,b]=InMemoryTransport.createLinkedPair();
  try {
    await server.server.connect(b);
    await c.connect(a);
    const response=await call(c);
    assert(!response.isError,JSON.stringify(response));
    assert.deepEqual(await call(c,{project:'demo'}),response);
    assert((await call(c,{project:'unknown'})).isError);
    return response;
  } finally {await c.close();await server.server.close();}
}
const results=[];
const definition=(name,description)=>JSON.stringify({name,description,presetRules:[],templateRules:[]});
const defs=[['a.json',definition('pricing','Calculate prices')],['b.json',definition('billing','Invoice customers')]];
await withSceneFixture(['/one','/two'],async ({project,paths,result,original,read,log})=>{
  const dir=join(project.knowledgeWriteRoot,'data','ontology');
  await mkdir(dir);
  const revision=await computeSceneSourceRevision(project);
  for(const [file,bytes] of defs) {
    await writeFile(join(dir,file),bytes);
    const reply=await legacy(project);
    const plan=JSON.parse(reply.content[0].text);
    assert.equal(plan.expectedHead,result.knowledgeHead);
    assert.equal(plan.transactionDraft.operations.length,results.length+1);
    assert.equal(plan.canApply,true);
    assert.equal(await computeSceneSourceRevision(project),revision);
    results.push(reply);
    if(process.argv[2]==='--export' && results.length===2)
      await cp(project.rootPath,process.argv[3],{recursive:true,errorOnExist:true,force:false});
    if(!process.argv[2].startsWith('--')) {
      const c=client();
      try {
        await c.connect(new StdioClientTransport({command:process.argv[2],cwd:project.rootPath,
          args:['--plan'],env:{PATH:'/nonexistent'}}));
        assert.deepEqual((await c.listTools()).tools.map(t=>t.name),[name]);
        assert.deepEqual(await call(c),reply);
        assert.deepEqual(await call(c,{project:'demo'}),reply);
        assert((await call(c,{project:'unknown'})).isError);
      } finally {await c.close();}
      assert.deepEqual(await legacy(project),reply);
      console.log('Node -> native -> Node SDK matched',results.length,'operations');
    }
  }
  for(const [file,bytes] of defs) assert.equal(await readFile(join(dir,file),'utf8'),bytes);
  assert.deepEqual(await read(),original);
  assert.equal(await readFile(paths.knowledgeLogPath,'utf8'),log);
});
const golden=results.map(x=>JSON.stringify(x)).join('\n')+'\n';
if(process.argv[2]==='--print') process.stdout.write(golden);
else assert.equal(golden,await readFile(new URL('plan.golden',import.meta.url),'utf8'));
