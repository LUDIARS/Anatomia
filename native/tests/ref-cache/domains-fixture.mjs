import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {readFileSync,readdirSync,realpathSync,statSync} from 'node:fs';
import {resolve} from 'node:path';
import {matchesFilter} from '../../../dist/domains/predicate.js';

const root=new URL('../../../spec/domains/',import.meta.url);
const defs=readdirSync(root).filter(f=>f.endsWith('.domain.json')).sort()
  .map(f=>JSON.parse(readFileSync(new URL(f,root),'utf8')));
const filters=defs.flatMap(d=>d.membership);
assert.equal(defs.length,10);
assert.equal(filters.length,190,'requires 188 rules through retune and 2 artifact registrations');
assert.equal(defs.find(d=>d.name==='supply-verify').membership.length,32);

// Identify each added column by its definition and owner. Keep the order
// from the domain files in the final matrix, even for interleaved rules.
const parserExamples=[
  ['domain-modeling','^native/src/domains/focused_testing/focused_testing\\.hpp$',
    'native/src/domains/focused_testing/focused_testing.hpp'],
  ['platform-foundation','^native/registration/04\\.md$','native/registration/04.md'],
  ['platform-foundation','^native/cmake/(deps/tree-sitter\\.cmake|grammar-pins/c_sharp\\.sha256)$',
    'native/cmake/deps/tree-sitter.cmake','native/cmake/grammar-pins/c_sharp.sha256'],
  ['static-anatomy','^native/tests/dag/(CMakeLists\\.txt|test_parser(_corpus)?\\.cpp|test_public_contract\\.cpp)$',
    'native/tests/dag/CMakeLists.txt','native/tests/dag/test_parser.cpp','native/tests/dag/test_parser_corpus.cpp',
    'native/tests/dag/test_public_contract.cpp'],
  ['static-anatomy','^native/fuzz/dag/(fuzz_parser\\.cpp|corpus/parser/[^/]+\\.seed)$',
    'native/fuzz/dag/fuzz_parser.cpp',
    ...['c_sharp','cpp_raw','empty','recovery','tsx','typescript','unicode']
      .map(name=>'native/fuzz/dag/corpus/parser/'+name+'.seed')],
];
const jsExamples=[
  ['platform-foundation','^native/src/common/js/(gzip|node_path|object|regex|text)\\.hpp$',
    ...['gzip','node_path','object','regex','text'].map(name=>'native/src/common/js/'+name+'.hpp')],
  ['platform-foundation','^native/tests/common/js/test_headers\\.cpp$','native/tests/common/js/test_headers.cpp'],
  ['platform-foundation','^native/registration/03\\.md$','native/registration/03.md'],
];
const dagExamples=[
  ['static-anatomy','^native/tests/dag/(check_self\\.mjs|dag_cases\\.hpp|test_(analysis|context|projection|reference)\\.cpp)$',
    'native/tests/dag/check_self.mjs','native/tests/dag/dag_cases.hpp',
    ...['analysis','context','projection','reference'].map(name=>'native/tests/dag/test_'+name+'.cpp')],
];
const domainContractExamples=[
  ['domain-modeling','^native/src/domains/core/[^/]+\\.hpp$',
    ...['detect','engine','error','matcher','ontology','predicate','presets','template']
      .map(name=>'native/src/domains/core/'+name+'.hpp')],
  ['domain-modeling','^native/tests/domains/core/(CMakeLists\\.txt|test_public_contract\\.cpp)$',
    'native/tests/domains/core/CMakeLists.txt','native/tests/domains/core/test_public_contract.cpp'],
  ['platform-foundation','^native/registration/06\\.md$','native/registration/06.md'],
];
const contextExamples=[
  ['platform-foundation','^native/registration/05\\.md$','native/registration/05.md'],
  ['static-anatomy','^native/src/core/analyze\\.hpp$','native/src/core/analyze.hpp'],
  ['static-anatomy',
    '^native/tests/context/(CMakeLists\\.txt|(decode|fields|load_context)\\.hpp|(domains|files|graph|load_context|spec|test_load_context)\\.cpp)$',
    'native/tests/context/CMakeLists.txt',
    ...['decode','fields','load_context'].map(name=>'native/tests/context/'+name+'.hpp'),
    ...['domains','files','graph','load_context','spec','test_load_context'].map(name=>'native/tests/context/'+name+'.cpp')],
];
function headerTests(...layers){
  return layers.flatMap(layer=>['CMakeLists.txt','test_headers.cpp'].map(file=>'native/tests/'+layer+'/'+file));
}
const structureExamples=[
  ['delivery-surface','^native/src/web/export/(CMakeLists\\.txt|[^/]+\\.hpp)$',
    'native/src/web/export/CMakeLists.txt',
    ...['entrypoint_vis','export','vis_data'].map(name=>'native/src/web/export/'+name+'.hpp')],
  ['delivery-surface','^native/tests/web/export/(CMakeLists\\.txt|test_headers\\.cpp)$',
    ...headerTests('web/export')],
  ['domain-modeling','^native/tests/(modules|screens)/(CMakeLists\\.txt|test_headers\\.cpp)$',
    ...headerTests('modules','screens')],
  ['dynamic-analysis','^native/tests/dynamic/(CMakeLists\\.txt|test_headers\\.cpp)$',...headerTests('dynamic')],
  ['integral-search','^native/tests/integral/(CMakeLists\\.txt|test_headers\\.cpp)$',...headerTests('integral')],
  ['platform-foundation','^native/registration/07\\.md$','native/registration/07.md'],
  ['static-anatomy','^native/src/frameworks/CMakeLists\\.txt$','native/src/frameworks/CMakeLists.txt'],
  ['static-anatomy','^native/tests/(entrypoints|frameworks|patterns)/(CMakeLists\\.txt|test_headers\\.cpp)$',
    ...headerTests('entrypoints','frameworks','patterns')],
];
const knowledgeExamples=[
  ['domain-modeling','^native/src/knowledge/domain_correspondence/(derive|types)\\.hpp$',
    'native/src/knowledge/domain_correspondence/derive.hpp','native/src/knowledge/domain_correspondence/types.hpp'],
  ['domain-modeling',
    '^native/tests/(domains/(authoring|program|workflow)|knowledge|scenes)/(test_headers\\.cpp|CMakeLists\\.txt)$',
    ...headerTests('domains/authoring','domains/program','domains/workflow','knowledge','scenes')],
  ['platform-foundation','^native/registration/08\\.md$','native/registration/08.md'],
];
const supplyExamples=[
  ['delivery-surface','^native/tests/branch/(test_headers\\.cpp|CMakeLists\\.txt)$',...headerTests('branch')],
  ['deterministic-cache','^native/src/providers/contracts/(anthropic_model\\.contract|runtime)\\.hpp$',
    'native/src/providers/contracts/anthropic_model.contract.hpp','native/src/providers/contracts/runtime.hpp'],
  ['deterministic-cache','^native/tests/providers/(test_headers\\.cpp|CMakeLists\\.txt)$',...headerTests('providers')],
  ['platform-foundation','^native/registration/09\\.md$','native/registration/09.md'],
  ['supply-verify','^native/src/core/(bundle|verdict)\\.hpp$','native/src/core/bundle.hpp','native/src/core/verdict.hpp'],
  ['supply-verify','^native/tests/(review|supply)/(test_headers\\.cpp|CMakeLists\\.txt)$',...headerTests('review','supply')],
];
const publicContractExamples=[
  ['code-checks',
    '^native/src/code_checks/(CMakeLists\\.txt|(cognitive_complexity|config|families|format|locals|run|syntax|types)\\.hpp)$',
    'native/src/code_checks/CMakeLists.txt',
    ...['cognitive_complexity','config','families','format','locals','run','syntax','types']
      .map(name=>'native/src/code_checks/'+name+'.hpp')],
  ['code-checks','^native/src/code_checks/rules/(comment|complexity|declaration|memory|obfuscation|placement)\\.hpp$',
    ...['comment','complexity','declaration','memory','obfuscation','placement']
      .map(name=>'native/src/code_checks/rules/'+name+'.hpp')],
  ['code-checks','^native/tests/code_checks/(CMakeLists\\.txt|test_headers\\.cpp)$',...headerTests('code_checks')],
  ['delivery-surface','^native/src/code_checks/code_check_cli\\.hpp$','native/src/code_checks/code_check_cli.hpp'],
  ['domain-modeling',
    '^native/src/(domains/core/CMakeLists\\.txt|knowledge/base/(CMakeLists\\.txt|(identity|okf_types|write_root)\\.hpp))$',
    'native/src/domains/core/CMakeLists.txt','native/src/knowledge/base/CMakeLists.txt',
    ...['identity','okf_types','write_root'].map(name=>'native/src/knowledge/base/'+name+'.hpp')],
  ['domain-modeling','^native/tests/(domains/core/test_headers\\.cpp|knowledge/base/(CMakeLists\\.txt|test_headers\\.cpp))$',
    'native/tests/domains/core/test_headers.cpp',...headerTests('knowledge/base')],
  ['spec-linkage','^native/src/spec_review/(CMakeLists\\.txt|(format|review)\\.hpp)$',
    'native/src/spec_review/CMakeLists.txt','native/src/spec_review/format.hpp','native/src/spec_review/review.hpp'],
  ['spec-linkage','^native/tests/(spec|spec_review)/(CMakeLists\\.txt|test_headers\\.cpp)$',
    ...headerTests('spec','spec_review')],
];
const jsImplementationExamples=[
  ['platform-foundation','^native/cmake/deps/(icu|js-regexp)\\.cmake$',
    'native/cmake/deps/icu.cmake','native/cmake/deps/js-regexp.cmake'],
  ['platform-foundation',
    '^native/src/common/js/(CMakeLists\\.txt|(gzip|node_path|object|regex|regex_syntax|text)\\.cpp|regex_syntax\\.hpp)$',
    'native/src/common/js/CMakeLists.txt','native/src/common/js/gzip.cpp','native/src/common/js/node_path.cpp',
    'native/src/common/js/object.cpp','native/src/common/js/regex.cpp','native/src/common/js/regex_syntax.cpp',
    'native/src/common/js/regex_syntax.hpp','native/src/common/js/text.cpp'],
  ['platform-foundation',
    '^native/tests/common/js/(CMakeLists\\.txt|golden\\.hpp|test_(gzip|node_path|object|regex|text)\\.cpp)$',
    'native/tests/common/js/CMakeLists.txt','native/tests/common/js/golden.hpp','native/tests/common/js/test_gzip.cpp',
    'native/tests/common/js/test_node_path.cpp','native/tests/common/js/test_object.cpp',
    'native/tests/common/js/test_regex.cpp','native/tests/common/js/test_text.cpp'],
  ['supply-verify','^scripts/native/dump/03-js\\.mjs$','scripts/native/dump/03-js.mjs'],
  ['supply-verify','^native/tests/golden/03/js\\.json$','native/tests/golden/03/js.json'],
];
const commonExamples=[
  ['delivery-surface','^native/tests/cli/test_cache_stats\\.cpp$','native/tests/cli/test_cache_stats.cpp'],
  ['deterministic-cache',
    '^native/tests/(cache/(CMakeLists\\.txt|test_(store|transcript|redis_store|redis_text_store)\\.cpp|reference\\.hpp)|cost/(CMakeLists\\.txt|test_(aggregate|feed)\\.cpp))$',
    'native/tests/cache/CMakeLists.txt','native/tests/cache/reference.hpp',
    ...['store','transcript','redis_store','redis_text_store'].map(name=>'native/tests/cache/test_'+name+'.cpp'),
    'native/tests/cost/CMakeLists.txt','native/tests/cost/test_aggregate.cpp','native/tests/cost/test_feed.cpp'],
  ['deterministic-cache','^native/tests/golden/01/cache\\.json$','native/tests/golden/01/cache.json'],
  ['platform-foundation','^native/src/contracts/(CMakeLists\\.txt|(checks|runtime)\\.(cpp|hpp))$',
    'native/src/contracts/CMakeLists.txt','native/src/contracts/checks.cpp','native/src/contracts/checks.hpp',
    'native/src/contracts/runtime.cpp','native/src/contracts/runtime.hpp'],
  ['platform-foundation',
    '^native/tests/(fs/(CMakeLists\\.txt|test_(git_ignore|repo_path|walk)\\.cpp|test_tree\\.hpp)|obs/(CMakeLists\\.txt|test_(contracts|request_usage|request_usage_report|vestigium)\\.cpp|support\\.hpp))$',
    'native/tests/fs/CMakeLists.txt','native/tests/fs/test_tree.hpp',
    ...['git_ignore','repo_path','walk'].map(name=>'native/tests/fs/test_'+name+'.cpp'),
    'native/tests/obs/CMakeLists.txt','native/tests/obs/support.hpp',
    ...['contracts','request_usage','request_usage_report','vestigium'].map(name=>'native/tests/obs/test_'+name+'.cpp')],
  ['platform-foundation','^native/tests/golden/01/(fs|obs)\\.json$',
    'native/tests/golden/01/fs.json','native/tests/golden/01/obs.json'],
  ['supply-verify','^scripts/native/dump/01-(cache|fs|obs)\\.mjs$',
    ...['cache','fs','obs'].map(name=>'scripts/native/dump/01-'+name+'.mjs')],
];
const coreExamples=[
  ['domain-modeling','^native/src/domains/core/[^/]+\\.cpp$',
    ...['assignment','cache','card','compile','detect','engine','matcher','ontology','predicate',
        'presets','provider','regex_source','template','warnings'].map(name=>'native/src/domains/core/'+name+'.cpp')],
  ['domain-modeling','^native/src/knowledge/base/((identity|okf_parser|write_root)\\.cpp|okf_parser\\.hpp)$',
    ...['identity.cpp','okf_parser.cpp','okf_parser.hpp','write_root.cpp'].map(name=>'native/src/knowledge/base/'+name)],
  ['domain-modeling','^native/tests/domains/core/test_(detection|match)\\.cpp$',
    'native/tests/domains/core/test_detection.cpp','native/tests/domains/core/test_match.cpp'],
  ['domain-modeling','^native/tests/knowledge/base/test_okf_parser(_corpus)?\\.cpp$',
    'native/tests/knowledge/base/test_okf_parser.cpp','native/tests/knowledge/base/test_okf_parser_corpus.cpp'],
  ['domain-modeling','^native/fuzz/knowledge/(fuzz_okf_parser\\.cpp|corpus/okf_parser/[^/]+\\.seed)$',
    'native/fuzz/knowledge/fuzz_okf_parser.cpp',
    ...['annotation','authored','domain','foreign','generated','invalid','scene','unfinished','unicode']
      .map(name=>'native/fuzz/knowledge/corpus/okf_parser/'+name+'.seed')],
  ['spec-linkage','^native/tests/spec/test_(context|evidence|link)\\.cpp$',
    ...['context','evidence','link'].map(name=>'native/tests/spec/test_'+name+'.cpp')],
  ['supply-verify','^scripts/native/dump/06-core\\.mjs$','scripts/native/dump/06-core.mjs'],
  ['supply-verify','^native/tests/golden/06/(core|okf|regex)\\.json$',
    ...['core','okf','regex'].map(name=>'native/tests/golden/06/'+name+'.json')],
];
const graphExamples=[
  ['static-anatomy','^native/tests/graph/(CMakeLists\\.txt|support\\.hpp|test_(build|query|cache)\\.cpp)$',
    'native/tests/graph/CMakeLists.txt','native/tests/graph/support.hpp',
    ...['build','query','cache'].map(name=>'native/tests/graph/test_'+name+'.cpp')],
  ['supply-verify','^scripts/native/dump/05-graph\\.mjs$','scripts/native/dump/05-graph.mjs'],
  ['supply-verify','^native/tests/golden/05/graph\\.json$','native/tests/golden/05/graph.json'],
];
function selectColumns(groups){
  const selected=new Map();
  for(const [owner,pathPattern,...files] of groups){
    const found=defs.find(d=>d.name===owner).membership.filter(f=>f.pathPattern===pathPattern);
    assert.deepEqual(found,[{pathPattern}],owner);
    assert.ok(files.length);
    selected.set(found[0],files);
  }
  return selected;
}
const parser=selectColumns(parserExamples);
const js=selectColumns(jsExamples);
const dag=selectColumns(dagExamples);
const domainContract=selectColumns(domainContractExamples);
const context=selectColumns(contextExamples);
const structure=selectColumns(structureExamples);
const knowledge=selectColumns(knowledgeExamples);
const supply=selectColumns(supplyExamples);
const publicContract=selectColumns(publicContractExamples);
const jsImplementation=selectColumns(jsImplementationExamples);
const common=selectColumns(commonExamples);
const core=selectColumns(coreExamples);
const graph=selectColumns(graphExamples);
const stability=selectColumns([
  ['spec-linkage','^native/tests/spec/test_stability\\.cpp$','native/tests/spec/test_stability.cpp'],
]);
const analysis=selectColumns([
  ['delivery-surface','^native/tests/project/(CMakeLists\\.txt|check_interop\\.mjs|test_store\\.cpp)$',
    'native/tests/project/CMakeLists.txt','native/tests/project/check_interop.mjs','native/tests/project/test_store.cpp'],
  ['static-anatomy','^native/src/core/(CMakeLists\\.txt|(analysis_phases|records)\\.hpp|(analyze|detection|linking|records|sources)\\.cpp)$',
    'native/src/core/CMakeLists.txt','native/src/core/analysis_phases.hpp','native/src/core/records.hpp',
    ...['analyze','detection','linking','records','sources'].map(name=>'native/src/core/'+name+'.cpp')],
  ['static-anatomy','^native/tests/core/(CMakeLists\\.txt|check_self\\.mjs|serialize\\.(cpp|hpp)|test_analyze\\.cpp)$',
    'native/tests/core/CMakeLists.txt','native/tests/core/check_self.mjs','native/tests/core/serialize.cpp',
    'native/tests/core/serialize.hpp','native/tests/core/test_analyze.cpp'],
]);
const web=selectColumns([
  ['delivery-surface','^native/src/web/((auth|idle|request_usage|routes|server|source_view_request)[.](cpp|hpp)|route_table[.]inc|CMakeLists[.]txt)$',
    'native/src/web/CMakeLists.txt','native/src/web/route_table.inc',
    ...['auth','idle','request_usage','routes','server','source_view_request']
      .flatMap(name=>['cpp','hpp'].map(ext=>'native/src/web/'+name+'.'+ext))],
  ['delivery-surface','^native/tests/web/(test_(auth|idle|request_usage|routes|server)[.]cpp|CMakeLists[.]txt)$',
    'native/tests/web/CMakeLists.txt',
    ...['auth','idle','request_usage','routes','server'].map(name=>'native/tests/web/test_'+name+'.cpp')],
  ['delivery-surface','^native/tests/golden/10/server[.]json$','native/tests/golden/10/server.json'],
  ['platform-foundation','^native/registration/10[.]md$','native/registration/10.md'],
  ['supply-verify','^scripts/native/dump/10-server[.]mjs$','scripts/native/dump/10-server.mjs'],
]);
const knowledgeLog=selectColumns([
  ['domain-modeling','^native/tests/knowledge/(cases\\.hpp|interop\\.mjs|test_(artifact_writer|canonical_json|code_symbol|interop|log)\\.cpp)$',
    'native/tests/knowledge/cases.hpp','native/tests/knowledge/interop.mjs',
    ...['artifact_writer','canonical_json','code_symbol','interop','log'].map(name=>'native/tests/knowledge/test_'+name+'.cpp')],
  ['domain-modeling','^native/tests/golden/08/(knowledge\\.json|transactions\\.jsonl)$',
    'native/tests/golden/08/knowledge.json','native/tests/golden/08/transactions.jsonl'],
  ['supply-verify','^scripts/native/dump/08-log\\.mjs$','scripts/native/dump/08-log.mjs'],
]);
const commands=selectColumns([
  ['code-checks',
    '^native/src/code_checks/((cognitive_complexity|config|families|format|locals|run|syntax)\\.cpp|(evidence|matching|query|report)\\.hpp)$',
    ...['cognitive_complexity','config','families','format','locals','run','syntax']
      .map(name=>'native/src/code_checks/'+name+'.cpp'),
    ...['evidence','matching','query','report'].map(name=>'native/src/code_checks/'+name+'.hpp')],
  ['code-checks','^native/src/code_checks/rules/(comment|complexity|declaration|memory|obfuscation|placement)\\.cpp$',
    ...['comment','complexity','declaration','memory','obfuscation','placement']
      .map(name=>'native/src/code_checks/rules/'+name+'.cpp')],
  ['code-checks','^native/tests/code_checks/test_rules\\.cpp$','native/tests/code_checks/test_rules.cpp'],
  ['delivery-surface','^native/src/code_checks/code_check_cli\\.cpp$','native/src/code_checks/code_check_cli.cpp'],
  ['spec-linkage','^native/src/spec_review/((format|review)\\.cpp|report\\.hpp)$',
    'native/src/spec_review/format.cpp','native/src/spec_review/review.cpp','native/src/spec_review/report.hpp'],
  ['spec-linkage','^native/tests/(spec/test_commands|spec_review/test_review)\\.cpp$',
    'native/tests/spec/test_commands.cpp','native/tests/spec_review/test_review.cpp'],
]);
const retune=selectColumns([
  ['domain-modeling','^native/src/domains/focused_testing/(CMakeLists\\.txt|inputs\\.hpp|(context|focused_testing)\\.cpp)$',
    ...['CMakeLists.txt','inputs.hpp','context.cpp','focused_testing.cpp'].map(name=>'native/src/domains/focused_testing/'+name)],
  ['domain-modeling','^native/tests/domains/focused_testing/(CMakeLists\\.txt|test_facts\\.cpp)$',
    'native/tests/domains/focused_testing/CMakeLists.txt','native/tests/domains/focused_testing/test_facts.cpp'],
  ['domain-modeling','^native/tests/domains/retune/(CMakeLists\\.txt|retune_cases\\.hpp|test_(steps|taxonomy)\\.cpp)$',
    ...['CMakeLists.txt','retune_cases.hpp','test_steps.cpp','test_taxonomy.cpp'].map(name=>'native/tests/domains/retune/'+name)],
  ['supply-verify','^scripts/native/dump/04-retune\\.mjs$','scripts/native/dump/04-retune.mjs'],
  ['supply-verify','^native/tests/golden/04/(focused|retune|taxonomy)\\.json$',
    ...['focused','retune','taxonomy'].map(name=>'native/tests/golden/04/'+name+'.json')],
]);
const artifacts=selectColumns([
  ['domain-modeling','^native/tests/domains/retune/test_artifacts[.]cpp$','native/tests/domains/retune/test_artifacts.cpp'],
  ['supply-verify','^native/tests/golden/04/artifacts[.]json$','native/tests/golden/04/artifacts.json'],
]);
assert.equal(parser.size,5);
assert.equal(js.size,3);
assert.equal(dag.size,1);
assert.equal(domainContract.size,3);
assert.equal(context.size,3);
assert.equal(structure.size,8);
assert.equal(knowledge.size,3);
assert.equal(supply.size,6);
assert.equal(publicContract.size,8);
assert.equal(jsImplementation.size,5);
assert.deepEqual([...artifacts.keys()].map(f=>filters.indexOf(f)),[93,189]);
assert.deepEqual([...artifacts.values()].map(files=>files.length),[1,1]);
const without=(domains,columns)=>domains.map(d=>({...d,membership:d.membership.filter(f=>!columns.has(f))}));
const beforeArtifacts=without(defs,artifacts);
const retuneFilters=beforeArtifacts.flatMap(d=>d.membership);
assert.equal(retuneFilters.length,188);
assert.equal(beforeArtifacts.find(d=>d.name==='supply-verify').membership.length,31);
assert.deepEqual([...retune.keys()].map(f=>retuneFilters.indexOf(f)),[90,91,92,186,187]);
assert.deepEqual([...retune.values()].map(files=>files.length),[4,2,4,1,3]);
// The 04 registration adds ten earlier headings and four for this delivery.
const retuneRefs=defs.find(d=>d.name==='platform-foundation').specRefs.slice(78);
assert.equal(retuneRefs.length,14);
assert.equal(createHash('sha256').update(JSON.stringify(retuneRefs)).digest('hex'),
  '18069ba68b9880a6bc09e9a5f823d4baa9c8b81c35f926daa594ebae90a67559');
