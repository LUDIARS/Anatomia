// Emit real SDK replies. Only the disposable absolute project root is relocated.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdirSync,mkdtempSync,readFileSync,rmSync,writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {Client} from '@modelcontextprotocol/sdk/client/index.js';
import {InMemoryTransport} from '@modelcontextprotocol/sdk/inMemory.js';
import {ProjectManager} from '../../../dist/project/manager.js';
import {AnatomiaServer} from '../../../dist/adapters/mcp.js';

const tmp=mkdtempSync(join(tmpdir(),'find-'));
const repo=join(tmp,'repo');
const data=readFileSync(new URL('../../cache/__tests__/git.golden',import.meta.url),'utf8').split('\n');
const sources={
  'a.cpp':['int base(int x) { return x + 1; }','int twin(int x) { return base(x); }',
           'int left(int x) { return twin(x) + twin(x); }'],
  'b.cpp':['int twin(int x) { return x - 2; }','int right(int x) { return twin(x); }'],
  'c.cpp':['int entry(int x) { return right(x) + left(x); }','int alone() { return 0; }',
           'int loop(int x) { return loop(x); }','int again(int x) { return base(x); }']};
try {
  process.env.HOME=tmp;
  process.env.ANATOMIA_HOME=join(tmp,'home');
  process.env.ANATOMIA_VESTIGIUM='0';
  mkdirSync(join(repo,'src/cache'),{recursive:true});
  mkdirSync(join(repo,'spec/domains'),{recursive:true});
  writeFileSync(join(repo,'spec/domains/cache.json'),data[0]);
  for(const [file,lines] of Object.entries(sources))
    writeFileSync(join(repo,'src/cache',file),lines.join('\n')+'\n');
  for(const args of [['init','-q','--object-format=sha1'],['add','--','src','spec']])
    execFileSync('/usr/bin/git',args,{cwd:repo});
  const manager=new ProjectManager(undefined,{homeDir:process.env.ANATOMIA_HOME,analyzeOptions:{quiet:true,builtins:'none'}});
  await manager.addProject({name:'sample',rootPath:repo});
  const app=new AnatomiaServer(manager);
  const peer=new Client({name:'find',version:'1'});
  const [a,b]=InMemoryTransport.createLinkedPair();
  const rows=[];
  try {
    await app.server.connect(b);
    await peer.connect(a);
    async function ask(op,args) {
      const result=await peer.callTool({name:'anatomia.'+op,arguments:args});
      assert(!result.isError);
      rows.push({op,args,result});
      return JSON.parse(result.content[0].text);
    }
    const twin=(await ask('find',{name:'twin'})).hits;
    const entry=(await ask('find',{name:'entry'})).hits[0];
    const loop=(await ask('find',{name:'loop'})).hits[0];
    for(const op of ['callers','callees']) {
      for(const symbol of ['twin','WIN','entry','alone','missing','loop','base',
                           twin[0].anchor,twin[1].anchor,entry.anchor,'ffffffffffffffff'])
        await ask(op,{symbol});
      await ask(op,{symbol:op==='callers'?'base':'entry',limit:1,project:'sample'});
    }
    for(const anchor of [entry.anchor,twin[0].anchor,loop.anchor,'ffffffffffffffff'])
      await ask('impact',{anchor});
    assert((await peer.callTool({name:'anatomia.find',arguments:{name:'count',project:'unknown'}})).isError);
  } finally {await peer.close();await app.server.close();}
  const output=[{sources},...rows].map(r=>JSON.stringify(r).replaceAll(repo,'<ROOT>')).join('\n')+'\n';
  if(process.argv[2]==='--print') process.stdout.write(output);
  else assert.equal(output,readFileSync(new URL('graph.golden',import.meta.url),'utf8'));
} finally {rmSync(tmp,{recursive:true,force:true});}
