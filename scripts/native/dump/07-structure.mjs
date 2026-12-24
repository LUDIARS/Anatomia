// Restore the original 42 files inside a disposable repository before the detectors read them.
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { restoreFixtures } from "../analysis.mjs";
import { InMemoryCodeGraph } from "../../../dist/graph/in-memory.js";
import { detectScreens, scanForScreens } from "../../../dist/screens/detect.js";
import { detectAccessPatterns, scanForPatterns } from "../../../dist/patterns/detect.js";
import { resolveUnityLifecycleFunctions } from "../../../dist/frameworks/unity/lifecycle.js";
import { evaluateModulesFromGraph } from "../../../dist/modules/evaluate.js";
import { integralSearch } from "../../../dist/integral/search.js";
import { assembleJudgePrompt, parseScopeDecision } from "../../../dist/integral/agent.js";
import { integralCacheKey } from "../../../dist/integral/cache.js";
import { createSceneModel } from "../../../dist/integral/scene.js";
import { detectEntryPoints, buildEntryPointManifest } from "../../../dist/entrypoints/detect.js";
import { buildColoring } from "../../../dist/entrypoints/coloring.js";
import { nearestEntriesFor } from "../../../dist/entrypoints/context.js";
import { deriveEntryPointGraph } from "../../../dist/entrypoints/derive.js";
import { computeMetrics } from "../../../dist/supply/metrics.js";
import { buildVisData, groupFor } from "../../../dist/adapters/web/vis-data.js";
import { buildEntryPointVisData } from "../../../dist/adapters/web/entrypoint-vis.js";
import { exportGraphHtml } from "../../../dist/adapters/web/export.js";
import { SymbolIndex } from "../../../dist/entrypoints/symbols.js";
import { normalizeEntryPointConfig } from "../../../dist/entrypoints/config.js";
import { detectMainLoopCandidates, generateFrameMarkerPatches } from "../../../dist/dynamic/inject-cpp.js";

const args = process.argv.slice(2);
if (process.versions.node.split(".")[0] !== "22" || args.length > 1 || (args.length && args[0] !== "--check")) {
  throw new Error("usage: Node 22 scripts/native/dump/07-structure.mjs [--check]");
}
const golden = resolve(import.meta.dirname, "../../../native/tests/golden");
function output(name, data) {
  const path = join(golden, "07", name);
  const bytes = Buffer.from(JSON.stringify(data, (_, item) => item instanceof Map || item instanceof Set ? [...item] : item) + "\n");
  if (args.length) {
    if (!readFileSync(path).equals(bytes)) throw new Error("Node mismatch in " + name);
  } else {
    mkdirSync(join(golden, "07"), { recursive: true });
    writeFileSync(path, bytes);
  }
  console.log(name, bytes.length, "bytes");
}

function load(name) {
  const ctx = JSON.parse(readFileSync(join(golden, "context", name+".json")));
  const graph = ctx.graph;
  for (const key of ["nodes","adjacency","reverseAdjacency"]) graph[key] = new Map(graph[key]);
  const registry = graph.typeRegistry;
  if (registry) {
    for (const key of ["methods","fields","getters"]) {
      registry[key] = new Map(registry[key].map(([type, members]) => [type, new Map(members)]));
    }
    registry.known = new Set(registry.known);
    registry.bases = new Map(registry.bases);
    registry.freeReturns = new Map(registry.freeReturns.map(([name, types]) => [name, new Set(types)]));
  }
  ctx.graph = new InMemoryCodeGraph(graph);
  return ctx;
}

async function searchExamples(ctx) {
  const [first] = await ctx.graph.allNodes();
  const owner = ctx.domains?.[0]?.domain ?? "missing";
  const scenes = createSceneModel([{id:"scene-A",label:"fixture",domains:[owner,"missing"]}]);
  const queries = [
    {entry:{ref:first.id,scope:"function"}},
    {entry:{ref:first.name,scope:"function"},range:{maxHops:0,maxNodes:2,climb:"function"}},
    {entry:{ref:owner,scope:"domain"},range:{maxNodes:3,climb:"scene"}},
    {entry:{ref:"scene-A",scope:"scene"},graph:{knownScenes:["scene-A"]}},
    {entry:{ref:first.sourceRange.filePath+":"+first.sourceRange.start.line,scope:"function"},
     graph:{seedAnchors:["does-not-exist",first.id]},range:{budgetMs:-1,climb:"module"}},
  ];
  const examples = [];
  for (const query of queries) {
    const result = await integralSearch(ctx, query, scenes);
    const prompt = assembleJudgePrompt(query, result);
    const key = integralCacheKey(prompt,"fixture","recorded","2");
    const replies = ["", "bad {", "prose "+JSON.stringify({sufficientScope:"domain",keepAnchors:[first.id,"bogus"],
      keepDomains:[owner],confidence:"1.5",reason:"recorded",answer:"ok"})+" end"];
    const decisions = replies.map(reply => parseScopeDecision(reply, result));
    const {elapsedMs, ...stable} = result;
    examples.push({result:stable, prompt, key, replies, decisions});
  }
  return examples;
}