const beforeRetune=without(beforeArtifacts,retune).map(d=>d.name==='platform-foundation' ? {...d,specRefs:d.specRefs.slice(0,78)} : d);
const commandFilters=beforeRetune.flatMap(d=>d.membership);
assert.equal(commandFilters.length,183);
assert.equal(beforeRetune.find(d=>d.name==='supply-verify').membership.length,29);
assert.deepEqual([...commands.keys()].map(f=>commandFilters.indexOf(f)),[6,7,8,37,132,133]);
assert.deepEqual([...commands.values()].map(files=>files.length),[11,6,1,1,3,2]);
// Restore the complete pre-command definitions, including the 03 headings.
const commandRefs=beforeRetune.find(d=>d.name==='platform-foundation').specRefs.slice(75);
assert.equal(commandRefs.length,3);
assert.equal(createHash('sha256').update(JSON.stringify(commandRefs)).digest('hex'),
  'e42d98e2913babf6add19884379b49b1db750440cf5e246467c5e684b1b99101');
const beforeCommands=without(beforeRetune,commands).map(d=>d.name==='platform-foundation' ? {...d,specRefs:d.specRefs.slice(0,75)} : d);
const priorFilters=beforeCommands.flatMap(d=>d.membership);
assert.equal(priorFilters.length,177);
assert.deepEqual([...knowledgeLog.keys()].map(f=>priorFilters.indexOf(f)),[84,85,176]);
assert.deepEqual([...knowledgeLog.values()].map(files=>files.length),[7,2,1]);
// e9edfed appended the 15 headings from native/registration/08.md.
const foundationRefs=beforeCommands.find(d=>d.name==='platform-foundation').specRefs;
const logRefs=foundationRefs.slice(52,67);
assert.equal(logRefs.length,15);
assert.equal(createHash('sha256').update(JSON.stringify(logRefs)).digest('hex'),
  '190f8302c5f7878e38ebf916242899cc5724671c47cd57e69fab5e307ac7a821');
