// Real registry derivation, persistence and MCP handler, without analysis or providers.
import assert from 'node:assert/strict';
import {mkdtempSync,rmSync,readFileSync} from 'node:fs';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {ProjectRegistry} from '../../../dist/project/registry.js';
import {saveRegistry,loadRegistry} from '../../../dist/project/store.js';
import {ProjectManager} from '../../../dist/project/manager.js';
import {AnatomiaServer} from '../../../dist/adapters/mcp.js';
import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {InMemoryTransport} from '@modelcontextprotocol/sdk/inMemory.js';

const home=mkdtempSync(join(tmpdir(),'registry-'));
const rows=[];
try {
  const r=new ProjectRegistry();
  // Fixed paths are metadata only. Neither list nor resolveId opens them.
  const first=r.add({name:'Alpha Team',rootPath:'/synthetic/other'});
  const last=r.add({name:'Alpha Team',rootPath:'/synthetic/repo'});
  assert.notEqual(first.id,last.id);
  for(const selected of [first.id,last.id]){
    r.select(selected);
    const snap=r.toSnapshot();
    for(const item of snap.projects) item.addedAt='2026-01-02T03:04:05.000Z';
    const path=await saveRegistry(ProjectRegistry.fromSnapshot(snap),home);
    const bytes=readFileSync(path,'utf8');
    const manager=new ProjectManager(await loadRegistry(home),{homeDir:home});
    assert.equal(manager.resolveId(),selected);
    assert.equal(manager.resolveId(last.id),last.id);
    assert.throws(()=>manager.resolveId('Alpha Team'));
    assert.throws(()=>manager.resolveId('unknown'));
    const server=new AnatomiaServer(manager);
    const client=new Client({name:'list',version:'1'});
    const [a,b]=InMemoryTransport.createLinkedPair();
    try {
      await server.server.connect(b);
      await client.connect(a);
      const result=await client.callTool({name:'anatomia.projects.list',arguments:{}});
      assert(!result.isError);
      assert.equal(readFileSync(path,'utf8'),bytes);
      rows.push(JSON.stringify({bytes,result}));
    } finally {await client.close();await server.server.close();}
  }
  const output=rows.join('\n')+'\n';
  if(process.argv[2]==='--print') process.stdout.write(output);
  else {
    assert.equal(output,readFileSync(new URL('projects.golden',import.meta.url),'utf8'));
    console.log('2 Node projects.list snapshots, selected, explicit and unknown ID resolution matched');
  }
} finally {rmSync(home,{recursive:true,force:true});}
