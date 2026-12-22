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
const root=mkdtempSync(join(tmpdir(),'subtree-'));
const repo=join(root,'repo'),store=join(root,'cache');
const before='int echo(int x){return x;}';
const after='int echo(int x){return 7;}';
const patch=(path,old=before,post=after)=>[
  'diff --git a/'+path+' b/'+path,'--- a/'+path,'+++ b/'+path,
  '@@ -1 +1 @@','-'+old,'+'+post,''].join('\n');
const client=()=>new Client({name:'subtree-test',version:'1'});
const call=(c,diff)=>c.callTool({name:'anatomia.verify',arguments:{diff}});
const dir='src/map/__tests__/fixtures';
const expected='(^|/)'+dir+'/(?:.*/)?[^/]+$';
const original=JSON.parse(readFileSync(new URL('../../../spec/domains/supply-verify.domain.json',import.meta.url),'utf8'));
const rule=original.membership.find(f=>f.pathPattern===expected);
assert(rule);
const limit=dir+'/'+'a'.repeat(200)+'/'+'b'.repeat(200)+'/';
const longest=limit+'c'.repeat(512-limit.length-4)+'.cpp';
const paths=[dir+'/work.cpp',dir+'/a/b/work.cpp','vendor/'+dir+'/work.cpp',longest,
  'x'+dir+'/work.cpp',dir+'-old/work.cpp',dir.toUpperCase()+'/work.cpp','src/map/work.cpp'];
const ignored=dir+'/ignored.cpp';
const source=(path,text)=>path===longest?text.replace('echo','copy'):text;
const inputs=[...paths,ignored].map(p=>patch(p,source(p,before),source(p,after)));
const definition=(name,membership)=>JSON.stringify({name,description:name,presetRules:[],templateRules:[],membership});
const config=definition('tree',[rule]);
const overlap=definition('inner',[{pathPattern:'^'+dir+'/a/b/work[.]cpp$',namePattern:'^echo$'}]);
let calls=0;
const providers={
  llm:async prompt=>{++calls;return JSON.stringify({summary:prompt.split('\n')[0],rules:[],specRefs:[],complexity:'low'});},
  embed:async texts=>{++calls;return texts.map(t=>t.startsWith('copy ')?[0,0,1]:t==='Domain: inner'?[0,1,0]:[1,0,0]);},
  llmModelId:'stub',embedModelId:'embed',describe:()=> 'stub'
};
const files=()=>readdirSync(store).sort().map(k=>k+' '+readFileSync(join(store,k),'utf8'));
try {
  for(const key of ['ANATOMIA_CACHE_REDIS','ANATOMIA_CACHE_LOG','ANATOMIA_PLUGIN_DIR','ANATOMIA_BUILTIN_DOMAINS'])
    delete process.env[key];
  process.env.ANATOMIA_CACHE_DIR=store;
  assert.deepEqual([CARD_PROMPT_VERSION,EMBED_CACHE_VERSION],['2','1']);
  for(const p of [...paths,ignored]){
    mkdirSync(join(repo,p,'..'),{recursive:true});
    writeFileSync(join(repo,p),source(p,before)+'\n');
  }
  const settings=join(repo,'spec/domains');
  mkdirSync(settings,{recursive:true});
  const file=join(settings,'tree.json');
  writeFileSync(file,config);
  writeFileSync(join(settings,'inner.json'),overlap);
  const load=()=>analyze(repo,{quiet:true,scope:{paths},builtins:'none'});
  const membership=ctx=>ctx.domains.map(d=>[d.domain,d.implementors.slice().sort()]).sort();
  const ctx=await load();
  const domains=membership(ctx);
  assert.equal(ctx.functions.length,8);
  assert.deepEqual(domains.map(([d,ids])=>[d,ids.length]),[['inner',1],['tree',4]]);
  assert(domains[1][1].includes(domains[0][1][0]));
  for(const n of [128,129]){
    writeFileSync(file,definition('tree',Array(n).fill(rule)));
    assert.deepEqual(membership(await load()),domains);
  }
  writeFileSync(file,config);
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
    }
    assert.deepEqual(results.slice(0,4).map(r=>JSON.parse(r.content[0].text).pass),[false,false,false,true]);
    const records=files();
    const snapshot=[config,overlap,...paths,JSON.stringify(domains),...results.map(r=>JSON.stringify(r)),...records].join('\n')+'\n';
    if(process.argv[2]==='--print') process.stdout.write(snapshot);
    else {
      assert.equal(snapshot,readFileSync(new URL('subtree.golden',import.meta.url),'utf8'));
      const native=client();
      calls=0;
      try {
        await native.connect(new StdioClientTransport({command:process.argv[2],cwd:root,
          args:['--fixture','verify-config',...paths.slice().reverse()],env:{PATH:'/nonexistent'}}));
        for(const [i,diff] of inputs.entries()){
          const reply=await call(native,diff);
          if(i<4) assert.deepEqual(reply,results[i]);
          else assert.deepEqual(reply,{isError:true,content:[{type:'text',text:'Cached verification unavailable'}]});
          assert.deepEqual(await call(c,diff),results[i]);
        }
        writeFileSync(file,definition('tree',Array(128).fill(rule)));
        assert.deepEqual(await call(native,inputs[1]),results[1]);
        writeFileSync(file,definition('tree',Array(129).fill(rule)));
        assert((await call(native,inputs[1])).isError);
      } finally {await native.close();}
      assert.deepEqual(files(),records);
      assert.equal(calls,0);
      console.log('4 exact MCP responses, 5 excluded, filter limits 128/129, warm calls 0');
    }
  } finally {await c.close();await server.server.close();}
} finally {rmSync(root,{recursive:true,force:true});}