// Keep the 03 registration headings separate from the 08 knowledge log.
const jsRefs=foundationRefs.slice(67);
assert.equal(jsRefs.length,8);
assert.equal(createHash('sha256').update(JSON.stringify(jsRefs)).digest('hex'),
  '8f5e861920dfce7277f583e44d7d35fa1c58d4658b0f9da4040a71f022e608ce');
const withLog=beforeCommands.map(d=>d.name==='platform-foundation' ? {...d,specRefs:d.specRefs.slice(0,67)} : d);
const withWeb=without(withLog,knowledgeLog).map(d=>d.name==='platform-foundation' ? {...d,specRefs:d.specRefs.slice(0,52)} : d);
const webFilters=withWeb.flatMap(d=>d.membership);
assert.equal(webFilters.length,174);
assert.equal(withWeb.find(d=>d.name==='supply-verify').membership.length,28);
assert.deepEqual([...web.keys()].map(f=>webFilters.indexOf(f)),[31,32,33,118,173]);
assert.deepEqual([...web.values()].map(files=>files.length),[14,6,1,1,1]);
// 374f974 appended the six headings from the Web server registration.
const webRefs=withWeb.find(d=>d.name==='platform-foundation').specRefs.slice(46);
assert.equal(webRefs.length,6);
assert.equal(createHash('sha256').update(JSON.stringify(webRefs)).digest('hex'),
  '44ec3bd5d3bcd95b187c9e20c69864a172fa8add65dda82322490383f73bf105');
