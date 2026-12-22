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
  const dir=manager.cache.dirFor('sample');
  const domains=[['pricing','business',4],['pricing','program',2],['invoice','program',201]].map(([id,layer,n])=>{
    const functions=Array.from({length:n},(_,i)=>({anchor:(10+i).toString(16).padStart(16,'0'),
      name:i%2?'sum':'getPrice',path:'src/'+layer+'.cpp',line:i+1,
      comment:i?null:'価格 "計算"',specRefs:i?[]:['spec/a.md','spec/b.md']}));
    return {id,layer,name:id,functionCount:n,functions};
  });
  await writeDomainLocator(dir,'sample',createHash('sha256').update('fixture').digest('hex'),
    '2026-01-02T03:04:05.000Z',{domains});
  const base=join(dir,'domain-locator');
  const active=join(base,JSON.parse(readFileSync(join(base,'current.json'))).generation);
  const catalog=readFileSync(join(active,'catalog.json'),'utf8');
  const shards=Object.fromEntries(JSON.parse(catalog).domains.map(({shard})=>[shard,readFileSync(join(active,shard),'utf8')]));
  rows.push({catalog,shards});
  const query=args=>peer.callTool({name:'anatomia.map.functions',arguments:args});
  const q={domainId:'pricing',layer:'business'};
  for (const args of [q,{...q,project:'sample',layer:'program'},{...q,name:'PrIC',limit:1},
      {...q,name:'SUM',offset:1},{domainId:'invoice'},{domainId:'invoice',limit:250},
      {domainId:'invoice',offset:200},{...q,offset:4},{...q,name:'absent'}]) {
    const result=await query(args);
    assert(!result.isError);
    const page=JSON.parse(result.content[0].text);
    assert.equal(page.freshness,'unchecked');
    assert.equal(page.functions.length,[4,2,1,1,50,200,1,0,0][rows.length-1]);
    rows.push({args,result});
  }
  for (const args of [{domainId:'pricing'},{domainId:'unknown'},{...q,project:'unknown'}])
    assert((await query(args)).isError);
} finally {await peer.close();await server.server.close();}
assert.equal(readFileSync(join(home,'projects.json'),'utf8'),registry);
const output=rows.map(x=>JSON.stringify(x)).join('\n')+'\n';
if(process.argv[3]==='--print') process.stdout.write(output);
else assert.equal(output,readFileSync(new URL('map_functions.golden',import.meta.url),'utf8'));
