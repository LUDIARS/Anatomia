import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {cp,mkdir,mkdtemp,readFile,writeFile} from 'node:fs/promises';
import {join} from 'node:path';
import {tmpdir} from 'node:os';
import {fileURLToPath} from 'node:url';
import {withSceneFixture} from './scene-fixture.mjs';

const home=await mkdtemp(join(tmpdir(),'plan-cli-'));
const cli=fileURLToPath(new URL('../../../bin/anatomia.mjs',import.meta.url));
const rows=[];
await withSceneFixture(['/one','/two'],async ({project,paths,result,log,read,original})=>{
  const registry=JSON.stringify({version:1,selected:'demo',projects:[{...project,name:'demo',
    languages:['typescript'],addedAt:'2026-01-02T03:04:05.000Z'}]});
  await writeFile(join(home,'projects.json'),registry);
  const run=(exe,args)=>{
    const r=spawnSync(exe,args,{cwd:project.rootPath,encoding:'utf8',timeout:15000,
      env:{HOME:home,ANATOMIA_HOME:home,TMPDIR:home,PATH:'/nonexistent',ANATOMIA_VESTIGIUM:'0'}});
    assert.equal(r.error,undefined);
    return {status:r.status,stdout:r.stdout,stderr:r.stderr};
  };
  const dir=join(paths.writeRoot,'data','ontology');
  await mkdir(dir);
  const files=new Map();
  for(const [name,description] of [['pricing','Prices: [retail, wholesale]'],['billing','Customer invoices']]) {
    const file=join(dir,files.size?'b.json':'a.json');
    files.set(file,JSON.stringify({name,description,presetRules:[],templateRules:[]}));
    await writeFile(file,files.get(file));
    if(process.argv[2]==='--export')
      await cp(project.rootPath,join(process.argv[3],String(files.size)),{recursive:true});
    for(const flags of [[],['--project','demo','--json'],['-j','-p','demo']]) {
      const args=['knowledge','migration-plan',...flags];
      const expected=run(process.execPath,[cli,...args]);
      assert.equal(expected.status,0,expected.stderr);
      assert.equal(expected.stderr,'');
      const plan=JSON.parse(expected.stdout);
      assert.equal(plan.expectedHead,result.knowledgeHead);
      assert.equal(plan.canApply,true);
      assert.deepEqual(plan.transactionDraft.operations.map(op=>op.record.data.name),
        files.size===1?['pricing']:['billing','pricing']);
      if(!process.argv[2].startsWith('--'))
        assert.deepEqual(run(process.argv[2],['--plan','--',...args]),expected);
      rows.push({count:files.size,args,expected});
    }
    for(const [f,bytes] of files) assert.equal(await readFile(f,'utf8'),bytes);
    assert.equal(await readFile(paths.knowledgeLogPath,'utf8'),log);
    assert.deepEqual(await read(),original);
    assert.equal(await readFile(join(home,'projects.json'),'utf8'),registry);
    assert.deepEqual(run(process.execPath,[cli,...rows.at(-1).args]),rows.at(-1).expected);
  }
});
const golden=rows.map(x=>JSON.stringify(x)).join('\n')+'\n';
if(process.argv[2]==='--print') process.stdout.write(golden);
else {
  assert.equal(golden,await readFile(new URL('plan-cli.golden',import.meta.url),'utf8'));
  console.log('plan CLI',process.argv[2]==='--export'?'Node export':'Node/native parity',rows.length,'calls; registry, definitions, log and projections matched');
}