const withAnalysis=without(withWeb,web).map(d=>d.name==='platform-foundation' ? {...d,specRefs:d.specRefs.slice(0,46)} : d);
const analysisFilters=withAnalysis.flatMap(d=>d.membership);
assert.equal(analysisFilters.length,169);
assert.equal(withAnalysis.find(d=>d.name==='supply-verify').membership.length,27);
assert.deepEqual([...analysis.keys()].map(f=>analysisFilters.indexOf(f)),[30,140,141]);
assert.deepEqual([...analysis.values()].map(files=>files.length),[3,8,5]);
assert.deepEqual([...stability.keys()].map(f=>analysisFilters.indexOf(f)),[121]);
// 54f088c appended four analysis headings after the 42 refs through stability.
const analysisRefs=withAnalysis.find(d=>d.name==='platform-foundation').specRefs.slice(42);
assert.equal(analysisRefs.length,4);
assert.equal(createHash('sha256').update(JSON.stringify(analysisRefs)).digest('hex'),
  '608716f5aa05175871b9bd746edfdb690427d39a540fe19af2cb4cce315f1152');
const withStability=without(withAnalysis,analysis).map(d=>d.name==='platform-foundation' ? {...d,specRefs:d.specRefs.slice(0,42)} : d);
const stabilityFilters=withStability.flatMap(d=>d.membership);
assert.equal(stabilityFilters.length,166);
assert.deepEqual([...stability.keys()].map(f=>stabilityFilters.indexOf(f)),[120]);
// aaa448e added the stability test and three headings from the 06 supplement.
const stabilityRefs=withStability.find(d=>d.name==='platform-foundation').specRefs.slice(39);
assert.equal(stabilityRefs.length,3);
assert.equal(createHash('sha256').update(JSON.stringify(stabilityRefs)).digest('hex'),
  '014899ff5d4e479009af57da1dd97ffa7eeef24afcc54703eb56120b0e8e9f7c');
