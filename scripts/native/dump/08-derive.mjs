// Generate reference data with the compiled Node implementation in an empty local project.
import assert from "node:assert/strict";
import {mkdtemp, readFile, writeFile, mkdir, rm} from "node:fs/promises";
import {join} from "node:path";
import {tmpdir} from "node:os";
import {computeFingerprint} from "../../../dist/project/fingerprint.js";
import {computeEntryPointConfigRevision} from "../../../dist/entrypoints/config.js";
import {entryPointKnowledgePaths, computeEntryPointSourceRevision, readProjectEntryPointInspection} from "../../../dist/knowledge/entrypoint/project-reader.js";
import {materializeEntryPointGraph} from "../../../dist/knowledge/entrypoint/derive.js";
import {buildEntryPointProjection} from "../../../dist/knowledge/entrypoint/projection.js";
import {sceneKnowledgePaths, computeSceneSourceRevision, readProjectSceneInspection} from "../../../dist/knowledge/scene/project-reader.js";
import {readSceneAnnotations, readSceneManifest, validateSceneAnnotation} from "../../../dist/knowledge/scene/reader.js";
import {resolveSceneIdentity, inventoryFromManifest, reconcileSceneInventory, inventoryScreenScenes} from "../../../dist/knowledge/scene/inventory.js";
import {deriveCanonicalSceneGraph} from "../../../dist/knowledge/scene/derive.js";
import {buildSceneProjection} from "../../../dist/knowledge/scene/projection.js";
import {canonicalJson} from "../../../dist/knowledge/canonical-json.js";
import {replayKnowledgeLog} from "../../../dist/knowledge/log.js";
import {InMemoryCodeGraph} from "../../../dist/graph/in-memory.js";
import {syncCanonicalScenes} from "../../../dist/knowledge/scene/sync.js";
import {syncCanonicalEntryPoints} from "../../../dist/knowledge/entrypoint/sync.js";
import {deriveScenes} from "../../../dist/scenes/derive.js";
import {scenesFromScreenGraph} from "../../../dist/scenes/from-screens.js";
import {saveScenes, loadScenes, scenesPath} from "../../../dist/scenes/store.js";

import {contentHash, domainOkfFileName, renderDomainOkf} from "../../../dist/knowledge/domain/domain-okf.js";
import {editDomain, validateDomainHierarchy} from "../../../dist/knowledge/domain/hierarchy.js";
import {validateReviewNote, proposeFromReviewNotes} from "../../../dist/knowledge/domain/review-notes.js";

import {proposeDomainsFromSpec} from "../../../dist/knowledge/domain/spec-proposals.js";
import {applyGateA} from "../../../dist/knowledge/domain/gate-a.js";
import {applyGateB} from "../../../dist/knowledge/domain/gate-b.js";
import {applyGateC} from "../../../dist/knowledge/domain/gate-c.js";
import {analyzeCodeAssignment} from "../../../dist/knowledge/domain/assignments.js";
import {classifyDomainDrift, proposeSemanticDomainChanges} from "../../../dist/knowledge/domain/drift.js";
import {buildDomainOrganizationView} from "../../../dist/knowledge/domain/organization-view.js";
import {planLegacyKnowledgeMigration} from "../../../dist/knowledge/migration/plan.js";
import {applyLegacyKnowledgeMigration} from "../../../dist/knowledge/migration/apply.js";
import {RefactoringTaskService} from "../../../dist/knowledge/refactoring-tasks.js";
import {deriveProgramDomains} from "../../../dist/domains/program/derive.js";
import {diagnoseProgramDomains} from "../../../dist/domains/program/diagnose.js";
import {loadProgramDomainConfig} from "../../../dist/domains/program/config.js";
import {assembleDraftPrompt,seedDraftsFromStructure,synthesizeDomainDrafts} from "../../../dist/domains/authoring/draft.js";
import {domainFileName,draftToEditableDef} from "../../../dist/domains/authoring/store.js";
import {applyGateAApproval} from "../../../dist/domains/workflow/gate-a-approval.js";
import {approveAndApplyOrphanDomains} from "../../../dist/domains/workflow/apply-approved.js";
import {synthesizeOrphanDomainProposals,assembleOrphanProposalPrompt} from "../../../dist/domains/workflow/orphan-proposals.js";
import {renderApprovedDomainSpec} from "../../../dist/domains/workflow/spec-store.js";
const output = new URL("../../../native/tests/golden/08/derive.json",import.meta.url);
const check = process.argv[2] === "--check";
if (process.argv.length !== (check ? 3 : 2)) throw new Error("usage: node scripts/native/dump/08-derive.mjs [--check]");
const log = await readFile(new URL("transactions.jsonl",output),"utf8");
const head = replayKnowledgeLog(log).head;
const root = await mkdtemp(join(tmpdir(),"anatomia-08-"));
const project = {id:"demo",rootPath:root,knowledgeWriteRoot:join(root,"spec")};

