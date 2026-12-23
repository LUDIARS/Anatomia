import {base, patches, invalid} from './delta.mjs';
import {mixedPatches, mixedInvalid} from './mixed.mjs';
const mixed=process.argv[3]==='mixed';
const delta=mixed || process.argv[3]==='delta';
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
const root=mkdtempSync(join(tmpdir(),'hunks-'));
const repo=join(root,'repo'),store=join(root,'cache');
const path='src/cache/work.cpp';
const lines=delta?base:['zebra','alpha','','bravo','','cider'].map(n=>n?'int '+n+'(int x){return x;}':'');
const header=['diff --git a/'+path+' b/'+path,'--- a/'+path,'+++ b/'+path];
const hunk=i=>['@@ -'+i+' +'+i+' @@','-'+lines[i-1],'+'+lines[i-1].replace('return x','return 7')];
const diff=(...chunks)=>[...header,...chunks.flat(),''].join('\n');
const context=['@@ -1,2 +1,2 @@',...hunk(1).slice(1),' '+lines[1]];
const examples=mixed?mixedPatches(diff):delta?patches(diff):[diff(hunk(1),hunk(4)),diff(context,hunk(4)),diff(hunk(1),hunk(4),hunk(6)),
  diff(hunk(2),hunk(6)),diff(hunk(1),hunk(4)).replaceAll('\n','\r\n'),diff(hunk(1),hunk(2),hunk(4),hunk(6))];
const definition=JSON.stringify({name:'cache',description:'synthetic',presetRules:[],templateRules:[],
  membership:[{pathPattern:'(^|/)src/cache/[^/]+$'}]});
const call=(c,d)=>c.callTool({name:'anatomia.verify',arguments:{diff:d}});
const client=()=>new Client({name:'hunks',version:'1'});
let calls=0;
const providers={
  llm:async()=>{++calls;return JSON.stringify({summary:'probe',rules:[],specRefs:[],complexity:'low'});},
  embed:async texts=>{++calls;return texts.map(t=>t.includes('alpha int')?[0,1]:[1,0]);},
  llmModelId:'stub',embedModelId:'embed',describe:()=> 'stub'
};
const files=()=>readdirSync(store).sort().map(k=>k+' '+readFileSync(join(store,k),'utf8'));
try {
  for(const key of ['ANATOMIA_CACHE_REDIS','ANATOMIA_CACHE_LOG','ANATOMIA_PLUGIN_DIR','ANATOMIA_BUILTIN_DOMAINS'])
    delete process.env[key];
  process.env.ANATOMIA_CACHE_DIR=store;
  assert.deepEqual([CARD_PROMPT_VERSION,EMBED_CACHE_VERSION],['2','1']);
  mkdirSync(join(repo,'src/cache'),{recursive:true});
  mkdirSync(join(repo,'spec/domains'),{recursive:true});
  writeFileSync(join(repo,path),lines.join('\n')+'\n');
  writeFileSync(join(repo,'spec/domains/cache.json'),definition);
  const ctx=await analyze(repo,{quiet:true,scope:{paths:[path]},builtins:'none'});
  assert.equal(ctx.domains[0].implementors.length,4);
  const server=new AnatomiaServer(ctx,providers);
  const c=client();
  const [a,b]=InMemoryTransport.createLinkedPair();
  try {
    await server.server.connect(b);
    await c.connect(a);
    const results=[];
    for(const d of examples){
      const reply=await call(c,d);
      assert(!reply.isError);
      results.push(reply);
    }
    const verdicts=results.map(r=>JSON.parse(r.content[0].text));
    if(mixed) {
      assert.deepEqual(verdicts.map(v=>v.pass),[false,false,true,true,false,true,true,true]);
      assert.deepEqual(verdicts.map(v=>v.anchors.length),[1,1,1,1,1,2,2,3]);
    } else if(delta) {
      assert.deepEqual(verdicts.map(v=>v.pass),[false,true,true,true,false,false,true,true]);
      assert.deepEqual(verdicts.map(v=>v.anchors.length),[1,1,2,2,1,1,2,4]);
    } else {
      assert.deepEqual(verdicts.map(v=>v.pass),[false,true,false,true,false,true]);
      assert.deepEqual(verdicts.map(v=>v.anchors.length),[2,3,3,2,2,4]);
      assert.deepEqual(results[0],results[4]);
    }
    const records=files();
    assert.equal(records.length,mixed?8:delta?9:7);
    const snapshot=[definition,...lines,...examples.map(d=>JSON.stringify(d)),...results.map(r=>JSON.stringify(r)),...records].join('\n')+'\n';
    if(process.argv[2]==='--print') {
      if(mixed && process.argv[4]) writeFileSync(process.argv[4],
        mixedInvalid(diff).map(d=>JSON.stringify(d)).join('\n')+'\n');
      process.stdout.write(snapshot);
    }
    else {
      assert.equal(snapshot,readFileSync(new URL(mixed?'mixed.golden':delta?'delta.golden':'hunks.golden',import.meta.url),'utf8'));
      const native=client();
      const rejected=mixed?mixedInvalid(diff):delta?invalid(diff):[diff(hunk(4),hunk(1)),diff(hunk(1),hunk(1)),examples[0]+examples[1],
          examples[0].replace('bravo','other'),examples[0].replaceAll(path,'other.cpp')];
      if(mixed) assert.equal(rejected.map(d=>JSON.stringify(d)).join("\n")+"\n",
        readFileSync(new URL("mixed.invalid",import.meta.url),"utf8"));
      calls=0;
      try {
        await native.connect(new StdioClientTransport({command:process.argv[2],cwd:root,
          args:['--fixture','verify-config',path],env:{PATH:'/nonexistent'}}));
        for(const [i,d] of examples.entries()){
          assert.deepEqual(await call(native,d),results[i]);
          assert.deepEqual(await call(c,d),results[i]);
        }
        for(const d of rejected){
          assert.deepEqual(await call(native,d),{isError:true,content:[{type:'text',text:'Cached verification unavailable'}]});
        }
        assert.deepEqual(await call(native,examples[0]),results[0]);
      } finally {await native.close();}
      assert.deepEqual(files(),records);
      assert.equal(calls,0);
      console.log(examples.length+' exact same-file responses, '+rejected.length+' rejected, '+records.length+' records unchanged, warm calls 0');
    }
  } finally {await c.close();await server.server.close();}
} finally {rmSync(root,{recursive:true,force:true});}
