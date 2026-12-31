// Node 22 is the sole oracle. Use the installed dist/ and the two frozen analysis contexts.
import { mkdirSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { encodeEvent, decodeEvent } from "../../../dist/dynamic/protocol.js";

const args = process.argv.slice(2);
if (process.versions.node.split(".")[0] !== "22" || args.length > 1 || (args.length && args[0] !== "--check")) {
  throw new Error("usage: Node 22 scripts/native/dump/07-trace.mjs [--check]");
}
const root = resolve(import.meta.dirname, "../../..");
const golden = join(root, "native/tests/golden");
function output(name, data) {
  const path = join(golden, "07", name);
  const bytes = Buffer.from(JSON.stringify(data) + "\n");
  if (args.length) {
    if (!readFileSync(path).equals(bytes)) throw new Error("Node mismatch in " + name);
  } else {
    mkdirSync(join(golden, "07"), {recursive: true});
    writeFileSync(path, bytes);
  }
  console.log(name, bytes.length, "bytes");
}

const corpus = join(root, "native/fuzz/dynamic/corpus/trace_event");
const wire = readdirSync(corpus).sort().map(name => readFileSync(join(corpus, name)));
wire.push(...["false", "1e+28", "1.0200", " \n", "\ufeff\ufeff{}", '{"z":0,"10":1,"0":2,"x":3}', '{"type":"frame_begin"}'].map(s => Buffer.from(s)));
const tags = ["frame_begin", "frame_end", "zone_enter", "zone_exit"];
output("protocol.json", wire.map(bytes => {
  const input = Array.from(bytes);
  let event;
  try {
    event = decodeEvent(bytes);
  } catch (error) {
    if (!(error instanceof SyntaxError)) throw error;
    return {input, output: null};
  }
  const tag = tags.indexOf(event?.type);
  const identity = tag < 2 ? "frameId" : "anchorId";
  const typed = tag >= 0 && Object.keys(event).join(",") === ["type",identity,"timestampUs"].join(",")
    && typeof event[identity] === (tag < 2 ? "number" : "string") && typeof event.timestampUs === "number";
  return {input, output: Buffer.from(encodeEvent(event)).toString("utf8"), variant: typed ? tag : tags.length};
}));

import { generateCppHeader, generateCppPatches, generateFrameMarkerPatches, detectMainLoopCandidates } from "../../../dist/dynamic/inject-cpp.js";
import { generateCSharpStub, generateCSharpPatches } from "../../../dist/dynamic/inject-csharp.js";
import { cardsFromDomains, parseTraceJsonl, decodeStitchedFrames, sceneModelFromTraceFile } from "../../../dist/dynamic/record/ingest.js";
import { processEvents } from "../../../dist/dynamic/ringbuffer.js";
import { frameSignature, domainSetJaccard } from "../../../dist/dynamic/phase/signature.js";
import { buildActiveOverlay } from "../../../dist/dynamic/viz/active.js";
import { buildTimeline } from "../../../dist/dynamic/viz/timeline.js";
import { buildWhere } from "../../../dist/dynamic/viz/where.js";

const loop = {
  id:"runner", name:"main", sourceRange: { filePath:"loop.cpp", start:{line:3}, end:{line:11} },
  bodyAst: { childCount:1, child:() => ({ type:"while_statement", childForFieldName:() =>
    ({startPosition:{row:5},endPosition:{row:9}}) }) }
};
const candidates = detectMainLoopCandidates([loop,{...loop, bodyAst:null}]);
output("runtime.json", {
  enabled: generateCppHeader(true), disabled: generateCppHeader(false),
  csharp: generateCSharpStub(true), csharpOff: generateCSharpStub(false),
  markers:generateFrameMarkerPatches(candidates), candidates
});

for (const project of ["market", "recovery"]) {
  const context = JSON.parse(readFileSync(join(golden, "context", project+".json")));
  const nodes = context.graph.nodes.map(([,node]) => node);
  const [a,b] = nodes.map(n => n.id);
  const zones = context.functions.filter(fn=>fn.id).map(fn=>({
    filePath:fn.sourceRange.filePath, line:fn.sourceRange.start.line+1, anchorId:fn.id, name:fn.name
  }));
  const frame = (type, frameId, timestampUs) => ({type,frameId,timestampUs});
  const zone = (type, anchorId, timestampUs) => ({type,anchorId,timestampUs});
  const lines = [
    null, [], {}, {type:"ignored"}, zone("zone_enter","orphan",0), frame("frame_begin",0,0),
    frame("frame_begin",1,0.25), zone("zone_enter",a,1), zone("zone_enter",b,2), zone("zone_enter",a,3),
    {extra:1,...zone("zone_exit",a,4.75)},zone("zone_exit","orphan",5), zone("zone_exit",a,6),
    frame("frame_end",9,7), frame("frame_end",1,8),
    frame("frame_begin",2,10),zone("zone_enter","🚀/unknown",11),frame("frame_end",2,14),
    frame("frame_begin",3,15), frame("frame_end",3,16)
  ];
  const text = "\uFEFF \r\njunk\n" + lines.map(item=>JSON.stringify(item)).join("\r\n　") + '\n{"type":';
  const domains = [...(context.domains ?? []), {domain:"policy",role:"policy",implementors:[a]},
    {domain:"試験",implementors:[b]},{domain:"空",implementors:[]}];
  const cards = cardsFromDomains(domains);
  const events = parseTraceJsonl(text);
  const replay = decodeStitchedFrames(events, cards);
  const frames = replay.map(entry => entry.stitched);
  output("trace-"+project+".json", {
    text, cpp:generateCppPatches(zones), cs:generateCSharpPatches(zones),
    cards, events, decoded: processEvents(events), replay,
    scenes:sceneModelFromTraceFile(text,domains).scenes(),
    timeline: buildTimeline(frames), recent:buildTimeline(frames,2),
    signatures:frames.map(frame=>frameSignature(frame)),
    limited:frames.map(frame=>frameSignature(frame,{topK:1,useHotDomain:false})),
    overlap:domainSetJaccard(frames[0].activeDomains,frames[1].activeDomains),
    overlays:replay.map(entry=>buildActiveOverlay(entry.activeZoneSet,nodes)),
    cursors:replay.map(entry=>buildWhere(entry.stitched.frameId,entry.activeZoneSet,cards,"phase:🚀1234567890"))
  });
}
