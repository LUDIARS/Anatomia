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
  const anchor='0123456789abcdef';
  const first={anchor,name:'price',path:'src/z.cpp',line:9,comment:null,specRefs:['z','a']};
  const second={...first,path:'src/a.cpp',comment:'先',specRefs:['z','b']};
  const unique={...first,anchor:'aaaaaaaaaaaaaaaa',line:10};
  const domains=[
    ['pricing','program',[first,unique]],
    ['pricing','business',[second,{...first,name:'other',comment:'追加 "一"',specRefs:['c','a']}]],
    ['tax','program',[{...second,comment:'後',specRefs:['a']},{...first,line:11}]],
    ['extra','business',[{...unique,anchor:'bbbbbbbbbbbbbbbb'}]],
  ].map(([id,layer,functions])=>({id,layer,name:id,functionCount:functions.length,functions}));
  await writeDomainLocator(dir,'sample',createHash('sha256').update('fixture').digest('hex'),
    '2026-01-02T03:04:05.000Z',{domains});
  const base=join(dir,'domain-locator');
  const active=join(base,JSON.parse(readFileSync(join(base,'current.json'))).generation);
  const catalog=readFileSync(join(active,'catalog.json'),'utf8');
  const shards=Object.fromEntries(JSON.parse(catalog).domains.map(({shard})=>[shard,readFileSync(join(active,shard),'utf8')]));
  rows.push({catalog,shards});
  const query=args=>peer.callTool({name:'anatomia.map.function',arguments:args});
  for (const args of [{anchor},{anchor:unique.anchor,project:'sample'},{anchor:'bbbbbbbbbbbbbbbb'},
                      {anchor:'0000000000000000'}]) {
    const result=await query(args);
    assert(!result.isError);
    const page=JSON.parse(result.content[0].text);
    assert.equal(page.freshness,'unchecked');
    assert.equal(page.functions.length,[3,1,1,0][rows.length-1]);
    rows.push({args,result});
  }
  assert((await query({anchor,project:'unknown'})).isError);
} finally {await peer.close();await server.server.close();}
assert.equal(readFileSync(join(home,'projects.json'),'utf8'),registry);
const output=rows.map(x=>JSON.stringify(x)).join('\n')+'\n';
if(process.argv[3]==='--print') process.stdout.write(output);
else assert.equal(output,readFileSync(new URL('map_anchor.golden',import.meta.url),'utf8'));
