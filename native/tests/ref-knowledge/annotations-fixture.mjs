import assert from 'node:assert/strict';
import {readFile,writeFile,mkdir,cp} from 'node:fs/promises';
import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {InMemoryTransport} from '@modelcontextprotocol/sdk/inMemory.js';
import {StdioClientTransport} from '@modelcontextprotocol/sdk/client/stdio.js';
import {AnatomiaServer} from '../../../dist/adapters/mcp.js';
import {ProjectManager} from '../../../dist/project/manager.js';
import {ProjectRegistry} from '../../../dist/project/registry.js';
import {computeSceneSourceRevision} from '../../../dist/knowledge/scene/project-reader.js';
import {withSceneFixture} from './scene-fixture.mjs';
import {join} from 'node:path';
const client=()=>new Client({name:'annotations',version:'1'});
const call=(c,args={})=>c.callTool({name:'anatomia.scenes',arguments:args});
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
    return response;
  } finally {await c.close();await server.server.close();}
}
const results=[];
await withSceneFixture(['/one','/two'],async ({project,paths,result,original,read,log})=>{
  const baseline=JSON.parse((await legacy(project)).content[0].text);
  const [first,second]=baseline.scenes.map(s=>s.id);
  const dir=join(paths.writeRoot,'data','scene-annotations');
  const revision=await computeSceneSourceRevision(project);
  await mkdir(dir);
  const annotations=[
    ['a.md',{sceneId:second,label:'請求画面'}],
    ['b.md',{sceneId:first,label:'Pricing',description:'Unit prices',reviewNote:'Check rounding'}]
  ];
  const stored=new Map();
  for(const [file,note] of annotations) {
    const bytes=['---','type: data','title: "Scene display"','service: "demo"','x-anatomia:',
      '  kind: scene-annotation','  scene-id: "'+note.sceneId+'"','  label: "'+note.label+'"',
      ...(note.description?['  description: "'+note.description+'"','  review-note: "'+note.reviewNote+'"']:[]),
      '---','','# Scene display annotation',''].join('\n');
    stored.set(file,bytes);
    await writeFile(join(dir,file),bytes);
    const reply=await legacy(project);
    const body=JSON.parse(reply.content[0].text);
    assert.deepEqual(body.manifest,baseline.manifest);
    assert.equal(body.stale,false);
    assert.equal(await computeSceneSourceRevision(project),revision);
    assert.equal(body.scenes.filter(s=>s.annotation).length,stored.size);
    assert.deepEqual(body.scenes.find(s=>s.id===note.sceneId).annotation,note);
    results.push(reply);
    if(process.argv[2]==='--export' && stored.size===2)
      await cp(paths.writeRoot,process.argv[3],{recursive:true,errorOnExist:true,force:false});
    if(!process.argv[2].startsWith('--')) {
      const c=client();
      try {
        await c.connect(new StdioClientTransport({command:process.argv[2],cwd:paths.writeRoot,
          args:['--snapshot',result.knowledgeHead,revision],env:{PATH:'/nonexistent'}}));
        assert.deepEqual(await call(c),reply);
        assert.deepEqual(await call(c,{project:'demo'}),reply);
      } finally {await c.close();}
      assert.deepEqual(await legacy(project),reply);
      console.log('Node -> native -> Node matched',stored.size,'annotations');
    }
    for(const [path,text] of stored) assert.equal(await readFile(join(dir,path),'utf8'),text);
    assert.deepEqual(await read(),original);
    assert.equal(await readFile(paths.knowledgeLogPath,'utf8'),log);
  }
});
const golden=results.map(x=>JSON.stringify(x)).join('\n')+'\n';
if(process.argv[2]==='--print') process.stdout.write(golden);
else assert.equal(golden,await readFile(new URL('annotations.golden',import.meta.url),'utf8'));
