import assert from 'node:assert/strict';
import {spawn} from 'node:child_process';
import {once} from 'node:events';
import {createInterface} from 'node:readline';
import {withSceneFixture} from './scene-fixture.mjs';
import {syncCanonicalScenes} from '../../../dist/knowledge/scene/sync.js';
import {computeSceneSourceRevision} from '../../../dist/knowledge/scene/project-reader.js';

const graphFor = routes => withSceneFixture(routes,async ({graph})=>graph);
const clear = await graphFor([]);
const replace = await graphFor(['/one','/three']);
await withSceneFixture(['/one','/two'],async ({project,paths,graph,result,inspect})=>{
  let head = result.knowledgeHead;
  const child = spawn(process.argv[2],['--writer'],{
    cwd:project.knowledgeWriteRoot,stdio:['pipe','pipe','inherit'],env:{PATH:'/nonexistent'},
  });
  const closed = once(child,'close');
  let calls = 0;
  let success = false;
  try {
    for await (const line of createInterface({input:child.stdout})) {
      if(line==='rejected conflict and verified retry') {
        success = true;
        continue;
      }
      assert.equal(line,'observe');
      if(++calls===2) {
        // All files have been captured. Restore the original graph at a new head.
        for(const next of [clear,replace,graph]) {
          const commit = await syncCanonicalScenes({...paths,graph:next,expectedHead:head,
            readCurrentSourceRevision:()=>computeSceneSourceRevision(project)});
          assert.equal(commit.projectionsStale,false);
          head = commit.knowledgeHead;
        }
        assert.notEqual(head,result.knowledgeHead);
        assert.equal((await inspect()).stale,false);
      }
      const revision = await computeSceneSourceRevision(project);
      assert.equal(revision,graph.sourceRevision);
      child.stdin.write(head+'\n'+revision+'\n');
    }
    assert.deepEqual(await closed,[0,null]);
    assert(success && calls===4);
    console.log('Node writer committed 3 replacements during capture; C++ refused old bytes and verified retry');
  } finally {
    if(child.exitCode===null) child.kill();
    await closed;
  }
});
