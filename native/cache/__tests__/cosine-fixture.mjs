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

const base='async function pick(x){const a=await load(x);if(a)return a;return x;}';
const cards = {
  'state-machine': {summary:'処理 "state"',rules:['second','first\nline'],specRefs:['S1'],complexity:'high'},
  'adapter': {summary:'another',rules:[],specRefs:[],complexity:'medium'}
};
const boundary = x => [x,-Math.sqrt(1-x*x),0,0];
const cases = {
  below:boundary(.8499999999999999), exact:boundary(.85), above:boundary(.8500000000000001),
  round:boundary(.855), tie:[3,1,0,0], other:[8,6,0,0], zero:[0,0,0,0],
  negative:[-1,-1,0,0], mixed:[1e-12,-2.5,3,-4]
};
const root=mkdtempSync(join(tmpdir(),'cosine-'));
const store=join(root,'cache'), repo=join(root,'repo');
const client=()=>new Client({name:'cosine',version:'1'});
const call=(c,name)=>c.callTool({name:'anatomia.verify',arguments:{diff:'int '+name+'(int x){return x;}'}});
delete process.env.ANATOMIA_CACHE_REDIS;
delete process.env.ANATOMIA_CACHE_LOG;
process.env.ANATOMIA_CACHE_DIR=store;
mkdirSync(repo);
writeFileSync(join(repo,'unit.ts'),base);
let calls=0;
const providers={
  llm:async prompt=>{++calls;return JSON.stringify(cards[prompt.split('\n')[0].slice(8)]);},
  embed:async texts=>{
    ++calls;
    return texts.map(t=>{
      if(t==='another') return [4,3,0,0];
      if(t==='処理 "state"\nsecond\nfirst\nline') return [1,0,0,0];
      const v=cases[t.split(' ')[0]];
      assert(v);
      return v;
    });
  },
  llmModelId:'stub',embedModelId:'embed',describe:()=> 'stub'
};
const c=client();
try {
  const ctx=await analyze(repo,{quiet:true,scope:{domains:false}});
  ctx.domains=Object.keys(cards).map(domain=>({domain,implementors:[ctx.functions[0].id],violations:[],conforms:true}));
  const server=new AnatomiaServer(ctx,providers);
  const [a,b]=InMemoryTransport.createLinkedPair();
  try {
    await server.server.connect(b);
    await c.connect(a);
    const results=[];
    for(const name of Object.keys(cases)){
      const response=await call(c,name);
      assert(!response.isError);
      results.push([name,response]);
    }
    assert.deepEqual(results.map(([,r])=>JSON.parse(r.content[0].text).pass),
      [true,false,false,false,false,false,true,true,true]);
    assert.deepEqual([CARD_PROMPT_VERSION,EMBED_CACHE_VERSION],['2','1']);
    const files=()=>readdirSync(store).sort().map(k=>k+' '+readFileSync(join(store,k),'utf8'));
    const records=files();
    assert.equal(records.length,13);
    const snapshot=[...records,...results.map(([n,r])=>n+' '+JSON.stringify(r))].join('\n')+'\n';
    if(process.argv[2]==='--print') process.stdout.write(snapshot);
    else {
      assert.equal(snapshot,readFileSync(new URL('cosine.golden',import.meta.url),'utf8'));
      calls=0;
      ctx.domains.reverse();
      const native=client();
      try {
        await native.connect(new StdioClientTransport({command:process.argv[2],args:['--fixture','verify-many'],
          cwd:store,env:{PATH:'/nonexistent'}}));
        for(const [name,result] of results.reverse()){
          assert.deepEqual(await call(native,name),result);
          assert.deepEqual(await call(c,name),result);
        }
      } finally {await native.close();}
      assert.equal(calls,0);
      assert.deepEqual(files(),records);
      console.log('9 Node and native MCP results matched, reversed, warm providers 0');
    }
  } finally {await c.close();await server.server.close();}
} finally {rmSync(root,{recursive:true,force:true});}
