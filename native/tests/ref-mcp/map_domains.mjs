// Real Node writer, persisted project IDs and MCP SDK. Only synthetic inputs.
import assert from 'node:assert/strict';
import {mkdirSync,readFileSync,writeFileSync} from 'node:fs';
import {join,resolve} from 'node:path';
import {createHash} from 'node:crypto';
import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {InMemoryTransport} from '@modelcontextprotocol/sdk/inMemory.js';
import {ProjectManager} from '../../../dist/project/manager.js';
import {AnatomiaServer} from '../../../dist/adapters/mcp.js';
import {writeDomainLocator} from '../../../dist/web-cache/domain-locator-store.js';

const home=resolve(process.argv[2]);
mkdirSync(home,{mode:0o700});
process.env.HOME=home;
process.env.ANATOMIA_HOME=home;
process.env.ANATOMIA_VESTIGIUM='0';
const ids=['sample','other'];
const projects=ids.map(id=>{
  const rootPath=join(home,id);
  mkdirSync(rootPath);
  return {id,name:'Same',rootPath,addedAt:'2026-01-02T03:04:05.000Z'};
});
const registry=JSON.stringify({version:1,selected:'sample',projects});
writeFileSync(join(home,'projects.json'),registry);
const manager=await ProjectManager.load({homeDir:home});
const server=new AnatomiaServer(manager);
const peer=new Client({name:'catalog',version:'1'});
const [a,b]=InMemoryTransport.createLinkedPair();
const rows=[];
try {
  await server.server.connect(b);
  await peer.connect(a);
  for(const [project,n] of [['sample',1],['other',2],['sample',3]]) {
    const dir=manager.cache.dirFor(project);
    const functions=Array.from({length:n},(_,i)=>({anchor:(10+i).toString(16).padStart(16,'0'),
      name:'calculate'+i,path:'src/pricing.cpp',line:i+1,comment:null,specRefs:[]}));
    const domains=['business','program'].map(layer=>({id:'pricing',layer,
      name:layer==='business'?'価格 "計算"':'pricing',functionCount:n,functions}));
    const fingerprint=createHash('sha256').update(project+'\0'+n).digest('hex');
    await writeDomainLocator(dir,project,fingerprint,'2026-01-02T03:04:0'+n+'.000Z',{domains});
    const pointer=readFileSync(join(dir,'domain-locator/current.json'),'utf8');
    const catalog=readFileSync(join(dir,'domain-locator',JSON.parse(pointer).generation,'catalog.json'),'utf8');
    const args=n===1?{}:{project};
    const result=await peer.callTool({name:'anatomia.map.domains',arguments:args});
    assert(!result.isError);
    assert.equal(result.content[0].text,catalog);
    assert.equal(JSON.parse(catalog).domains.length,2);
    rows.push({project,args,catalog,result});
  }
  assert((await peer.callTool({name:'anatomia.map.domains',arguments:{project:'unknown'}})).isError);
} finally {await peer.close();await server.server.close();}
assert.equal(readFileSync(join(home,'projects.json'),'utf8'),registry);
const output=rows.map(x=>JSON.stringify(x)).join('\n')+'\n';
if(process.argv[3]==='--print') process.stdout.write(output);
else assert.equal(output,readFileSync(new URL('map_domains.golden',import.meta.url),'utf8'));
