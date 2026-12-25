// Run from the repo root with a new, private working directory.
import {createJsonlTranscript,readEvents} from '../../../dist/cache/transcript.js';
import {spawnSync} from 'node:child_process';
import {mkdirSync,readFileSync,writeFileSync} from 'node:fs';
import {resolve,join} from 'node:path';
import assert from 'node:assert/strict';
const cwd=resolve(process.argv[2]);
mkdirSync(cwd,{mode:0o700});
const env={HOME:cwd,TMPDIR:cwd,ANATOMIA_HOME:cwd,ANATOMIA_VESTIGIUM:'0',ANATOMIA_LLM_BACKEND:'stub'};
const get=(ns,hit,session='s-b')=>({kind:'get',ts:1730000000000,session,ns,hit,key:'a'.repeat(ns==='analysis'?32:64)});
const llm=(inputTokens,outputTokens)=>({kind:'llm',ts:1730000000010,session:'s-a',model:'stub',
  usage:{inputTokens,outputTokens,cacheReadTokens:5,cacheCreationTokens:3}});
const cases={
  empty:[], structural:[get('analysis',true),get('perfile',false),get('graph',true)],
  mixed:[get('card',true),get('embedding',false,'s-a'),get('analysis',true),get('phase',true,'s-a'),
         get('embedding',true),get('card',false),llm(101,14),llm(201,15)],
  onlyusage:[llm(0,0)], small:[get('card',true),llm(1,0)],
  rounding:[...Array.from({length:32},(_,i)=>get('card',i===0,'s-a')) ,llm(12500,0)]
};
// JS slicing can split a surrogate pair. Keep the resulting unit distinct
// from U+FFFD, a NUL followed by hex digits and the literal escape.
const split="朝🌱".slice(0,2);
const nul="朝\0d83c";
const labels=[split,"朝\ufffd",nul,"朝\\ud83c","朝🌱","朝"+"🌱".slice(1)];
cases.unused=cases.mixed.map(e=>e.kind==='get'?{...e,key:split}:{...e,model:split});
cases.measured=[get('card',true,split),get('phase',false,split),{...llm(125,21),session:split}];
cases.sessions=[...labels.map((s,i)=>get(i%2?'analysis':'card',i%2===0,s)),
                {...get('phase',false,nul),model:split}];
cases.namespaces=[...labels.map((ns,i)=>get(ns,i%2===0)),{...get(nul,false),key:split},get('card',true)];
const rows=[];
const printing=process.argv[3]==='--print';
const inputs=printing ? {} : JSON.parse(readFileSync(new URL('stats.inputs',import.meta.url),'utf8'));
if (!printing) assert.deepEqual(Object.keys(inputs).sort(),Object.keys(cases).sort());
for (const [key,events] of Object.entries(cases)) {
  const path=join(cwd,key+'.jsonl');
  const sink=createJsonlTranscript(path);
  if (!events.length) writeFileSync(path,'',{flag:'wx'});
  for(const event of events) sink.record(event);
  await sink.flush();
  assert.deepEqual(await readEvents(path),events);
  const bytes=readFileSync(path,'utf8');
  if (printing) inputs[key]=bytes;
  else assert.equal(bytes,inputs[key]);
  assert.equal(bytes,events.map(e=>JSON.stringify(e)+'\n').join(''));
  for(const json of [false,true]) {
    const args=['cache-stats','--log',key+'.jsonl',...(json?['--json']:[])];
    const r=spawnSync(process.execPath,[resolve('bin/anatomia.mjs'),...args],{cwd,env});
    assert.equal(r.status,0,r.stderr.toString());
    assert.equal(r.stderr.length,0);
    const stdout=r.stdout.toString('utf8');
    assert.deepEqual(Buffer.from(stdout),r.stdout);
    assert.equal(readFileSync(path,'utf8'),bytes);
    rows.push({key,json,stdout});
  }
}
const outputs=key=>rows.filter(r=>r.key===key).map(r=>r.stdout);
assert.deepEqual(outputs('unused'),outputs('mixed'));
const report=key=>JSON.parse(outputs(key)[1]);
assert.equal(report('measured').cost.basis,'measured');
assert.equal(report('measured').bySession[split].gets,2);
for (const [groups,names] of [[report('sessions').bySession,labels],
                              [report('namespaces').byNamespace,[...labels,'card']]]) {
  assert.deepEqual(Object.keys(groups).sort(),[...names].sort());
  assert.deepEqual(groups[nul],{gets:2,hits:1,misses:1,hitRate:0.5});
}
const result=rows.map(r=>JSON.stringify(r)).join('\n')+'\n';
if(printing) {
  if (process.argv[4]) writeFileSync(process.argv[4],JSON.stringify(inputs,Object.keys(inputs).sort())+'\n');
  process.stdout.write(result);
}
else assert.equal(result,readFileSync(new URL('stats.golden',import.meta.url),'utf8'));
