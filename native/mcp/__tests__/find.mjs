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
const sources={'a.cpp':data.slice(1,4),'b.cpp':data.slice(4,8),'c.cpp':data.slice(8,10),
  'd.cpp':['int count(int x) { return x; }','int countMore(int x) { return x + 1; }']};
for (const letter of 'efghij') sources[letter+'.cpp']=Array.from({length:4},(_,i)=>
  'int tally'+letter+i+'() { return '+(i+1)+'; }');
const queries=[{name:'combine'},{name:'balance',project:'sample'},{name:'count'},
  {name:'COUNT',mode:'exact'},{name:'co',mode:'prefix'},{name:'OUN',mode:'substring',limit:2},
  {name:'noSuchName'},{name:'offset'},{name:'tally'},{name:'TALLY',mode:'prefix',limit:24}];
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
    for(const args of queries) {
      const result=await peer.callTool({name:'anatomia.find',arguments:args});
      assert(!result.isError);
      rows.push({args,result});
    }
    assert((await peer.callTool({name:'anatomia.find',arguments:{name:'count',project:'unknown'}})).isError);
  } finally {await peer.close();await app.server.close();}
  const cli=JSON.parse(execFileSync(process.execPath,
    ['bin/anatomia.mjs','find','count','--repo',repo,'--json'],{encoding:'utf8'}));
  assert.deepEqual(cli,JSON.parse(rows[2].result.content[0].text));
  const output=[{sources},...rows].map(r=>JSON.stringify(r).replaceAll(repo,'<ROOT>')).join('\n')+'\n';
  if(process.argv[2]==='--print') process.stdout.write(output);
  else assert.equal(output,readFileSync(new URL('find.golden',import.meta.url),'utf8'));
} finally {rmSync(tmp,{recursive:true,force:true});}
