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
import {scenesFromScreenGraph} from "../../../dist/scenes/from-screens.js";
import {saveScenes, loadScenes, scenesPath} from "../../../dist/scenes/store.js";

import {contentHash, domainOkfFileName, renderDomainOkf} from "../../../dist/knowledge/domain/domain-okf.js";
import {editDomain, validateDomainHierarchy} from "../../../dist/knowledge/domain/hierarchy.js";
import {validateReviewNote, proposeFromReviewNotes} from "../../../dist/knowledge/domain/review-notes.js";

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
