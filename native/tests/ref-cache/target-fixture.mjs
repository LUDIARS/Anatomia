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
const repo=join(root,'repo'),store=join(root,'cache'),pluginDir=join(root,'ontology');
const before='int echo(int x){return x;}';
const after='int echo(int x){return 7;}';
const paths=['src/left.cpp','src/right.cpp'];
const patch=(path,old=before,post=after)=>[
  'diff --git a/'+path+' b/'+path,'--- a/'+path,'+++ b/'+path,
  '@@ -1 +1 @@','-'+old,'+'+post,''].join('\n');
const examples={
  left:patch(paths[0]),right:patch(paths[1]),unchanged:patch(paths[0],before,before),
  outside:patch('src/other.cpp'),missing:patch('src/missing.cpp'),ambiguous:after,
  stale:patch(paths[0],after,before),empty:''
};
const client=()=>new Client({name:'target-test',version:'1'});
const call=(c,diff)=>c.callTool({name:'anatomia.verify',arguments:{diff}});
try {
  delete process.env.ANATOMIA_CACHE_REDIS;
  delete process.env.ANATOMIA_CACHE_LOG;
  process.env.ANATOMIA_CACHE_DIR=store;
  mkdirSync(join(repo,'src'),{recursive:true});
  mkdirSync(pluginDir);
  for(const path of [...paths,'src/other.cpp']) writeFileSync(join(repo,path),before+'\n');
  for(const name of ['left','right','other']){
    writeFileSync(join(pluginDir,name+'.json'),JSON.stringify({name,description:'test '+name,
      presetRules:[],templateRules:[],membership:[{pathPattern:'(^|/)src/'+name+'[.]cpp$'}]}));
  }
  const ctx=await analyze(repo,{quiet:true,scope:{paths},pluginDir,builtins:'none'});
  const domains=ctx.domains.map(d=>[d.domain,d.implementors]).sort();
  assert.deepEqual(domains,[['left',['cfd2f2fd331aab15']],['other',[]],['right',['56e23543f6d4256f']]]);
  assert.deepEqual(ctx.functions.map(f=>f.name),['echo','echo']);
  assert.deepEqual([CARD_PROMPT_VERSION,EMBED_CACHE_VERSION],['2','1']);
  let calls=0;
  const providers={
    llm:async prompt=>{++calls;return JSON.stringify({summary:prompt.split('\n')[0],rules:[],specRefs:[],complexity:'low'});},
    embed:async texts=>{++calls;return texts.map(t=>t==='Domain: left'?[0,1]:[1,0]);},
    llmModelId:'stub',embedModelId:'embed',describe:()=> 'stub'
  };
  const server=new AnatomiaServer(ctx,providers);
  const c=client();
  const [a,b]=InMemoryTransport.createLinkedPair();
  try {
    await server.server.connect(b);
    await c.connect(a);
    const results=[];
    for(const [name,diff] of Object.entries(examples)){
      const reply=await call(c,diff);
      assert(!reply.isError);
      results.push([name,reply]);
    }
    const files=()=>readdirSync(store).sort().map(k=>k+' '+readFileSync(join(store,k),'utf8'));
    const records=files();
    const snapshot=[JSON.stringify(domains),...records,...results.map(([n,r])=>n+' '+JSON.stringify(r))].join('\n')+'\n';
    assert.equal(records.length,6);
    if(process.argv[2]==='--print') process.stdout.write(snapshot);
    else {
      assert.equal(snapshot,readFileSync(new URL('target.golden',import.meta.url),'utf8'));
      calls=0;
      const native=client();
      try {
        await native.connect(new StdioClientTransport({command:process.argv[2],args:['--fixture','verify-target'],
          cwd:root,env:{PATH:'/nonexistent'}}));
        for(const [name,reply] of results){
          const diff=examples[name];
          assert.deepEqual(await call(c,diff),reply);
          const candidate=await call(native,diff);
          if(name==='left'||name==='right'){
            assert.deepEqual(candidate,reply);
            const crlf=diff.replaceAll('\n','\r\n');
            assert.deepEqual(await call(c,crlf),reply);
            assert.deepEqual(await call(native,crlf),reply);
          } else {
            assert(candidate.isError);
            assert.deepEqual(candidate.content,[{type:'text',text:'Cached verification unavailable'}]);
          }
        }
      } finally {await native.close();}
      for(const [name,reply] of results) assert.deepEqual(await call(c,examples[name]),reply);
      assert.equal(calls,0);
      assert.deepEqual(files(),records);
      console.log('2 scoped paths LF/CRLF match, 6 deliberate rejections, 8 Node rereads, warm calls 0');
    }
  } finally {await c.close();await server.server.close();}
} finally {rmSync(root,{recursive:true,force:true});}