async function diagnostic(action) {
  try { await action(); }
  catch (error) { return error.message.replaceAll(root,"<root>"); }
  throw new Error("expected a Node diagnostic");
}
function graphRecords(graph) {
  return {nodes:canonicalJson(graph.nodes),edges:canonicalJson(graph.edges)};
}
async function captureEntries() {
  const paths = entryPointKnowledgePaths(project);
  const revision = await computeEntryPointSourceRevision(project);
  const missing = await readProjectEntryPointInspection(project);
  const symbol = {anchor:"anchor",name:"start",path:"src/start.ts",line:2};
  const summary = {id:"anchor",classes:["process","explicit"],detector:["process-main","explicit-config"],symbol,
    phase:"init",reached:2,maxDistance:1,frontierCount:1,activatesDomains:{business:["known","unknown"],program:["lib"]}};
  const graph = {schemaVersion:1,projectId:"demo",sourceRevision:revision,definitionFingerprint:"def",
    entries:[summary],nodes:[{anchor:"next",name:"run",path:"src/run.ts",reachedFrom:["anchor"],
      distance:{anchor:1},via:{anchor:"anchor"},owner:"known",programDomain:"lib",
      frontier:[{calleeName:"f",receiverType:"Lib",reason:"external-type"}]}],
    edges:[{from:"anchor",to:"next",kind:"calls",onTreeOf:["anchor"]}],
    unrooted:[{anchor:"extra",name:"orphan",path:"src/orphan.ts"}],
    diagnostics:[{kind:"max-depth",message:"limit",entryId:"anchor"}]};
  const functions = [{id:"anchor",name:"start",signature:"start()",signatureShape:"start()",
    sourceRange:{filePath:join(root,"src/start.ts"),start:{line:2,column:0},end:{line:5,column:0}}}];
  const canonical = materializeEntryPointGraph({graph,functions,projectRoot:root,knownDomainIds:new Set(["known"])});
  const projection = buildEntryPointProjection(canonical,head);
  await writeFile(paths.manifestPath,projection.artifacts[0].content);
  const before = await readProjectEntryPointInspection(project);
  await writeFile(paths.knowledgeLogPath,log);
  const current = await readProjectEntryPointInspection(project);
  await writeFile(paths.manifestPath,JSON.stringify({...projection.manifest,sourceRevision:"old",knowledgeHead:"old"}));
  const stale = await readProjectEntryPointInspection(project);
  const errors = [];
  for (const value of [null,[],{}, {...projection.manifest,graphNodes:null}]) {
    await writeFile(paths.manifestPath,JSON.stringify(value));
    errors.push(await diagnostic(()=>readProjectEntryPointInspection(project)));
  }
  return {revision,missing,before,current,stale,errors,artifacts:projection.artifacts,...graphRecords(canonical)};
}
function screenGraph() {
  const shared = {name:"Overview",file:"src/a.ts",line:2,kind:"page",stack:"web",route:"/same",reason:"route",
    contains:[],navigatesTo:[],domains:["ui","core","ui"]};
  return {screens:[shared,{...shared,file:"src/b.ts"},{...shared,name:"Other",route:"/other",file:"",domains:[]}]};
}
function sceneInputs(revision) {
  return ["/cafe","/item"].map((routeId,i)=>({
    ...resolveSceneIdentity({projectId:"demo",routeId,sourceIdentity:"src/ui.ts"}),
    referenceKeys:[routeId],label:i===0?"Cafe\u0301":"商品",kind:"page",origin:"route",sourceRevision:revision,
    sourceAnchor:{path:"src/ui.ts",startLine:1,endLine:2,detector:"test",reason:"route"},
    aliases:[],tombstone:false,entryAnchorIds:i===0?["a"]:["b"],
    containsRefs:i===0?["/item"]:[],transitionRefs:i===0?["/item"]:[],
  }));
}
function analysisContext() {
  const nodes = ["a","b"].map(id=>({id,name:id,signatureShape:id+"()",kind:"function",
    sourceRange:{filePath:"/repo/src/"+id+".ts",start:{line:2,column:0},end:{line:4,column:0}}}));
  const edge = {from:"a",to:"b",kind:"calls"};
  const graph = new InMemoryCodeGraph({nodes:new Map(nodes.map(n=>[n.id,n])),edges:[edge],
    adjacency:new Map([["a",[edge]]]),reverseAdjacency:new Map([["b",[edge]]])});
  const specClauses=[{id:"spec:1",documentId:"doc",heading:"Item",sourceFile:"spec/item.md",text:"Details",revisionHash:"rev"}];
  const links=[{from:"b",to:"spec:1",confidence:1,evidence:"explicit"},{from:"a",to:"spec:1",confidence:0.5,evidence:"semantic"}];
  return {repoPath:"/repo",graph,specClauses,links,functions:[],files:[]};
}
async function captureScenes() {
  const paths=sceneKnowledgePaths(project);
  const sourceRevision=await computeSceneSourceRevision(project);
  const definitions=sceneInputs(sourceRevision);
  const context=analysisContext();
  const graph=await deriveCanonicalSceneGraph({projectId:"demo",sourceRevision,context,definitions,knowledgeState:replayKnowledgeLog("")});
  const projection=buildSceneProjection(graph,head);
  const inputs=inventoryFromManifest(projection.manifest);
  const screenInventory=await inventoryScreenScenes("demo",context,screenGraph(),sourceRevision);
  const reconciled=reconcileSceneInventory(inputs,[{...inputs[0],sceneId:"updated"}]);
  const notes=join(paths.writeRoot,"data","scene-annotations");
  await mkdir(notes);
  const id=graph.scenes[0].id;
  const files=["旧","新"].map(label=>['---','type: data','title: "Note"','service: demo','x-anatomia:',
    '  kind: scene-annotation','  scene-id: "' + id + '"','  label: "' + label + '"','  description: "補足"',
    '  review-note: "確認"','---','','# Note',''].join("\n"));
  await writeFile(join(notes,"b.md"),files[1]);
  await writeFile(join(notes,"a.md"),files[0]);
  const annotations=await readSceneAnnotations(notes);
  const errors=[];
  for(const value of [null,{}, {schemaVersion:1,projectionSchema:1}, {...projection.manifest,scenes:null}]){
    await writeFile(paths.manifestPath,JSON.stringify(value));
    errors.push(await diagnostic(()=>readSceneManifest(paths.manifestPath)));
  }
  await writeFile(paths.manifestPath,projection.artifacts[0].content);
  const current=await readProjectSceneInspection(project);
  const stale=await readSceneManifest(paths.manifestPath,{projectId:"other",knowledgeHead:null,sourceRevision:"old",definitionFingerprint:"old"});
  const invalid=[];
  for(const value of [{sceneId:" "},{sceneId:"ok",kind:"page"},{sceneId:2}]){
    invalid.push(await diagnostic(()=>validateSceneAnnotation(value)));
  }
  await writeFile(join(notes,"bad.md"),files[0].replace("  label:",'  origin: "route"\n  label:'));
  const override=await diagnostic(()=>readSceneAnnotations(notes));
  await writeFile(join(project.rootPath,"spec/data/spec-links.json"),"{}\n");
  const withLinks=await computeSceneSourceRevision(project);
  return {sourceRevision,withLinks,definitions,screenInventory,reconciled,files,annotations,current,errors,invalid,override,
    staleReasons:stale.staleReasons,artifacts:projection.artifacts,...graphRecords(graph)};
}

