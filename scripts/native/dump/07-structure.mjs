// Restore the original 42 files inside a disposable repository before the detectors read them.
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { restoreFixtures } from "../analysis.mjs";
import { InMemoryCodeGraph } from "../../../dist/graph/in-memory.js";
import { detectScreens } from "../../../dist/screens/detect.js";
import { detectAccessPatterns } from "../../../dist/patterns/detect.js";
import { resolveUnityLifecycleFunctions } from "../../../dist/frameworks/unity/lifecycle.js";
import { evaluateModulesFromGraph } from "../../../dist/modules/evaluate.js";
import { integralSearch } from "../../../dist/integral/search.js";
import { assembleJudgePrompt, parseScopeDecision } from "../../../dist/integral/agent.js";
import { integralCacheKey } from "../../../dist/integral/cache.js";
import { createSceneModel } from "../../../dist/integral/scene.js";
import { detectEntryPoints } from "../../../dist/entrypoints/detect.js";
import { buildColoring } from "../../../dist/entrypoints/coloring.js";
import { deriveEntryPointGraph } from "../../../dist/entrypoints/derive.js";
import { buildVisData } from "../../../dist/adapters/web/vis-data.js";
import { buildEntryPointVisData } from "../../../dist/adapters/web/entrypoint-vis.js";
import { exportGraphHtml } from "../../../dist/adapters/web/export.js";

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
  output("structure-"+name+".json",{screens,patterns,lifecycle,manifest,coloring,graph});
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