const withGraph=without(withStability,stability).map(d=>d.name==='platform-foundation' ? {...d,specRefs:d.specRefs.slice(0,39)} : d);
const graphFilters=withGraph.flatMap(d=>d.membership);
assert.equal(graphFilters.length,165);
assert.deepEqual([...graph.keys()].map(f=>graphFilters.indexOf(f)),[137,163,164]);
assert.deepEqual([...graph.values()].map(files=>files.length),[5,1,1]);
// 6bf6dde appended 10 graph headings to the 29 refs in the core snapshot.
const graphRefs=withGraph.find(d=>d.name==='platform-foundation').specRefs.slice(29);
assert.equal(graphRefs.length,10);
assert.equal(createHash('sha256').update(JSON.stringify(graphRefs)).digest('hex'),
  'f481be969ebc7b6612832317b6e89d60420f52e124d407f80c19534d50cc6b3b');
const withCore=without(withGraph,graph).map(d=>d.name==='platform-foundation' ? {...d,specRefs:d.specRefs.slice(0,29)} : d);
const coreFilters=withCore.flatMap(d=>d.membership);
assert.equal(coreFilters.length,162);
assert.equal(withCore.find(d=>d.name==='supply-verify').membership.length,25);
assert.deepEqual([...core.keys()].map(f=>coreFilters.indexOf(f)),[75,76,77,78,79,119,160,161]);
assert.deepEqual([...core.values()].map(files=>files.length),[14,4,2,2,10,3,1,3]);
// 84f625e added the 06 headings after the 16 refs in the common-layer snapshot.
const coreRefs=withCore.find(d=>d.name==='platform-foundation').specRefs.slice(16);
assert.equal(coreRefs.length,13);
assert.equal(createHash('sha256').update(JSON.stringify(coreRefs)).digest('hex'),
  '488578e100f0899cb346375fdb6b0fbca0750bf3641d6adc7ecff31034aed577');