async function captureSync(kind) {
  const dir=join(root,"spec","data","sync",kind);
  const knowledgeLogPath=join(dir,"knowledge.jsonl");
  await mkdir(dir,{recursive:true});
  const shared={schemaVersion:1,projectId:"demo",sourceRevision:"rev",definitionFingerprint:"def",nodes:[],edges:[]};
  const options={knowledgeLogPath,generatedRoot:join(dir,"generated"),expectedHead:null};
  const entry=kind==="entry";
  const sync=entry ? syncCanonicalEntryPoints : syncCanonicalScenes;
  const input=entry ? {...options,canonical:{...shared,graph:{...shared,entries:[],unrooted:[],diagnostics:[]}}} :
    {...options,graph:{...shared,scenes:[]}};
  const first=await sync(input);
  assert.equal(first.projectionsStale,false);
  const conflict=await diagnostic(()=>sync(input));
  const next={...input,expectedHead:first.knowledgeHead};
  const second=await sync(next);
  assert.equal(second.canonicalChanged,false);
  const stale=await diagnostic(()=>sync({...next,readCurrentSourceRevision:async()=>"old"}));
  return {bytes:await readFile(knowledgeLogPath,"utf8"),head:first.knowledgeHead,conflict,stale};
}

async function captureReach() {
  const ctx=analysisContext();
  ctx.files=["a","b"].map(id=>({path:"/repo/src/"+id+".ts",functions:[{id}]}));
  const graph=screenGraph();
  graph.screens[2].navigatesTo=["Overview","Overview","missing"];
  return [await deriveScenes(ctx,graph),await deriveScenes(ctx,graph,{maxDepth:0})];
}

