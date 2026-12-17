import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {createHash} from 'node:crypto';
import {cpSync,mkdirSync,mkdtempSync,readFileSync,writeFileSync,rmSync} from 'node:fs';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {InMemoryTransport} from '@modelcontextprotocol/sdk/inMemory.js';
import {StdioClientTransport} from '@modelcontextprotocol/sdk/client/stdio.js';
import {ProjectRegistry} from '../../../dist/project/registry.js';
import {saveRegistry,loadRegistry} from '../../../dist/project/store.js';
import {ProjectManager} from '../../../dist/project/manager.js';
import {AnatomiaServer} from '../../../dist/adapters/mcp.js';

const text=url=>readFileSync(new URL(url,import.meta.url),'utf8');
const data=text('../../cache/__tests__/git.golden').trimEnd().split('\n');
const bodies=[data.slice(1,4),data.slice(4,8),data.slice(8,10)];
const tool='anatomia.projects.analyze';
const diff=JSON.parse(data[10]);
const client=()=>new Client({name:'analysis',version:'1'});
const call=(c,args)=>c.callTool({name:tool,arguments:args});
const verify=c=>c.callTool({name:'anatomia.verify',arguments:{diff}});
const root=mkdtempSync(join(tmpdir(),'project-analysis-'));
const repo=join(root,'repo');
const cache=join(root,'cache');
const gitAt=(cwd,...args)=>execFileSync('git',args,{cwd,encoding:'utf8',
  env:{PATH:process.env.PATH,HOME:root,GIT_CONFIG_NOSYSTEM:'1',GIT_CONFIG_GLOBAL:'/dev/null'}});
const git=(...args)=>gitAt(repo,...args);
const indexHash=()=>createHash('sha256').update(readFileSync(join(repo,'.git/index'))).digest('hex');
try {
  for(const key of Object.keys(process.env)) if(key.startsWith('ANATOMIA_')) delete process.env[key];
  process.env.HOME=root;
  mkdirSync(join(repo,'src/cache'),{recursive:true});
  mkdirSync(join(repo,'spec/domains'),{recursive:true});
  mkdirSync(cache);
  writeFileSync(join(repo,'spec/domains/cache.json'),data[0]);
  for(const r of data.slice(49)) writeFileSync(join(cache,r.slice(0,69)),r.slice(70));
  git('init','-q','--object-format=sha1');
  const rows=[];
  for(const [n,verifyFirst] of [[1,false],[2,false],[3,false],[3,true]]){
    writeFileSync(join(repo,'src/cache','abc'[n-1]+'.cpp'),bodies[n-1].join('\n')+'\n');
    git('add','--','src','spec');
    // ProjectManager writes .anatomia artifacts. Give it a separate copy
    // of the exact same Git tree and leave the pinned inventory untouched.
    const legacy=mkdtempSync(join(root,'legacy-'));
    for(const name of ['src','spec']) cpSync(join(repo,name),join(legacy,name),{recursive:true});
    gitAt(legacy,'init','-q','--object-format=sha1');
    gitAt(legacy,'add','--','src','spec');
    assert.equal(gitAt(legacy,'write-tree'),git('write-tree'));
    const manager=new ProjectManager(undefined,{homeDir:join(root,'manager'),analyzeOptions:{quiet:true,builtins:'none'}});
    const project=await manager.addProject({name:'demo',rootPath:legacy});
    assert.equal(project.id,'demo');
    const server=new AnatomiaServer(manager);
    const oracle=client();
    const [a,b]=InMemoryTransport.createLinkedPair();
    const replies=[];
    try {
      await server.server.connect(b);
      await oracle.connect(a);
      assert((await oracle.listTools()).tools.some(t=>t.name===tool));
      if(verifyFirst) assert(!(await verify(oracle)).isError);
      for(const args of [{},{project:'demo'}]){
        const reply=await call(oracle,args);
        assert(!reply.isError);
        replies.push(reply);
        rows.push(JSON.stringify(reply));
      }
      assert((await call(oracle,{project:'unknown'})).isError);
      assert.deepEqual(replies.map(r=>JSON.parse(r.content[0].text).cacheHit),[verifyFirst,true]);
    } finally {await oracle.close();await server.server.close();}
    if(process.argv[2]==='--print') continue;
    const digest=indexHash();
    const pins=git('ls-files','--stage','-z').split('\0').filter(Boolean).map(line=>{
      const m=/^100644 ([a-f0-9]{40}) 0\t(.+)$/.exec(line);
      assert(m);
      return m[1]+':'+m[2];
    });
    assert.equal(digest,indexHash());
    const native=client();
    try {
      await native.connect(new StdioClientTransport({command:process.argv[2],cwd:root,
        args:['--isolated-git',digest,'stub','embed',...pins],env:{PATH:'/nonexistent'}}));
      const tools=(await native.listTools()).tools;
      assert(tools.some(t=>t.name===tool));
      assert((await call(native,{project:'unknown'})).isError);
      if(verifyFirst) assert.deepEqual(await verify(native),JSON.parse(data[19]));
      assert.deepEqual(await call(native,{}),replies[0]);
      if(n===3) assert.deepEqual(await verify(native),JSON.parse(data[19]));
      assert.deepEqual(await call(native,{project:'demo'}),replies[1]);
    } finally {await native.close();}
    if(verifyFirst){
      // Compare unmodified Node output at the actual disposable paths.
      const r=new ProjectRegistry();
      mkdirSync(join(root,'other'));
      r.add({name:'Alpha Team',rootPath:join(root,'other')});
      const current=r.add({name:'Alpha Team',rootPath:repo});
      r.select(current.id);
      const file=await saveRegistry(r,root);
      const bytes=readFileSync(file);
      const hash=createHash('sha256').update(bytes).digest('hex');
      const loaded=new ProjectManager(await loadRegistry(root),{homeDir:root});
      const old=new AnatomiaServer(loaded);
      const peer=client(),cpp=client();
      const [left,right]=InMemoryTransport.createLinkedPair();
      const list={name:'anatomia.projects.list',arguments:{}};
      try {
        await old.server.connect(right);
        await peer.connect(left);
        await cpp.connect(new StdioClientTransport({command:process.argv[2],cwd:root,
          args:['--isolated-git',digest,'stub','embed','--registry='+hash,...pins],env:{PATH:'/nonexistent'}}));
        assert((await cpp.listTools()).tools.some(t=>t.name===list.name));
        const expected=await peer.callTool(list);
        assert(!expected.isError);
        assert.deepEqual(await cpp.callTool(list),expected);
        const summary=JSON.parse((await call(cpp,{})).content[0].text);
        assert.deepEqual(summary,{project:loaded.resolveId(),files:3,functions:4,cacheHit:false});
        assert.deepEqual(await verify(cpp),JSON.parse(data[19]));
        assert.deepEqual(await cpp.callTool(list),expected);
        assert.deepEqual(readFileSync(file),bytes);
        console.log('live Node SDK list matched before/after selected analyze and verify, registry unchanged');
      } finally {await cpp.close();await peer.close();await old.server.close();}
    }
  }
  const golden=rows.join('\n')+'\n';
  if(process.argv[2]==='--print') process.stdout.write(golden);
  else {
    assert.equal(golden,text('analyze.golden'));
    console.log('8 exact projects.analyze replies, 4 unknown projects rejected, 3 verify replies');
  }
} finally {rmSync(root,{recursive:true,force:true});}