const withCommon=without(withCore,core).map(d=>d.name==='platform-foundation' ? {...d,specRefs:d.specRefs.slice(0,16)} : d);
const commonFilters=withCommon.flatMap(d=>d.membership);
assert.equal(commonFilters.length,154);
assert.equal(withCommon.find(d=>d.name==='supply-verify').membership.length,23);
assert.deepEqual([...common.keys()].map(f=>commonFilters.indexOf(f)),[29,38,39,106,107,108,153]);
assert.deepEqual([...common.values()].map(files=>files.length),[1,9,1,5,11,2,3]);
// a2c7578 appended 13 native document headings to the three existing refs.
// Remove only that exact suffix for historical renders. Keep defs intact.
const foundation=withCommon.find(d=>d.name==='platform-foundation');
const nativeRefs=foundation.specRefs.slice(3);
assert.equal(nativeRefs.length,13);
assert.equal(createHash('sha256').update(JSON.stringify(nativeRefs)).digest('hex'),
  '9de4b1c5ec76b164510482cdff7c76688620b5a7fcf51e1a8a4524a596929070');
const beforeNativeRefs=withCommon.map(d=>d===foundation ? {...d,specRefs:d.specRefs.slice(0,3)} : d);
const withJsImplementation=without(beforeNativeRefs,common);
const jsImplementationFilters=withJsImplementation.flatMap(d=>d.membership);
assert.equal(jsImplementationFilters.length,147);
assert.equal(withJsImplementation.find(d=>d.name==='supply-verify').membership.length,22);
const g1=without(withJsImplementation,jsImplementation);
const g1Filters=g1.flatMap(d=>d.membership);
assert.equal(g1Filters.length,142);
assert.equal(g1.find(d=>d.name==='supply-verify').membership.length,20);
const withSupply=without(g1,publicContract);
const supplyFilters=withSupply.flatMap(d=>d.membership);
assert.equal(supplyFilters.length,134);
const withKnowledge=without(withSupply,supply);
const knowledgeFilters=withKnowledge.flatMap(d=>d.membership);
assert.equal(knowledgeFilters.length,128);
// The generator closed the original 18 supply rules, before the two 09 additions.
const previousSupply=withKnowledge.find(d=>d.name==='supply-verify').membership;
assert.equal(previousSupply.length,18);
const generator=previousSupply.at(-1);
assert.deepEqual(generator,{pathPattern:'^scripts/native/[^/]+\\.mjs$'});
const withStructure=without(withKnowledge,knowledge);
const structureFilters=withStructure.flatMap(d=>d.membership);
assert.equal(structureFilters.length,125);
const withContext=without(withStructure,structure);
const contextFilters=withContext.flatMap(d=>d.membership);
assert.equal(contextFilters.length,117);
const withDomainContract=without(withContext,context);
const domainContractFilters=withDomainContract.flatMap(d=>d.membership);
assert.equal(domainContractFilters.length,114);
const withDag=without(withDomainContract,domainContract);
const dagFilters=withDag.flatMap(d=>d.membership);
assert.equal(dagFilters.length,111);
const withJs=without(withDag,dag);
const jsFilters=withJs.flatMap(d=>d.membership);
assert.equal(jsFilters.length,110);
const withParser=without(withJs,js);
const parserFilters=withParser.flatMap(d=>d.membership);
assert.equal(parserFilters.length,107);
const g0=without(withParser,parser);
const g0Filters=g0.flatMap(d=>d.membership);
assert.equal(g0Filters.length,102,'requires the 01 and 02 registrations (92 original + 9 frame + 1 generator)');

// Keep the original columns and inputs independently reproducible. The native
// rules are interleaved with the older ones in three different domains.
const isNative = f => f.pathPattern.startsWith('^native/') || f.pathPattern === '^praesidium\\.json$';
assert.equal(parserFilters.filter(isNative).length,14);
assert.equal(jsFilters.filter(isNative).length,17);
assert.equal(dagFilters.filter(isNative).length,18);
assert.equal(domainContractFilters.filter(isNative).length,21);
assert.equal(contextFilters.filter(isNative).length,24);
assert.equal(structureFilters.filter(isNative).length,32);
assert.equal(knowledgeFilters.filter(isNative).length,35);
assert.equal(supplyFilters.filter(isNative).length,41);
assert.equal(g1Filters.filter(isNative).length,49);
assert.equal(jsImplementationFilters.filter(isNative).length,53);
assert.equal(commonFilters.filter(isNative).length,59);
assert.equal(coreFilters.filter(isNative).length,66);
assert.equal(graphFilters.filter(isNative).length,68);
assert.equal(stabilityFilters.filter(isNative).length,69);
assert.equal(analysisFilters.filter(isNative).length,72);
assert.equal(webFilters.filter(isNative).length,76);
assert.equal(priorFilters.filter(isNative).length,78);
assert.equal(commandFilters.filter(isNative).length,84);
assert.equal(retuneFilters.filter(isNative).length,88);
assert.equal(filters.filter(isNative).length,90);
const frame = g0.map(d=>({...d,membership:d.membership.filter(f=>f!==generator)}));
const original = frame.map(d=>({...d,membership:d.membership.filter(f=>!isNative(f))}));
const native = g0.flatMap(d=>d.membership.filter(isNative).map(filter=>({owner:d.name,filter})));
const legacy = original.flatMap(d=>d.membership);
assert.equal(legacy.length,92);
assert.equal(native.length,9);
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
for(const {pathPattern:p} of legacy){
  if(p.startsWith('(^|/)') && p.endsWith('/[^/]+$')) paths.add(p.slice(5,-7)+'/work.cpp');
}
for(const path of [...paths]){
  paths.add('vendor/'+path);
  paths.add('x'+path);
  paths.add(path+'/nested.cpp');
}
function matches(path,filter) {
  const node={name:'echo',sourceRange:{filePath:'/synthetic/'+path}};
  return matchesFilter(node,filter,{repoRoot:'/synthetic'});
}