async function captureApprovals() {
  const dir=join(root,"spec","data","edit");
  const domainRoot=join(dir,"domain");
  const knowledgeLogPath=join(dir,"head.jsonl");
  const options={repoRoot:root,sourceRevision:"rev",analysisSnapshotId:"snapshot",confirmApply:true,
    expectedHead:null,reviewRef:"R",knowledgeLogPath};
  const clauses=[
    {id:"clause:two",heading:"100% coverage / nested",text:"A file src/app.ts updates. Second sentence."},
    {id:"clause:one",heading:"Ignored",domainRefs:["domain:demo/order_%E5%93%81"],text:"決済処理。 詳細"},
  ];
  const proposals=proposeDomainsFromSpec({...options,projectId:"demo",clauses});
  const a=await applyGateA({...options,domainRoot,service:"demo",proposals,hierarchy:[]});
  const okf=await Promise.all(a.writtenDomainFiles.map(path=>readFile(path,"utf8")));
  const symbol={symbolId:"code-symbol:demo/one",language:"ts",qualifiedName:"update",sourcePath:"src/app.ts",
    startLine:4,endLine:6,signature:"update()",signatureShape:"update()",sourceRevision:"rev",contentFingerprint:"anchor:a"};
  const candidates=[{domainId:proposals[0].candidateId,evidence:[{kind:"explicit-annotation",detail:"tag",confidence:1}]},
    {domainId:proposals[1].candidateId,evidence:[{kind:"path-pattern",detail:"file",confidence:0.5}]}];
  const action=analyzeCodeAssignment(symbol,candidates,null,"snapshot",a.transaction.transactionHash);
  const b=await applyGateB({...options,codeRevision:"rev",expectedHead:a.transaction.transactionHash,actions:[action]});
  const drift=classifyDomainDrift({domainId:proposals[0].candidateId,clauseIds:["clause:two"],symbolIds:[symbol.symbolId],
    expectedSymbolIds:[symbol.symbolId],overlapDomainIds:[proposals[1].candidateId]});
  const changes=proposeSemanticDomainChanges(drift,{sourceRevision:"rev",analysisSnapshotId:"snapshot",expectedHead:b.transaction.transactionHash});
  const outputFile=join(domainRoot,"change.md");
  const c=await applyGateC({...options,workflowRoot:dir,expectedHead:b.transaction.transactionHash,kind:"merge",proposals:changes,
    okfWrites:[{path:outputFile,content:"A\rB\r\n",expectedContentHash:null}],operations:[{op:"remove-edge",id:"domain-uses-code:"+proposals[1].candidateId+"->"+symbol.symbolId}]});
  const bytes=await readFile(knowledgeLogPath,"utf8");
  const view=buildDomainOrganizationView(replayKnowledgeLog(bytes));
  const duplicate=await diagnostic(()=>applyGateB({...options,codeRevision:"rev",expectedHead:c.transaction.transactionHash,
    actions:[{...action,expectedHead:c.transaction.transactionHash}]}));
  return {proposals,okf,action,changes,view,bytes,duplicate,change:await readFile(outputFile,"utf8")};
}