async function record(name) {
  const ctx = load(name);
  const screens = await detectScreens(ctx);
  const patterns = await detectAccessPatterns(ctx);
  const lifecycle = resolveUnityLifecycleFunctions(ctx);
  const modules = {};
  for (const kind of ["dir","class"]) {
    modules[kind] = (await evaluateModulesFromGraph(ctx.graph,ctx.functions,kind)).evaluation;
  }
  output("modules-"+name+".json",modules);
  output("integral-"+name+".json",await searchExamples(ctx));
  const manifest = await detectEntryPoints(ctx);
  const coloring = buildColoring(ctx);
  const graph = await deriveEntryPointGraph({projectId:"local",sourceRevision:"local",context:ctx,manifest,coloring});
  const membership = new Map((ctx.domains ?? []).map(d => [d.domain,d.implementors]));
  const metrics = await computeMetrics(ctx.graph,membership);
  const roots = normalizeEntryPointConfig({include:[{namePattern:".+",class:"explicit"}],traversal:{maxDepth:1}});
  const explicit = await detectEntryPoints(ctx,{config:roots});
  const rooted = await deriveEntryPointGraph({projectId:"local",sourceRevision:"local",context:ctx,manifest:explicit,coloring});
  const rootedView = buildEntryPointVisData(rooted,name);
  const directory = join("native/tests/fixtures",name,".anatomia");
  mkdirSync(directory);
  const configFile = join(directory, "entrypoints.json");
  writeFileSync(configFile, JSON.stringify(roots), {flag:"wx"});
  const nearest = [];
  for (const node of rooted.nodes) {
    for (const limit of [3,1,-1]) {
      nearest.push({anchor:node.anchor,limit,result:await nearestEntriesFor(ctx,node.anchor,limit)});
    }
  }
  rmSync(configFile);
  output("structure-"+name+".json",{screens,patterns,lifecycle,manifest,coloring,graph,metrics,explicit,rooted,rootedView,nearest});
  const title = name+' — 画面 🚀 & <A> "</ScRiPt>"';
  const views = {graph:await buildVisData(ctx,title),entrypoints:buildEntryPointVisData(graph,title)};
  for (const mode of ["graph","entrypoints"]) {
    const html = await exportGraphHtml(ctx, {mode,title});
    output("export-"+mode+"-"+name+".json",{title,view:views[mode],html});
  }
}

const scratch = mkdtempSync(join(tmpdir(),"anatomia-structure-"));
const cwd = process.cwd();
try {
  const repo = join(scratch,"repo");
  restoreFixtures(repo);
  process.chdir(repo);
  for (const name of ["market","recovery"]) await record(name);
} finally {
  process.chdir(cwd);
  rmSync(scratch,{recursive:true,force:true});
}


function recordScans() {
  const repoPath = "/fixture";
  const sources = new Map([
    ["app/page.tsx", "import { CartView as Basket } from '../ui/CartView';\nexport default function ShopPage() { return <Basket/>; }\nrouter.push('/cart');"],
    ["ui/CartView.tsx", "export function CartView() { return <div/>; }"],
    ["app/cart/page.tsx", "export default function CartPage() { return <CartView/>; }"],
    ["Game.cs", "class PauseMenu : MonoBehaviour {\n public void Go() { SceneManager.LoadScene(\"Play\"); }\n}"],
    ["native/Hud.cpp", "class ScorePanel { };"],
    ["main.ts", "function main() {}\n// @anatomia-entry\nfunction handle() {}\napp.get('/shop', handle);\nclient.on('ready', handle);\nsetTimeout(handle, 50);\nif (cmd === 'shop') return handle();"],
    ["ServiceLocator.cs", "class Registry { public static Registry Instance { get; } }\nclass ServiceLocator { public T Resolve<T>(); }\nclass ShopFacade {}\nclass AuthApiClient {}\nclass Consumer {\n void Use(IAuth client) { Registry.Instance.Run(); ServiceLocator.Resolve<Foo>(); ShopFacade.Buy(); }\n}\ncontainer.Register<IAuth, AuthApiClient>();"],
    ["tests/spec.test.ts", "function ignored() {}\nsetInterval(ignored,10);"],
  ]);
  const files = Array.from(sources, ([path, text]) => ({path:repoPath+"/"+path, text}));
  const functions = [["ShopPage",0,1],["CartView",1,0],["CartPage",2,0],["Go",3,1],
                     ["main",5,0],["handle",5,2],["Use",6,5],["ignored",7,0],["World::Run",4,0]]
    .map(([name,index,line], i) => ({
      name, id:"id"+i, sourceRange:{filePath:files[index].path,start:{line},end:{line:line+1}},
    }));
  const domains = [{domain:"shop",implementors:["id0","id6"]},{domain:"advice",role:"policy",implementors:["id0"]}];
  const classFanOut = new Map([["Hub",{distinctCallees:12,calleeDomains:2,callerDomains:["shop"],file:"Hub.cs",line:9}]]);
  const screens = scanForScreens(files,functions,domains,repoPath);
  const patterns = scanForPatterns(files,functions,domains,repoPath,{classFanOut});
  const config = normalizeEntryPointConfig({include:[{namePattern:"^handle$",pathGlob:"*.ts"}], exclude:[{symbol:"Game.cs#Go"}]});
  const symbols = new SymbolIndex(repoPath,functions);
  const manifest = buildEntryPointManifest({repoPath,config,symbols,sources,files:[],screens});
  const loops = [undefined,"run"].map(hint => {
    const candidates = detectMainLoopCandidates(functions,hint);
    return {candidates, patches:generateFrameMarkerPatches(candidates)};
  });
  const groups = files.map(file => groupFor(file.path,repoPath));
  output("scan.json",{repoPath,files,functions,domains,classFanOut,screens,patterns,manifest,loops,groups});
}
recordScans();
