import assert from 'node:assert/strict';
import {mkdtempSync,mkdirSync,readFileSync,writeFileSync,readdirSync,rmSync} from 'node:fs';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {InMemoryTransport} from '@modelcontextprotocol/sdk/inMemory.js';
import {StdioClientTransport} from '@modelcontextprotocol/sdk/client/stdio.js';
import {AnatomiaServer} from '../../../dist/adapters/mcp.js';
import {analyze} from '../../../dist/core.js';
import {EMBED_CACHE_VERSION} from '../../../dist/cache/embedding.js';
import {CARD_PROMPT_VERSION} from '../../../dist/domains/card.js';
const root=mkdtempSync(join(tmpdir(),'target-'));
const repo=join(root,'repo'),store=join(root,'cache');
const before='int echo(int x){return x;}';
const after='int echo(int x){return 7;}';
const patch=(path,old=before,post=after)=>[
  'diff --git a/'+path+' b/'+path,'--- a/'+path,'+++ b/'+path,
  '@@ -1 +1 @@','-'+old,'+'+post,''].join('\n');
const client=()=>new Client({name:'target-test',version:'1'});
const call=(c,diff)=>c.callTool({name:'anatomia.verify',arguments:{diff}});
const paths=['src/cache/work.cpp','src/providers/work.cpp','engine/work.cpp','engine/free.cpp'];
const sources=[...paths,'src/cache/ignored.cpp'];
const locations=['plugins','spec/domains','spec/data/ontology','.anatomia/domains'];
const names=['custom','current','derived','legacy'];
// The frozen definition, so that a file joining the live domain leaves this golden alone.
const reference=JSON.stringify(JSON.parse(readFileSync(new URL('domains.data',import.meta.url),'utf8')).defs
  .find(d=>d.name==='deterministic-cache'));
const inputs=[...sources.map(p=>patch(p)),patch('engine/absent.cpp'),after];
const configs=names.map(name=>JSON.stringify({name,description:name,presetRules:[],templateRules:[],
  membership:[{pathPattern:'^engine/work[.]cpp$',namePattern:'^echo$'},
    {pathPattern:'^src/cache/work[.]cpp$'},{pathPattern:'^engine/free[.]cpp$',namePattern:'^other$'}]}));
let calls=0;
const providers={
  llm:async prompt=>{++calls;return JSON.stringify({summary:prompt.split('\n')[0],rules:[],specRefs:[],complexity:'low'});},
  embed:async texts=>{++calls;return texts.map(t=>t==='Domain: deterministic-cache'?[0,1]:[1,0]);},
  llmModelId:'stub',embedModelId:'embed',describe:()=> 'stub'
};
const files=()=>readdirSync(store).sort().map(k=>k+' '+readFileSync(join(store,k),'utf8'));
const rows=[];
try {
  for(const key of ['ANATOMIA_CACHE_REDIS','ANATOMIA_CACHE_LOG','ANATOMIA_PLUGIN_DIR','ANATOMIA_BUILTIN_DOMAINS'])
    delete process.env[key];
  process.env.ANATOMIA_CACHE_DIR=store;
  assert.deepEqual([CARD_PROMPT_VERSION,EMBED_CACHE_VERSION],['2','1']);
  for(const p of sources){
    mkdirSync(join(repo,p,'..'),{recursive:true});
    writeFileSync(join(repo,p),before+'\n');
  }
  for(const [i,dir] of locations.entries()){
    mkdirSync(join(repo,dir),{recursive:true});
    writeFileSync(join(repo,dir,'common.json'),reference);
    writeFileSync(join(repo,dir,'choice.json'),configs[i]);
  }
  for(const mode of ['explicit','environment','current','derived','legacy']){
    const i=mode==='explicit'||mode==='environment'?0:names.indexOf(mode);
    const name=names[i];
    const env={PATH:'/nonexistent'};
    if(i===0) env.ANATOMIA_PLUGIN_DIR=join(repo,locations[mode==='explicit'?3:0]);
    if(i===0) process.env.ANATOMIA_PLUGIN_DIR=env.ANATOMIA_PLUGIN_DIR;
    else delete process.env.ANATOMIA_PLUGIN_DIR;
    if(i>=2) rmSync(join(repo,locations[i-1]),{recursive:true});
    const options=mode==='explicit'?{pluginDir:join(repo,locations[0])}:{};
    const ctx=await analyze(repo,{quiet:true,scope:{paths},builtins:'none',...options});
    const domains=ctx.domains.map(d=>[d.domain,d.implementors.slice().sort()]).sort();
    assert.deepEqual(domains.map(([d])=>d),[name,'deterministic-cache'].sort());
    assert.deepEqual(domains.map(([,ids])=>ids.length),[2,2]);
    assert.equal(new Set(domains.flatMap(([,ids])=>ids)).size,3);
    assert.equal(ctx.functions.length,4);
    rows.push(JSON.stringify(domains));
    const server=new AnatomiaServer(ctx,providers);
    const c=client();
    const [a,b]=InMemoryTransport.createLinkedPair();
    try {
      await server.server.connect(b);
      await c.connect(a);
      const results=[];
      for(const diff of inputs){
        const reply=await call(c,diff);
        assert(!reply.isError);
        results.push(reply);
        rows.push(JSON.stringify(reply));
      }
      if(process.argv[2]!=='--print'){
        const native=client(), original=files();
        calls=0;
        try {
          const args=['--fixture','verify-config',...(mode==='explicit'?['--plugin-dir','plugins']:[]),...paths.slice().reverse()];
          await native.connect(new StdioClientTransport({command:process.argv[2],args,cwd:root,env}));
          for(const [j,diff] of inputs.entries()){
            const reply=await call(native,diff);
            if(j<3) assert.deepEqual(reply,results[j]);
            else assert.deepEqual(reply,{isError:true,content:[{type:'text',text:'Cached verification unavailable'}]});
            assert.deepEqual(await call(c,diff),results[j]);
          }
        } finally {await native.close();}
        assert.deepEqual(files(),original);
        assert.equal(calls,0);
      }
    } finally {await c.close();await server.server.close();}
  }
  const snapshot=[...configs,...rows,...files(),JSON.stringify(JSON.parse(reference))].join('\n')+'\n';
  if(process.argv[2]==='--print') process.stdout.write(snapshot);
  else {
    assert.equal(snapshot,readFileSync(new URL('membership.golden',import.meta.url),'utf8'));
    console.log('5 precedence levels, 15 exact MCP responses, 20 deliberate rejections, warm calls 0');
  }
} finally {rmSync(root,{recursive:true,force:true});}