async function captureMigration() {
  const repo=join(root,"legacy");
  const writeRoot=join(repo,"spec");
  const data=join(writeRoot,"data");
  const knowledgeLogPath=join(data,"domain-map","demo.knowledge.jsonl");
  const domain={name:"課金",description:"料金",presetRules:[],templateRules:[]};
  const inputs={
    ".anatomia/domains/one.json":JSON.stringify(domain),
    "spec/data/ontology/set.json":JSON.stringify([domain]),
    "spec/data/local.taxonomy.json":JSON.stringify({version:1,project:"demo",iterations:1,domains:[{name:"other",description:"other",modules:[]}]}),
    "spec/data/local.screens.json":JSON.stringify({summary:{},screens:[]}),
    "spec/data/local.scenes.json":JSON.stringify({scenes:[{id:"old",label:"新しいシーン",domains:["ui"]}]})
  };
  await mkdir(join(repo,".anatomia","domains"),{recursive:true});
  await mkdir(join(data,"ontology"),{recursive:true});
  for(const [path,bytes] of Object.entries(inputs))await writeFile(join(repo,path),bytes);
  const options={project:{id:"demo",name:"local",rootPath:repo,knowledgeWriteRoot:writeRoot},writeRoot,knowledgeLogPath,
    sceneManifest:{scenes:[{id:"scene:demo/item",aliases:["old"],referenceKeys:[],label:"Item"}]},sceneManifestStaleReasons:[]};
  const plan=await planLegacyKnowledgeMigration({...options,state:replayKnowledgeLog("")});
  assert(plan.canApply);
  const request={confirmApply:true,expectedSourceFingerprint:plan.sourceFingerprint,expectedHead:null};
  const result=await applyLegacyKnowledgeMigration({...options,request});
  const bytes=await readFile(knowledgeLogPath,"utf8");
  const next=await planLegacyKnowledgeMigration({...options,state:replayKnowledgeLog(bytes)});
  const conflict=await diagnostic(()=>applyLegacyKnowledgeMigration({...options,request}));
  return {inputs,plan,result,bytes,next,conflict};
}

async function captureTask() {
  const local={...project,rootPath:join(root,"task"),knowledgeWriteRoot:join(root,"task","spec")};
  const task={id:"task/1",status:"open"};
  const source={project:local,fingerprint:async()=>"stamp"};
  const proposal={proposalId:"refactoring-proposal:demo/f",rule:"misfit",action:"move",targets:[{stableId:"a",file:"src/a.ts",line:2}],
    evidence:{metric:"weight",value:4,threshold:3,detail:"move"},impactRadius:{codeSymbols:1,modules:1,domains:1}};
  let calls=0;
  const service=new RefactoringTaskService(source,{issue:async()=>{calls++;return task;}});
  await service.issue(proposal);
  await service.issue(proposal);
  assert.equal(calls,1);
  return await readFile(join(local.knowledgeWriteRoot,"data","domain-map","demo.knowledge.jsonl"),"utf8");
}

