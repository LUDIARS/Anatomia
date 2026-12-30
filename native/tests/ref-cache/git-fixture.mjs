import {createHash} from 'node:crypto';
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
import {execFileSync} from 'node:child_process';
const paths=['src/cache/a.cpp','src/cache/b.cpp','src/cache/c.cpp'];
const lines=['int combine(int left, int right) {','    return left + right;','}',
  'double balance(double total) {','    double cost = total - 18;','    return cost;','}',
  'int offset(int item) { return item + 12; }','int count() { return 42; }'];
const bodies=[lines.slice(0,3),lines.slice(3,7),lines.slice(7)];
function git(...args) {
  return execFileSync('git',args,{cwd:repo,encoding:'utf8',env:{HOME:root,PATH:process.env.PATH,
    GIT_CONFIG_NOSYSTEM:'1',GIT_CONFIG_GLOBAL:'/dev/null',LC_ALL:'C'}});
}
function patch(i,body,options=[]) {
  const path=join(repo,paths[i]);
  writeFileSync(path,body.join('\n')+'\n');
  const result=git('diff','--no-ext-diff','--no-textconv','--no-color',...options,'--',paths[i]);
  writeFileSync(path,bodies[i].join('\n')+'\n');
  return result;
}
const definition=JSON.stringify({name:'cache',description:'synthetic',presetRules:[],templateRules:[],
  membership:[{pathPattern:'(^|/)src/cache/[^/]+$'}]});
const call=(c,d)=>c.callTool({name:'anatomia.verify',arguments:{diff:d}});
const client=()=>new Client({name:'hunks',version:'1'});
let calls=0;
const providers={
  llm:async()=>{++calls;return JSON.stringify({summary:'probe',rules:[],specRefs:[],complexity:'low'});},
  embed:async texts=>{++calls;return texts.map(t=>t.includes('combine int')?[0,1]:[1,0]);},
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
  for(const [i,body] of bodies.entries())
    writeFileSync(join(repo,paths[i]),body.join('\n')+'\n');
  git('init','-q','--object-format=sha1');
  git('add','--',...paths);
  const a=patch(0,[lines[0],'    return left - right + 123;',lines[2]]);
  const b=patch(1,[lines[3],'    return total - 108;',lines[6]],['--full-index']);
  const c=patch(2,[lines[7].replace('12','104'),lines[8].replace('42','35')]);
  const local=patch(0,[lines[0],'  int sum = left + right;','  return sum - 12;',lines[2]]);
  const nested=patch(1,[lines[3],'    { double delta = total + 21; }',...lines.slice(4,7)]);
  const one=patch(2,[lines[7],lines[8].replace('42','300')]);
  const examples=[a,b,c,local,nested,one,a+b,b+a,c+a+b];
  const rejected=[a+a,a+b.replace('total - 18','total - 19'),a+b.replace('100644','100755'),
    a.replace('--- a/src/cache/a.cpp','--- /dev/null'),a.replace('+++ b/src/cache/a.cpp','+++ /dev/null'),
    a.replace('+++ b/src/cache/a.cpp','+++ b/src/cache/new.cpp'),a.replace('index ','rename from src/cache/a.cpp\nindex '),
    a.replace('left - right','left + right'),a.replace(/index [a-f0-9]+/,'index 1111111'),
    a.replace(/\.\.[a-f0-9]+/,'..1111111'),a.replace('@@ -1,3','@@ -2,3'),
    patch(0,[lines[0],'    return other(left);',lines[2]]),
    patch(0,[lines[0],'    return left + ;',lines[2]]),
    patch(0,[lines[0].replace('combine','changed'),lines[1],lines[2]]),
    patch(0,[lines[0],'    return left - right;',lines[2]],['-U0']),
    patch(0,[...bodies[0],'int extra() { return 1; }']),
    patch(0,[lines[0],'    return left * right;',lines[2]]),
    patch(0,[lines[0],"  long tmp = left + right;","  return tmp;",lines[2]]),
    patch(0,[lines[0],'  return left + right;',lines[2]]),
    a+b.replaceAll('b.cpp','outside.cpp'),a+b.slice(0,-1)];
  writeFileSync(join(repo,'spec/domains/cache.json'),definition);
  const ctx=await analyze(repo,{quiet:true,scope:{paths},builtins:'none'});
  assert.equal(ctx.domains[0].implementors.length,4);
  const server=new AnatomiaServer(ctx,providers);
  const oracle=client();
  const [left,right]=InMemoryTransport.createLinkedPair();
  try {
    await server.server.connect(right);
    await oracle.connect(left);
    const results=[];
    for(const d of examples){
      const reply=await call(oracle,d);
      assert(!reply.isError);
      results.push(reply);
    }
    const verdicts=results.map(r=>JSON.parse(r.content[0].text));
    const records=files();
    assert.deepEqual(verdicts.map(v=>v.pass),[true,false,false,true,false,false,false,false,false]);
    assert.deepEqual(verdicts.map(v=>v.anchors.length),[1,1,2,1,1,2,2,2,4]);
    assert.deepEqual(results[6],results[7]);
    assert.equal(records.length,5);
    assert.equal(rejected.length,21);
    const snapshot=[definition,...lines,...examples.map(d=>JSON.stringify(d)),...results.map(r=>JSON.stringify(r)),...rejected.map(d=>JSON.stringify(d)),...records].join('\n')+'\n';
    if(process.argv[2]==='--print') process.stdout.write(snapshot);
    else {
      assert.equal(snapshot,readFileSync(new URL('git.golden',import.meta.url),'utf8'));
      const native=client();
      calls=0;
      try {
        const isolated=process.argv[3]==='--isolated-git';
        let args=['--fixture','verify-config',...paths.slice().reverse()];
        if(isolated){
          git('add','--','spec/domains/cache.json');
          const digest=()=>createHash('sha256').update(readFileSync(join(repo,'.git/index'))).digest('hex');
          const index=digest();
          const pins=git('ls-files','--stage','-z').split('\0').filter(Boolean).map(line=>{
            const m=/^100644 ([a-f0-9]{40}) 0\t(.+)$/.exec(line);
            assert(m);
            return m[1]+':'+m[2];
          });
          assert.equal(index,digest());
          args=['--isolated-git',index,'stub','embed',...pins];
        }
        await native.connect(new StdioClientTransport({command:process.argv[2],cwd:root,args,env:{PATH:'/nonexistent'}}));
        if(isolated) assert.equal(native.getServerVersion().name,'anatomia-isolated-git');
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
      console.log(examples.length+' exact Git responses, '+rejected.length+' rejected, '+records.length+' records unchanged, warm calls 0');
    }
  } finally {await oracle.close();await server.server.close();}
} finally {rmSync(root,{recursive:true,force:true});}
