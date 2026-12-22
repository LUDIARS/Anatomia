import assert from 'node:assert/strict';
import {mkdtempSync,mkdirSync,readFileSync,writeFileSync,readdirSync,rmSync,unlinkSync} from 'node:fs';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {InMemoryTransport} from '@modelcontextprotocol/sdk/inMemory.js';
import {StdioClientTransport} from '@modelcontextprotocol/sdk/client/stdio.js';
import {AnatomiaServer} from '../../../dist/adapters/mcp.js';
import {analyze} from '../../../dist/core.js';
import {EMBED_CACHE_VERSION} from '../../../dist/cache/embedding.js';
import {CARD_PROMPT_VERSION} from '../../../dist/domains/card.js';

const base='async function pick(x){const a=await load(x);if(a)return a;return x;}';
const diffs=['int echo(int x){return x;}','int copy(int x){return x;}','int copy(int x){return 7;}'];
const root=mkdtempSync(join(tmpdir(),'verify-hit-'));
const repo=join(root,'repo'), store=join(root,'cache');
const client=()=>new Client({name:'verify-test',version:'1'});
const call=(c,diff)=>c.callTool({name:'anatomia.verify',arguments:{diff}});
try {
  delete process.env.ANATOMIA_CACHE_REDIS;
  delete process.env.ANATOMIA_CACHE_LOG;
  process.env.ANATOMIA_CACHE_DIR=store;
  mkdirSync(repo);
  writeFileSync(join(repo,'unit.ts'),base);
  const ctx=await analyze(repo,{quiet:true,scope:{domains:false}});
  ctx.domains=[{domain:'state-machine',implementors:[ctx.functions[0].id],violations:[],conforms:true}];
  let calls=0,embeds=0;
  const providers={
    llm:async()=>{++calls;return JSON.stringify({summary:'probe',rules:['one'],specRefs:[],complexity:'low'});},
    embed:async texts=>{++embeds; return texts.map(t=>t.startsWith('copy ')?[0,1,0]:[1,0,0]);},
    llmModelId:'stub',embedModelId:'embed',describe:()=> 'stub',
  };
  const server=new AnatomiaServer(ctx,providers);
  const c=client();
  const [a,b]=InMemoryTransport.createLinkedPair();
  const results=[];
  try {
    await server.server.connect(b);
    await c.connect(a);
    for(const diff of diffs) {
      const reply=await call(c,diff);
      assert(!reply.isError);
      results.push(reply);
    }
    assert.deepEqual([calls,embeds,CARD_PROMPT_VERSION,EMBED_CACHE_VERSION],[1,2,'2','1']);
    assert.deepEqual(results.map(r=>JSON.parse(r.content[0].text).pass),[false,true,true]);
    const files=()=>readdirSync(store).sort().map(name=>[name,readFileSync(join(store,name),'utf8')]);
    const records=files();
    assert.equal(records.length,4);
    assert.equal(records[3][1],readFileSync(new URL('card.golden',import.meta.url),'utf8').split('\n')[2]);
    const snapshot=[...records.map(([name,data])=>name+' '+data),...results.map(r=>JSON.stringify(r))].join('\n')+'\n';
    if(process.argv[2]==='--print') process.stdout.write(snapshot);
    else {
      assert.equal(snapshot,readFileSync(new URL('verify.golden',import.meta.url),'utf8'));
      calls=embeds=0;
      for(const [i,diff] of diffs.entries()) assert.deepEqual(await call(c,diff),results[i]);
      assert.equal(calls+embeds,0);
      const native=client();
      try {
        await native.connect(new StdioClientTransport({command:process.argv[2],args:['--fixture','verify'],
          cwd:store,env:{PATH:'/nonexistent'}}));
        assert.deepEqual((await native.listTools()).tools.map(t=>t.name),['anatomia.verify']);
        for(const [i,diff] of diffs.entries()) assert.deepEqual(await call(native,diff),results[i]);
        assert.deepEqual(files(),records);
        for(const [file,data] of records) {
          const path=join(store,file);
          unlinkSync(path);
          const diff=file===records[0][0]?diffs[1]:diffs[0];
          for(const invalid of [null,data.slice(0,-1)]) {
            if(invalid!==null) writeFileSync(path,invalid);
            const miss=await call(native,diff);
            assert(miss.isError);
            assert.deepEqual(miss.content,[{type:'text',text:'Cached verification unavailable'}]);
            assert(!readdirSync(store).includes(file) || readFileSync(path,'utf8')===invalid);
          }
          writeFileSync(path,data);
        }
        assert((await call(native,'int missing(int x){return x;}')).isError);
        assert.deepEqual(await call(native,diffs[0]),results[0]);
      } finally { await native.close(); }
      assert.deepEqual(files(),records);
      for(const [i,diff] of diffs.entries()) assert.deepEqual(await call(c,diff),results[i]);
      assert.deepEqual([calls,embeds],[0,0]);
      console.log('Node warm -> native -> Node warm: 3 exact verdicts, 4 missing + 4 corrupt records rejected, no provider calls on warm path');
    }
  } finally { await c.close();await server.server.close(); }
} finally {rmSync(root,{recursive:true,force:true});}
