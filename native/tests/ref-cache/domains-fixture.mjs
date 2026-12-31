// Domain membership decisions made by the Node implementation.
//
// domains.data holds the ten definitions and 2,192 paths that spec/domains had when the
// entry point, structure and knowledge ports were joined. They are frozen on purpose: the
// golden exercises the matcher, so it must not change whenever a file joins a domain.
// scripts/native/ownership.mjs checks the live definitions against the live tree.
import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {matchesFilter} from '../../../dist/domains/predicate.js';

const {defs,paths}=JSON.parse(readFileSync(new URL('domains.data',import.meta.url),'utf8'));
const filters=defs.flatMap(d=>d.membership);
const covered=new Set();
const rows=paths.toSorted().map(path=>{
  const node={name:'echo',sourceRange:{filePath:'/synthetic/'+path}};
  return path+' '+filters.map((filter,i)=>{
    const hit=matchesFilter(node,filter,{repoRoot:'/synthetic'});
    if(hit) covered.add(i);
    return hit?'1':'0';
  }).join('');
});
assert.equal(covered.size,filters.length,'every rule needs a matching path');
const snapshot=[...defs.map(d=>JSON.stringify(d)),...rows].join('\n')+'\n';
if(process.argv[2]==='--print') process.stdout.write(snapshot);
else {
  assert.equal(snapshot,readFileSync(new URL('domains.golden',import.meta.url),'utf8'));
  console.log(defs.length,'domains',filters.length,'filters',paths.length,'paths');
}