async function captureProgram() {
  const repoPath=join(root,"sample");
  const configPath=join(repoPath,".anatomia","layers.json");
  await mkdir(join(repoPath,".anatomia"),{recursive:true});
  const raw={layers:[{glob:"src/**",layer:"domain"},{glob:"data/*",layer:"infrastructure"}],mergeCouplingThreshold:0.5,
    order:["infrastructure","domain"],allow:{domain:["infrastructure"],infrastructure:[]}};
  await writeFile(configPath,JSON.stringify(raw));
  const config=await loadProgramDomainConfig(repoPath);
  const modules=["src/a","src/b","misc","lib"].map((id,i)=>({
    id,kind:"dir",label:id.split("/").at(-1),anchors:["s"+i],files:[id+"/f.ts"]}));
  const symbols=modules.map(m=>({id:m.anchors[0],moduleId:m.id,path:m.files[0]}));
  const coupling=new Map([["src/a\0src/b",1]]);
  const graph=deriveProgramDomains({projectId:"demo",sourceRevision:"rev",modules,symbols,config,coupling});
  await writeFile(configPath,JSON.stringify({...raw,allow:{domain:["infrastructure"],infrastructure:["domain"]}}));
  const cycle=await diagnostic(()=>loadProgramDomainConfig(repoPath));
  const functions=modules.map(m=>({id:m.anchors[0],name:"f",signature:"f()",signatureShape:"f()",sourceRange:{filePath:join(repoPath,m.files[0]),start:{line:1,column:0},end:{line:3,column:0}}}));
  const {repoPath:ignored,...diagnosis}=await diagnoseProgramDomains({repoPath,functions,config});
  const rejected=[];
  for (const text of ["","{","null","\uFEFF{}","[]","{\"layers\":[null]}","{\"layers\":[1]}","{\"layers\":[],\"mergeCouplingThreshold\":-1}",
    "{\"layers\":[],\"mergeCouplingThreshold\":0,\"order\":[\"\"]}","{\"layers\":[],\"mergeCouplingThreshold\":0,\"allow\":null}",
    "{\"layers\":[],\"mergeCouplingThreshold\":0,\"allow\":{\"a\":1}}"]) {
    await writeFile(configPath,text);
    rejected.push({text,message:await diagnostic(()=>loadProgramDomainConfig(repoPath))});
  }
  return {raw,graph,cycle,rejected,diagnosis};
}

async function captureWorkflow() {
  const repoRoot=join(root,"workflow");
  const ontologyDir=join(repoRoot,"spec","domains");
  const specClauses=[{id:"c1",heading:"Orders / Edit",sourceFile:"spec/orders.md",text:"Edit   an order."}];
  const inputs={specClauses,filePaths:["src/order/a.ts","src/order/b.ts","README"]};
  const reply=JSON.stringify([{name:"Orders",description:"Edit orders",pathPatterns:["src/order/"],specRefs:["c1"],mechanics:[],rationale:"spec"}]);
  const cache={get:async()=>undefined,set:async(key,value)=>{cache.key=key;cache.value=value;}};
  const drafts=await synthesizeDomainDrafts(inputs,async()=>reply,cache);
  const draftKey=cache.key;
  const approved=await applyGateAApproval({repoRoot,ontologyDir,expectedSnapshotId:"baseline",drafts,computeSnapshot:async()=>"baseline"});
  const group={groupId:"g",moduleId:"src/ui",kind:"dir",label:"ui",size:1,functionCount:1,cohesion:0.625,
    functions:[{anchor:"anchor",name:"show",signature:"show()",signatureShape:"show()",file:"src/ui/page.ts",line:2,endLine:7,reason:"unassigned-domain"}]};
  const investigation={snapshotId:"analysis",candidateGroups:[group]};
  const orphanReply=JSON.stringify({name:"Screens",description:"Show data",responsibilities:["Show"],specRefs:["unknown","c1"],rationale:"group"});
  const [proposal]=await synthesizeOrphanDomainProposals(investigation,specClauses,async()=>orphanReply,{cache});
  const accepted={...proposal,humanSupplement:" verified "};
  const latest=await approveAndApplyOrphanDomains({repoRoot,ontologyDir,analysisSnapshotId:"analysis",proposals:[accepted],
    loadCurrentEvidence:async()=>({analysisSnapshotId:"analysis",specSnapshotId:proposal.specSnapshotId,candidateGroups:[group]})});
  return {prompt:assembleDraftPrompt(inputs),seeds:seedDraftsFromStructure(inputs),reply,drafts,draftKey,file:domainFileName("Orders"),
    editable:draftToEditableDef(drafts[0]),approved:approved.gate,orphanPrompt:assembleOrphanProposalPrompt(group,specClauses),orphanReply,proposal,
    orphanKey:cache.key,markdown:renderApprovedDomainSpec(accepted),refreshed:latest.gate};
}

