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
const root=mkdtempSync(join(tmpdir(),'domain-set-'));
const repo=join(root,'repo'),store=join(root,'cache');
const before='int echo(int x){return x;}';
const after='int echo(int x){return 7;}';
const patch=(path,old=before,post=after)=>[
  'diff --git a/'+path+' b/'+path,'--- a/'+path,'+++ b/'+path,
  '@@ -1 +1 @@','-'+old,'+'+post,''].join('\n');
const client=()=>new Client({name:'domain-set-test',version:'1'});
const call=(c,diff)=>c.callTool({name:'anatomia.verify',arguments:{diff}});
const definitions=new URL('../../../spec/domains/',import.meta.url);
const paths=['src/code-checks','docs/manual','src/cache','src/domains/program','src/dynamic','src/integral',
  'src/fs','src/spec','src/dag','eval/lib/__tests__','src/map/__tests__/fixtures/sub','vendor/docs/manual',
  'eval/lib/__tests__/sub'].map(dir=>dir+'/work.cpp');
const inputs=paths.map(p=>patch(p));
let calls=0;
const providers={
  llm:async prompt=>{++calls;return JSON.stringify({summary:prompt.split('\n')[0],rules:[],specRefs:[],complexity:'low'});},
  embed:async texts=>{++calls;return texts.map(t=>t.startsWith('Domain: ')&&t!=='Domain: supply-verify'?[0,1]:[1,0]);},
  llmModelId:'stub',embedModelId:'embed',describe:()=> 'stub'
};
const files=()=>readdirSync(store).sort().map(k=>k+' '+readFileSync(join(store,k),'utf8'));
try {
  for(const key of ['ANATOMIA_CACHE_REDIS','ANATOMIA_CACHE_LOG','ANATOMIA_PLUGIN_DIR','ANATOMIA_BUILTIN_DOMAINS'])
    delete process.env[key];
  process.env.ANATOMIA_CACHE_DIR=store;
  assert.deepEqual([CARD_PROMPT_VERSION,EMBED_CACHE_VERSION],['2','1']);
  for(const p of paths){
    mkdirSync(join(repo,p,'..'),{recursive:true});
    writeFileSync(join(repo,p),before+'\n');
  }
  const settings=join(repo,'spec/domains');
  mkdirSync(settings,{recursive:true});
  for(const file of readdirSync(definitions).filter(n=>n.endsWith('.domain.json')))
    writeFileSync(join(settings,file),readFileSync(new URL(file,definitions)));
  const ctx=await analyze(repo,{quiet:true,scope:{paths},builtins:'none'});
  const domains=ctx.domains.map(d=>[d.domain,d.implementors.slice().sort()]).sort();
  assert.equal(domains.length,10);
  assert(domains.every(([name,ids])=>ids.length===(name==='supply-verify'?2:1)));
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
      assert(JSON.parse(reply.content[0].text).suggestion.includes('"supply-verify"'));
      results.push(reply);
    }
    const records=files();
    assert.equal(records.length,21);
    const snapshot=[...paths,JSON.stringify(domains),...results.map(r=>JSON.stringify(r)),...records].join('\n')+'\n';
    if(process.argv[2]==='--print') process.stdout.write(snapshot);
    else {
      assert.equal(snapshot,readFileSync(new URL('all.golden',import.meta.url),'utf8'));
      const native=client();
      calls=0;
      try {
        await native.connect(new StdioClientTransport({command:process.argv[2],cwd:root,
          args:['--fixture','verify-config',...paths.slice().reverse()],env:{PATH:'/nonexistent'}}));
        for(const [i,diff] of inputs.entries()){
          const reply=await call(native,diff);
          if(i<11) assert.deepEqual(reply,results[i]);
          else assert.deepEqual(reply,{isError:true,content:[{type:'text',text:'Cached verification unavailable'}]});
          assert.deepEqual(await call(c,diff),results[i]);
        }
      } finally {await native.close();}
      assert.deepEqual(files(),records);
      assert.equal(calls,0);
      console.log('10 original definitions, 11 exact MCP responses, 2 excluded, 21 records unchanged, warm calls 0');
    }
  } finally {await c.close();await server.server.close();}
} finally {rmSync(root,{recursive:true,force:true});}