function render(domains,columns) {
  const covered=new Set();
  const rows=[...paths].sort().map(path=>{
    const bits=columns.map((filter,i)=>{
      const hit=matches(path,filter);
      if(hit) covered.add(i);
      return hit?'1':'0';
    }).join('');
    return path+' '+bits;
  });
  assert.equal(covered.size,columns.length);
  return [...domains.map(d=>JSON.stringify(d)),...rows].join('\n')+'\n';
}

// SHA-256 of the Node output at d9906d4, including the 10 definitions and
// every decision for 472 paths × 92 filters. Never read a golden as input.
assert.equal(paths.size,472);
assert.equal(createHash('sha256').update(render(original,legacy)).digest('hex'),
  'be278e845b21eb86b86114a4b17af669727f5e494e8a8b88a96915fbfa85cc0c');
const nativeHits = path => native.flatMap(({filter},i)=>matches(path,filter) ? [i] : []);
for(const path of paths) assert.deepEqual(nativeHits(path),[],path);

// One group per new rule, in spec/domains order. Exercise the actual files
// plus near misses for both anchors. regen runs this module in a scratch tree
// with spec/ linked to the checkout, so resolve the input files from there.
const repo=resolve(realpathSync(root),'../..');
const examples=[
  ['delivery-surface','native/src/cli/main.cpp','native/src/mcp/registry.cpp',
    'native/src/cli/cmd_cache_stats.cpp','native/src/mcp/tool_projects_analyze.cpp'],
  ['delivery-surface','native/src/cli/registry.hpp','native/src/mcp/registry.hpp'],
  ['delivery-surface','native/tests/cli/test_registry.cpp','native/tests/mcp/test_registry.cpp',
    'native/tests/cli/CMakeLists.txt','native/tests/mcp/CMakeLists.txt'],
  ['platform-foundation','praesidium.json'],
  ['platform-foundation','native/CMakeLists.txt','native/CMakePresets.json','native/.clang-format',
    'native/.clang-tidy','native/README.md','native/registration/01.md'],
  ['platform-foundation','native/cmake/AnatomiaTargets.cmake','native/cmake/AnatomiaTest.cmake',
    'native/cmake/Entrypoints.cmake','native/cmake/LudiarsCxxBaseline.cmake','native/cmake/dependencies.cmake'],
  ['platform-foundation','native/src/common/expected.hpp','native/src/common/types.hpp'],
  ['platform-foundation','native/tests/common/test_expected.cpp','native/tests/cli/test_types.cpp'],
  ['static-anatomy','native/tests/dag/test_hash.cpp','native/tests/dag/test_merkle.cpp'],
];
assert.equal(examples.length,native.length);
for(const [i,[owner,...files]] of examples.entries()){
  assert.equal(native[i].owner,owner);
  assert.ok(files.length);
  for(const path of files){
    assert.ok(statSync(resolve(repo,path)).isFile(),path);
    assert.deepEqual(nativeHits(path),[i],path);
    paths.add(path);
    for(const other of ['vendor/'+path,'x'+path,path+'/nested.cpp',path+'.bak']){
      assert.deepEqual(nativeHits(other),[],other);
      paths.add(other);
    }
  }
}
// Before testing 02, confirm that the 01 definitions and all 612 existing
// rows still reproduce the Node output with just the 01 frame registered.
assert.equal(paths.size,612);
assert.equal(createHash('sha256').update(render(frame,frame.flatMap(d=>d.membership))).digest('hex'),
  '995dc5ce93738045eaac673e4eb51bcd93683fc088a6d2e453777268baefed14');
for(const path of paths) assert.equal(matches(path,generator),false,path);
for(const name of ['analysis','js','ref','ref-git','regen','regex-inputs','test-regen']){
  const path='scripts/native/'+name+'.mjs';
  assert.ok(statSync(resolve(repo,path)).isFile(),path);
  assert.equal(matches(path,generator),true,path);
  paths.add(path);
  for(const other of ['vendor/'+path,'scripts/native/dump/'+name+'.mjs',path+'.bak',path.replace('.mjs','Xmjs')]){
    assert.equal(matches(other,generator),false,other);
    paths.add(other);
  }
}
// Reproduce the complete Node output at 5e7a2ec before adding any paths.
assert.equal(paths.size,647);
assert.equal(createHash('sha256').update(render(g0,g0Filters)).digest('hex'),
  '89f165a913523cdbb9cf6b049e4aa0c610bc9818f703f61a50b78dff8a92355f');
function addExamples(additions){
  for(const path of paths){
    for(const filter of additions.keys()) assert.equal(matches(path,filter),false,path);
  }
  for(const [filter,files] of additions){
    for(const path of files){
      // Read staged outputs even when the checkout contains no generated files.
      const staged=/^native\/tests\/golden\/(03|04|05|06|08|10)\//.test(path) || path==='native/src/web/route_table.inc';
      const base=staged ? resolve(import.meta.dirname,'../../..') : repo;
      assert.ok(statSync(resolve(base,path)).isFile(),path);
      assert.deepEqual(filters.filter(f=>matches(path,f)),[filter],path);
      paths.add(path);
      for(const other of ['vendor/'+path,'x'+path,path+'/nested.cpp',path+'.bak']){
        assert.deepEqual(filters.filter(f=>matches(other,f)),[],other);
        paths.add(other);
      }
    }
  }
}
addExamples(parser);
// Reproduce the merged parser snapshot at c23d9ad before testing the JS rules.
assert.equal(paths.size,727);
assert.equal(createHash('sha256').update(render(withParser,parserFilters)).digest('hex'),
  'd0593400eb7126d3d5cb29bd655eed2653d340ccc0538458dbbfd93e343506e5');
addExamples(js);
// Keep the full JS snapshot at ddfeccbf before adding the DAG test paths.
assert.equal(paths.size,762);
assert.equal(createHash('sha256').update(render(withJs,jsFilters)).digest('hex'),
  '618f22cce4ceadc1f61b02fea2ac37b8cf2b6a973a0a1d61efaa01a7efc6835b');
addExamples(dag);
// Reproduce the entire DAG snapshot at f0af0dd3 before testing the domain contract.
assert.equal(paths.size,792);
assert.equal(createHash('sha256').update(render(withDag,dagFilters)).digest('hex'),
  'c1af8fef4f8bd627cb366fa992f06f316b8c8704e7d36bd44d4a91de3aaa126c');
