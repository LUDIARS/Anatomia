import assert from 'node:assert/strict';
import {readFileSync,readdirSync} from 'node:fs';
import {matchesFilter} from '../../../dist/domains/predicate.js';

const root=new URL('../../../spec/domains/',import.meta.url);
const defs=readdirSync(root).filter(f=>f.endsWith('.domain.json')).sort()
  .map(f=>JSON.parse(readFileSync(new URL(f,root),'utf8')));
const filters=defs.flatMap(d=>d.membership);
assert.equal(defs.length,10);
assert.equal(filters.length,92);
assert.equal(defs.find(d=>d.name==='supply-verify').membership.length,17);
const paths=new Set([
  'scripts/measure-result-cache.mjs','scripts/qs-lock/verify.ts','vitest.setup.ts','vitest.config.ts',
  'vitestXconfig.ts','vitest.setup.tsx','scripts/qs-lock/verifyXts','scripts/qs-lock/verify.ts.bak',
  'docs/manual/a.cpp','eval/lib/__tests__/test.js','eval/main.mjs','eval/lib/a.mjs','eval/.mjs',
  'eval/mainXmjs','eval/main.MJS','eval/sub/main.mjs','eval/lib/sub/a.mjs','eval/.hidden.mjs',
  'bin/a.mjs','bin/aXmjs','bin/a/mjs','bin/amjs','bin/.mjs','bin/a/b.mjs',
  'scripts/retune.mjs','scripts/measure.mjs','scripts/self-analyze.mjs','scripts/self-analyze/mjs',
  'scripts/measureXmjs','scripts/measure-mjs','scripts/measure/mjs','scripts/measuremjs',
  'scripts/measureXXmjs','scripts/extra.mjs','scripts/measure.MJS','scripts/retune/mjs',
  'src/map/__tests__/fixtures/a/b/c.cpp','src/map/__tests__/fixtures/f.cpp'
]);
for(const {pathPattern:p} of filters){
  if(p.startsWith('(^|/)') && p.endsWith('/[^/]+$')) paths.add(p.slice(5,-7)+'/work.cpp');
}
for(const path of [...paths]){
  paths.add('vendor/'+path);
  paths.add('x'+path);
  paths.add(path+'/nested.cpp');
}
const covered=new Set();
const rows=[...paths].sort().map(path=>{
  const node={name:'echo',sourceRange:{filePath:'/synthetic/'+path}};
  const bits=filters.map((filter,i)=>{
    const hit=matchesFilter(node,filter,{repoRoot:'/synthetic'});
    if(hit) covered.add(i);
    return hit?'1':'0';
  }).join('');
  return path+' '+bits;
});
assert.equal(covered.size,filters.length);
const snapshot=[...defs.map(d=>JSON.stringify(d)),...rows].join('\n')+'\n';
if(process.argv[2]==='--print') process.stdout.write(snapshot);
else {
  assert.equal(snapshot,readFileSync(new URL('domains.golden',import.meta.url),'utf8'));
  console.log(defs.length,'domains',covered.size,'filters',rows.length,'paths');
}
