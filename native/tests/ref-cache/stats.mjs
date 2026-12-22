// Run from the repo root with a new, private working directory.
import {createJsonlTranscript} from '../../../dist/cache/transcript.js';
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
const rows=[];
const printing=process.argv[3]==='--print';
const inputs=printing ? {} : JSON.parse(readFileSync(new URL('stats.inputs',import.meta.url),'utf8'));
for (const [key,events] of Object.entries(cases)) {
  const path=join(cwd,key+'.jsonl');
  const sink=createJsonlTranscript(path);
  if (!events.length) writeFileSync(path,'',{flag:'wx'});
  for(const event of events) sink.record(event);
  await sink.flush();
  const bytes=readFileSync(path,'utf8');
  if (printing) inputs[key]=bytes;
  else assert.equal(bytes,inputs[key]);
  assert.equal(bytes,events.map(e=>JSON.stringify(e)+'\n').join(''));
  for(const json of [false,true]) {
    const args=['cache-stats','--log',key+'.jsonl',...(json?['--json']:[])];
    const r=spawnSync(process.execPath,[resolve('bin/anatomia.mjs'),...args],{cwd,env,encoding:'utf8'});
    assert.equal(r.status,0,r.stderr);
    rows.push({key,json,stdout:r.stdout});
  }
}
const result=rows.map(r=>JSON.stringify(r)).join('\n')+'\n';
if(printing) {
  if (process.argv[4]) writeFileSync(process.argv[4],JSON.stringify(inputs,Object.keys(inputs).sort())+'\n');
  process.stdout.write(result);
}
else assert.equal(result,readFileSync(new URL('stats.golden',import.meta.url),'utf8'));