addExamples(domainContract);
// Reproduce the full domain contract snapshot at 447115a7 before adding context paths.
assert.equal(paths.size,847);
assert.equal(createHash('sha256').update(render(withDomainContract,domainContractFilters)).digest('hex'),
  '8e14c7ad2188fa5f29777938df849510fff806d72424ad797c83f936b9f1324f');
addExamples(context);
// Retain every decision at 6a9da807 before testing the structure and search headers.
assert.equal(paths.size,907);
assert.equal(createHash('sha256').update(render(withContext,contextFilters)).digest('hex'),
  '9d96926ae0d191f08a12f1fb762998df70829dbe1acfc341e1b41df1b223d158');
addExamples(structure);
// Reproduce the complete snapshot at 354cff8b before adding the knowledge paths.
assert.equal(paths.size,1017);
assert.equal(createHash('sha256').update(render(withStructure,structureFilters)).digest('hex'),
  '12e82e430fd71bfa4e7c13f84cdbf5027cc7107919156106be85a461c5bc0c7d');
addExamples(knowledge);
// Check all 138,496 decisions at 660ebc66 before introducing the supply paths.
assert.equal(paths.size,1082);
assert.equal(createHash('sha256').update(render(withKnowledge,knowledgeFilters)).digest('hex'),
  '60ca30f72c9fddafe41f896c170ac091723b6521023fa5f7fbf06a5f805d929d');
addExamples(supply);
// Reproduce all 153,698 decisions at 487108cd before adding the remaining 06 contracts.
assert.equal(paths.size,1147);
assert.equal(createHash('sha256').update(render(withSupply,supplyFilters)).digest('hex'),
  '1cab622a8a25fced980f511c10c21723b475d590f6cb31a7a54ee3700d16cdef');
addExamples(publicContract);
// Preserve all 186,304 G1 decisions before adding the JS implementation paths.
assert.equal(paths.size,1312);
assert.equal(createHash('sha256').update(render(g1,g1Filters)).digest('hex'),
  '3c4eda99ae0a08de74d52d8a830748ed139a4880f99d000fc7a5546e09d6aaf9');
addExamples(jsImplementation);
// Keep all 206,829 decisions through the JS implementation before adding common layers.
assert.equal(paths.size,1407);
assert.equal(createHash('sha256').update(render(withJsImplementation,jsImplementationFilters)).digest('hex'),
  '6050aee2c52745bd6bf27cd479f1fb8d0a9b9637a80031cd530b53878d4dd01e');
addExamples(common);
assert.equal(paths.size,1567);
// Preserve the full pre-registration definitions and all 241,318 decisions.
assert.equal(createHash('sha256').update(render(beforeNativeRefs,commonFilters)).digest('hex'),
  'bcb0989f0c4a36dc72538668a9d830c3dfbb5be90a338c9ef967161d9d688641');
assert.equal(createHash('sha256').update(render(withCommon,commonFilters)).digest('hex'),
  '663c922002adcb3b4ef8ad987d703ddf234115f62ad6a178ab919be88a1c11bd');
addExamples(core);
assert.equal(paths.size,1762);
// Reproduce all 285,444 decisions and the original 06 definitions at c8b0d5c.
assert.equal(createHash('sha256').update(render(withCore,coreFilters)).digest('hex'),
  'e36fb521bfa6444e1b2ee1866e9d9607d84fb82e50a94eac30d0c338ce9a5eb6');
addExamples(graph);
assert.equal(paths.size,1797);
// Reproduce all 296,505 decisions and definitions at 0c436dd before adding stability.
assert.equal(createHash('sha256').update(render(withGraph,graphFilters)).digest('hex'),
  '81b1ddcd0c0b18cd5bb45bef6f5258292b9dcfe61167c5e52dc36f298ddccc89');
addExamples(stability);
assert.equal(paths.size,1802);
// Reproduce all 299,132 decisions and definitions at 833c4aa before testing analysis.
assert.equal(createHash('sha256').update(render(withStability,stabilityFilters)).digest('hex'),
  'a9b7dac542327c51082a9e15ea6781bf3f0c4f0ce3bedcf9535e367964de4e4d');
addExamples(analysis);
assert.equal(paths.size,1882);
// Preserve all 318,058 G2 decisions and their definitions before adding Web.
assert.equal(createHash('sha256').update(render(withAnalysis,analysisFilters)).digest('hex'),
  'e7fe05af7ef4a178fc0f78d2b1ad4f86c54324c09daf58578604db7c0dcd82cc');
addExamples(web);
assert.equal(paths.size,1997);
// Retain all 347,478 decisions and the definitions from f7cfccf.
assert.equal(createHash('sha256').update(render(withWeb,webFilters)).digest('hex'),
  '47ccef5f1156776517972544a0a6965ce5996f9ad94f6ced8817797f386f609c');
addExamples(knowledgeLog);
assert.equal(paths.size,2047);
// Reproduce all 362,319 decisions and the definitions at 818b97a.
assert.equal(createHash('sha256').update(render(withLog,priorFilters)).digest('hex'),
  'ac2b2daf6f78d539ed88c131a69b092ec4c4e6c1279d4b990ca3c2ab88c702fd');
// Check the e62c4df snapshot before adding the 24 command paths and 96 near misses.
assert.equal(createHash('sha256').update(render(beforeCommands,priorFilters)).digest('hex'),
  '6afc276133f8c8e58ced675a5de01a2909c14a2ab02d5c12e9f649d4c304bd3d');
addExamples(commands);
assert.equal(paths.size,2167);
// Reproduce the 396,561 decisions and all ten definitions at f3bcb63.
assert.equal(createHash('sha256').update(render(beforeRetune,commandFilters)).digest('hex'),
  '45476a18c0c22145691ab215e14bb07bb1b4be2a44a7fc13ac84c655fa4179c5');
addExamples(retune);
assert.equal(paths.size,2237);
// Reproduce every byte of the 420,556 decisions and definitions at 3f464b4.
assert.equal(createHash('sha256').update(render(beforeArtifacts,retuneFilters)).digest('hex'),
  '11840a2d5ab24b596a4b6c27d40acbeb471f3f9f93e69ba4e9265b62265c64ae');
addExamples(artifacts);
assert.equal(paths.size,2247);
const snapshot=render(defs,filters);
if(process.argv[2]==='--print') process.stdout.write(snapshot);
else {
  assert.equal(snapshot,readFileSync(new URL('domains.golden',import.meta.url),'utf8'));
  console.log(defs.length,'domains',filters.length,'filters',paths.size,'paths');
}