async function captureDomains() {
  const domain = {id:"domain:demo/料金 1",name:"Original",purpose:"Before",responsibilities:[],
    boundary:{inScope:["料金"],outOfScope:[]},assignable:true,uxCritical:true,aliases:[],
    revision:{sourceRevision:"rev",contentFingerprint:"digest"}};
  const parent = {...domain,id:"domain:demo/parent",assignable:false};
  const hierarchy = [{childId:domain.id,parentId:parent.id}];
  const patch = {name:"Cafe\u0301",purpose:"First\r\nSecond\rThird",responsibilities:['"見積"', "Cafe\u0301"],uxCritical:false};
  const edited = editDomain(domain,patch);
  const content = renderDomainOkf(edited,hierarchy,"Demo");
  const domains=[edited,parent];
  validateDomainHierarchy(domains,hierarchy,[domain.id]);
  const errors=[];
  for (const action of [()=>editDomain(domain,{id:"wrong"}),
      ()=>validateDomainHierarchy(domains,hierarchy,[parent.id]),
      ()=>validateDomainHierarchy(domains,hierarchy,["missing"]),
      ()=>validateDomainHierarchy(domains,[...hierarchy,{childId:parent.id,parentId:domain.id}])]){
    errors.push(await diagnostic(action));
  }
  const known=new Set([domain.id]);
  const samples=[{domainId:" "+domain.id+" ",note:" 修正 ",reviewRef:" Ref ",kind:"description"},
    {domainId:null,note:"  clarify  ",reviewRef:"R2"},{domainId:123},{domainId:"missing"},{},
    {note:"x"},{note:"x",reviewRef:"Ref",kind:"bad"}];
  const validation=samples.map(value=>validateReviewNote(value,known));
  const context={analysisSnapshotId:"snapshot",sourceRevision:"rev",expectedHead:null};
  const proposals=proposeFromReviewNotes(validation.filter(r=>r.ok).map(r=>r.input),context);
  return {domain,patch,edited,content,digest:contentHash(content),binary:contentHash(Uint8Array.of(0,255,1)),
    file:domainOkfFileName(domain.id),errors,samples,validation,proposals};
}

try {
  const result = {};
  result.domains=await captureDomains();
  const paths = sceneKnowledgePaths(project);
  await mkdir(paths.generatedRoot,{recursive:true});
  await mkdir(join(paths.writeRoot,"data/domain-map"),{recursive:true});
  result.fingerprint=await computeFingerprint(root,{excludeDirs:[join(paths.writeRoot,"data")]});
  result.config=await computeEntryPointConfigRevision(root);
  result.entry=await captureEntries();
  result.scene=await captureScenes();
  const screens=scenesFromScreenGraph(screenGraph());
  await saveScenes(root,"demo",[...screens].reverse());
  result.manual={screens,loaded:await loadScenes(root,"demo"),bytes:await readFile(scenesPath(root,"demo"),"utf8")};
  result.sync={entry:await captureSync("entry"),scene:await captureSync("scene")};
  result.reach=await captureReach();
  result.approvals=await captureApprovals();
  result.migration=await captureMigration();
  result.task=await captureTask();
  result.program=await captureProgram();
  result.workflow=await captureWorkflow();
  const text=JSON.stringify(result,null,2)+"\n";
  assert(!text.includes(root));
  if(check)assert.equal(await readFile(output,"utf8"),text);
  else {
    await mkdir(new URL(".",output),{recursive:true});
    await writeFile(output,text);
  }
  console.log(check?"checked":"generated","derive.json",Buffer.byteLength(text));
} finally {
  await rm(root,{recursive:true,force:true});
}
