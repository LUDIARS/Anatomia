// Synthetic MCP traffic only. Each worker has a fresh process, isolated home
// and explicit stubs. Only the temporary file store is shared between workers.
import assert from 'node:assert/strict';
import {execFileSync,spawnSync} from 'node:child_process';
import {mkdtempSync,mkdirSync,writeFileSync,readFileSync,readdirSync,rmSync,statSync} from 'node:fs';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {InMemoryTransport} from '@modelcontextprotocol/sdk/inMemory.js';
import {AnatomiaServer} from '../../../dist/adapters/mcp.js';
import {ProjectRegistry} from '../../../dist/project/registry.js';
import {ProjectManager} from '../../../dist/project/manager.js';
import {analyze} from '../../../dist/core.js';
import {merkleHash,CARD_PROMPT_VERSION} from '../../../dist/domains/card.js';
import {versionedKey} from '../../../dist/cache/store.js';
import {createFileStore} from '../../../dist/cache/file-store.js';

const code = 'async function pick(x){const a=await load(x);if(a)return a;return x;}';
const domain = 'state-machine';
const anchor = '078c69fc303574ed';
assert.equal(CARD_PROMPT_VERSION,'2');
const key = (anchors,model,version='2') =>
  versionedKey(domain+'\0'+merkleHash(anchors),model,version);
const id = key([anchor],'stub');

async function mcp(source,providers,events,visit) {
  const server = new AnatomiaServer(source,providers,{session:'test',model:providers.llmModelId,
    transcript:{record:e=>events.push(e),flush:async()=>{}}});
  const client = new Client({name:'test',version:'1'});
  const [a,b] = InMemoryTransport.createLinkedPair();
  try {
    await server.server.connect(b);
    await client.connect(a);
    return await visit(async (name,args)=>{
      const reply = await client.callTool({name,arguments:args});
      assert(!reply.isError,JSON.stringify(reply));
      return reply.content[0].text;
    });
  } finally { await client.close(); await server.server.close(); }
}

async function worker(home,model,embedModel) {
  const repo = join(home,'repo');
  const events = [];
  let calls=0, embeds=0;
  const providers = {
    llm:async()=>{ ++calls; return JSON.stringify({summary:'probe',rules:['one'],specRefs:[],complexity:'low'}); },
    embed:async texts=>{ ++embeds; return texts.map(()=>[1,0,0]); },
    llmModelId:model,embedModelId:embedModel,describe:()=> 'stub',
  };
  const registry = new ProjectRegistry();
  registry.add({id:'demo',name:'demo',rootPath:repo,languages:['typescript']});
  const manager = new ProjectManager(registry,{homeDir:home,analyzeOptions:{quiet:true}});
  const hits = await mcp(manager,providers,events,async call=>{
    const out=[];
    for(let i=0;i<2;++i) {
      const stats = JSON.parse(await call('anatomia.projects.analyze',{project:'demo'}));
      assert.equal(stats.files,1);
      assert.equal(stats.functions,1);
      out.push(stats.cacheHit);
    }
    return out;
  });
  assert.deepEqual(hits,[false,true]);
  assert.equal(calls+embeds,0);
  assert(!events.some(e=>e.ns==='card'));
  const ctx = await analyze(repo,{quiet:true,scope:{domains:false}});
  assert.equal(ctx.functions[0].id,anchor);
  ctx.domains = [{domain,implementors:[anchor],violations:[],conforms:true}];
  await mcp(ctx,providers,events,call=>call('anatomia.verify',{diff:code}));
  const gets = events.filter(e=>e.kind==='get' && e.ns==='card');
  assert.equal(gets.length,1);
  assert.equal(gets[0].key,key([anchor],model));
  return {analysis:hits,card:gets[0].hit,calls,embeds};
}

if(process.argv[2]==='--worker') {
  process.stdout.write(JSON.stringify(await worker(...process.argv.slice(3))));
} else {
  const home = mkdtempSync(join(tmpdir(),'card-mcp-'));
  try {
    const cache = join(home,'shared');
    mkdirSync(join(home,'repo'));
    writeFileSync(join(home,'repo','unit.ts'),code);
    function verify(label,model,embedModel,hit,calls,embeds) {
      const result = JSON.parse(execFileSync(process.execPath,
        [process.argv[1],'--worker',home,model,embedModel],{encoding:'utf8',
          env:{HOME:home,TMPDIR:home,PATH:process.env.PATH,ANATOMIA_CACHE_DIR:cache}}));
      console.error(label,JSON.stringify(result));
      assert.deepEqual(result,{analysis:[false,true],card:hit,calls,embeds});
    }
    verify('cold','stub','embed',false,1,1);
    const card = readFileSync(join(cache,id+'.json'),'utf8');
    assert.equal(JSON.parse(card).cacheKey,id);
    const other = '0123456789abcdef';
    const multi = key([anchor,other,anchor],'stub');
    if(process.argv[2]==='--print') process.stdout.write([id,multi,card].join('\n')+'\n');
    else {
      assert.equal(readFileSync(new URL('card.golden',import.meta.url),'utf8'),[id,multi,card].join('\n')+'\n');
      const snapshot = () => readdirSync(cache).sort().map(file=>{
        const path = join(cache,file);
        return [file,statSync(path).mtimeMs,readFileSync(path,'utf8')];
      });
      const probe = (dir,model,status) => {
        const p = spawnSync(process.argv[2],[model,anchor],{cwd:dir,env:{PATH:'/nonexistent'},encoding:'utf8'});
        assert.equal(p.status,status,p.stderr);
        assert.equal(p.stdout,status===0?card+'\n':'');
        assert.equal(p.stderr,'');
      };
      const before = snapshot();
      probe(cache,'stub',0);
      probe(cache,'other',1);
      assert.deepEqual(snapshot(),before);
      const old = join(home,'previous');
      const previousKey = key([anchor],'stub','1');
      await createFileStore(old).set(previousKey,{...JSON.parse(card),cacheKey:previousKey});
      probe(old,'stub',1);
      await createFileStore(old).set(id,{...JSON.parse(card),cacheKey:previousKey});
      probe(old,'stub',2);
      writeFileSync(join(old,id+'.json'),card.slice(0,-1));
      probe(old,'stub',2);
      verify('warm-after-native','stub','embed',true,0,0);
      verify('changed-model','other','embed',false,1,0);
      verify('changed-embed','stub','embed2',true,0,1);
      verify('restored','stub','embed',true,0,0);
      assert.equal(readFileSync(join(cache,id+'.json'),'utf8'),card);
    }
  } finally { rmSync(home,{recursive:true,force:true}); }
}
