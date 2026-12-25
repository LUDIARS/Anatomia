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
const paths=['src/cache/a.cpp','src/cache/b.cpp','src/cache/c.cpp'];
const lines=['int alpha(int x){return x;}','int bravo(int x) {','  return x;','}',
  'int zebra(int x){return x;}','int cider(int x){return x;}'];
const chunk=(path,...body)=>['diff --git a/'+path+' b/'+path,'--- a/'+path,'+++ b/'+path,...body,''].join('\n');
const edit=i=>['-'+lines[i],'+'+lines[i].replace('return x','return 7')];
const a=chunk(paths[0],'@@ -1 +1 @@',...edit(0));
const b=chunk(paths[1],'@@ -1,3 +1,4 @@',' '+lines[1],'-'+lines[2],
  '+  int y = x + 1;','+  return x - 3;',' }');
const c=chunk(paths[2],'@@ -1 +1 @@',...edit(4),'@@ -2 +2 @@',...edit(5));
const examples=[a+b,b+a,a+c,c+a,b+c,c+b,a+b+c,(c+b+a).replaceAll('\n','\r\n')];
const rejected=[a+a,a+b+a,a+b+c+a,a+b+c.replace('cider','other'),a+b.replace('return x','return 7'),
  a+b+c.replaceAll('c.cpp','unknown.cpp'),a+b.replace('b.cpp','a.cpp'),a+b+c.replace('@@ -2','@@ -1'),
  a+b+c.slice(0,-1),a+b.replace('x - 3','call()'),a+b+c.replaceAll('c.cpp','../c.cpp')];
const definition=JSON.stringify({name:'cache',description:'synthetic',presetRules:[],templateRules:[],
  membership:[{pathPattern:'(^|/)src/cache/[^/]+$'}]});
const call=(c,d)=>c.callTool({name:'anatomia.verify',arguments:{diff:d}});
const client=()=>new Client({name:'hunks',version:'1'});
let calls=0;
const providers={
  llm:async()=>{++calls;return JSON.stringify({summary:'probe',rules:[],specRefs:[],complexity:'low'});},
  embed:async texts=>{++calls;return texts.map(t=>t.includes('alpha int')||t.includes('bravo int')?[0,1]:[1,0]);},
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
  for(const [i,body] of [[0,lines.slice(0,1)],[1,lines.slice(1,4)],[2,lines.slice(4)]])
    writeFileSync(join(repo,paths[i]),body.join('\n')+'\n');
  writeFileSync(join(repo,'spec/domains/cache.json'),definition);
  const ctx=await analyze(repo,{quiet:true,scope:{paths},builtins:'none'});
  assert.equal(ctx.domains[0].implementors.length,4);
  const server=new AnatomiaServer(ctx,providers);
  const oracle=client();
  const [left,right]=InMemoryTransport.createLinkedPair();
  try {
    await server.server.connect(right);
    await oracle.connect(left);
    // Seed each existing cache key through the original single-file entry.
    const singles=[];
    for(const d of [a,b,c]) singles.push(await call(oracle,d));
    const warm=files();
    calls=0;
    const results=[];
    for(const d of examples){
      const reply=await call(oracle,d);
      assert(!reply.isError);
      results.push(reply);
    }
    const verdicts=results.map(r=>JSON.parse(r.content[0].text));
    assert.deepEqual(singles.map(r=>JSON.parse(r.content[0].text).pass),[true,true,false]);
    // a+b and b+a only warn. Every other combination includes the block from c.
    assert.deepEqual(verdicts.map(v=>v.pass),[true,true,false,false,false,false,false,false]);
    assert(verdicts.every(v=>!v.gates[2].pass));
    assert.deepEqual(verdicts.map(v=>v.gates[1].pass),[true,true,false,false,false,false,false,false]);
    assert.deepEqual(verdicts.map(v=>v.anchors.length),[2,2,3,3,3,3,4,4]);
    for(let i=0;i<8;i+=2) assert.deepEqual(results[i],results[i+1]);
    assert.equal(warm.length,5);
    const records=files();
    assert.deepEqual(records,warm);
    assert.equal(calls,0);
    const snapshot=[definition,...lines,...examples.map(d=>JSON.stringify(d)),...results.map(r=>JSON.stringify(r)),...rejected.map(d=>JSON.stringify(d)),...records].join('\n')+'\n';
    if(process.argv[2]==='--print') process.stdout.write(snapshot);
    else {
      assert.equal(snapshot,readFileSync(new URL('multi.golden',import.meta.url),'utf8'));
      const native=client();
      calls=0;
      try {
        await native.connect(new StdioClientTransport({command:process.argv[2],cwd:root,
          args:['--fixture','verify-config',...paths.slice().reverse()],env:{PATH:'/nonexistent'}}));
        for(const [i,d] of examples.entries()){
          assert.deepEqual(await call(native,d),results[i]);
          assert.deepEqual(await call(oracle,d),results[i]);
        }
        for(const d of rejected){
          assert.deepEqual(await call(native,d),{isError:true,content:[{type:'text',text:'Cached verification unavailable'}]});
        }
        assert.deepEqual(await call(native,examples[0]),results[0]);
      } finally {await native.close();}
      assert.deepEqual(files(),records);
      assert.equal(calls,0);
      console.log(examples.length+' exact multi-file responses, '+rejected.length+' rejected, '+records.length+' records unchanged, warm calls 0');
    }
  } finally {await oracle.close();await server.server.close();}
} finally {rmSync(root,{recursive:true,force:true});}
