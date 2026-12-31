// Node 22 is the oracle for the overview, the graph slices and the files of a prepared cache.
import { createHash } from "node:crypto";
import { mkdir, mkdtemp, readFile, readdir, rm, unlink, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { buildGraphOverview, buildGraphSlices } from "../../../dist/web-cache/graph-split.js";
import { readWebGraphSlice, readWebManifest, readWebView, writeWebCache } from "../../../dist/web-cache/store.js";

const out = fileURLToPath(new URL("../../../native/tests/golden/03/web-cache/graph.json", import.meta.url));
const check = process.argv.includes("--check");
const sha256 = value => createHash("sha256").update(value).digest("hex");

// The test expands the same rows: nodes are [id, group] and edges are [from, to, count?, label?].
const color = { background: "#58a6ff", border: "#30363d", highlight: { background: "#ffffff", border: "#58a6ff" } };
const node = ([id, group]) => ({ id, label: id, title: id + "\ntitle", group, color, size: 10, font: { color: "#e1e4e8", size: 11 },
  _meta: { name: id, kind: "function", file: group + "/f.ts", line: 1, domain: "d", coupling: 2, cyclomatic: 1, fanIn: 1, fanOut: 1,
    domainOverlap: 0, crossDomainDepth: 0, memberAnchors: [id], memberCount: 1, lifecycle: null, lifecyclePhase: null, lifecycleEvents: [] } });
const edge = ([from, to, count, label = "calls"]) => ({ from, to, label, arrows: "to", font: { size: 8, color: "#6e7681", strokeWidth: 0 },
  color: { color: "#58a6ff", opacity: 0.5 }, width: 1.5, ...(count ? { memberEdgeCount: count } : {}) });
const summary = (nodes, edges) => ({ title: "demo", fileCount: 3, funcCount: nodes.length, nodeCount: nodes.length, edgeCount: edges.length,
  groupCount: 2, unresolvedCount: 4, viewMode: "function" });
const view = ({ nodes, edges }) => ({ nodes: nodes.map(node), edges: edges.map(edge), groups: [], groupColors: {}, legend: [], summary: summary(nodes, edges) });
const vis = input => ({ ...view(input.function), unresolved: [], defaultView: input.defaultView, views: { class: view(input.class) } });

const hub = Array.from({ length: 14 }, (_, i) => `g${i}`);
const small = {
  defaultView: "class",
  function: {
    nodes: [["a1", "src/会計"], ["a2", "src/会計"], ["b1", "src/b"], ["b2", "src/b"], ["c1", "z"], ["blank", ""], ["😀", "～"], ["～", "😀"]],
    edges: [["a1", "a2"], ["a1", "b1"], ["a1", "b1"], ["a1", "b2"], ["b1", "a1"], ["b2", "c1", 3], ["c1", "c1"], ["c1", "a2"],
      ["blank", "a1"], ["a1", "blank"], ["gone", "a1"], ["a1", "gone"], ["😀", "～"], ["～", "😀"], ["😀", "a1"]],
  },
  class: { nodes: [["class:A", "src/会計"], ["class:B", "only-class"]], edges: [["class:A", "class:B", 7, "calls ×7"], ["class:B", "class:A", 1]] },
};
// More than ten connections leave one group, with ties in count.
const fan = {
  defaultView: "function",
  function: {
    nodes: hub.flatMap(g => [[g + "-x", g], [g + "-y", g]]),
    edges: hub.flatMap((g, i) => [["g3-x", g + "-x"], ["g3-y", g + "-y"], [g + "-x", hub[(i * 5) % 14] + "-y"], ...(i % 3 ? [["g3-x", g + "-y"]] : [])]),
  },
  class: { nodes: [], edges: [] },
};
// Beyond every cap. The test draws the same numbers from the same generator.
function large({ nodes, groups, edges, seed }) {
  let state = seed;
  const next = limit => {
    state ^= state << 13; state ^= state >>> 17; state ^= state << 5; state >>>= 0;
    return state % limit;
  };
  return {
    defaultView: "function",
    function: {
      nodes: Array.from({ length: nodes }, (_, i) => ["n" + i, "g" + (i % 3 ? next(groups) : 0)]),
      edges: Array.from({ length: edges }, () => ["n" + next(nodes), "n" + (next(4) ? next(nodes) : 3 * next(300)), next(5)]),
    },
    class: { nodes: [], edges: [] },
  };
}
const sizes = [{ nodes: 15000, groups: 160, edges: 60000, seed: 7 }, { nodes: 900, groups: 3, edges: 90000, seed: 11 },
  { nodes: 9000, groups: 1600, edges: 60000, seed: 13 }];

const stamp = "2026-01-02T03:04:05.000Z";
const bundle = {
  "domain-view": { views: [1, 2], graphByDomain: { b: 1, 10: 2, 9: 3, "01": 4 } }, "business-domain-view": { domains: [{}] },
  "program-domain-view": { layers: [{}, {}] }, "scene-view": { scenes: [] }, "entrypoint-view": { entries: [1, 2, 3] },
  "access-patterns": [1], hotspots: [], "spec-links": [1, 2], domains: null, "scene-modules": { scenes: [1], hasScenes: true },
  "search-corpus": { entries: ["日本語 \u2028 😀"] }, "domain-map": { records: [1, 2, 3, 4] },
};

async function tree(dir) {
  const files = {};
  for (const name of (await readdir(dir, { recursive: true })).sort()) {
    if (name.endsWith(".json")) files[name.replaceAll("\\", "/")] = await readFile(join(dir, name), "utf8");
  }
  return files;
}

async function dump(root) {
  const cases = [small, fan].map(input => ({ input, overview: buildGraphOverview(vis(input)), slices: buildGraphSlices(vis(input)) }));
  const capped = sizes.map(size => {
    const data = vis(large(size)), slices = buildGraphSlices(data), overview = buildGraphOverview(data);
    return { size, overview: sha256(JSON.stringify(overview)), kept: overview.overview.edges.length, pruned: overview.prunedEdgeCount,
      slices: Object.values(slices.function).slice(0, 170)
        .map(slice => [slice.key, slice.nodes.length, slice.edges.length, slice.prunedNodeCount, slice.prunedEdgeCount, sha256(JSON.stringify(slice))]) };
  });
  const cache = join(root, "cache"), web = join(cache, "web");
  const graph = buildGraphOverview(vis(small)), slices = buildGraphSlices(vis(small));
  // The second run must drop the groups that only the first one had.
  await writeWebCache(cache, "demo", "old", { ...bundle, graph: { nodes: [1, 2] } }, stamp, buildGraphSlices(vis(fan)));
  const first = JSON.parse(await readFile(join(web, "manifest.json"), "utf8")).counts;
  await writeWebCache(cache, "demo", "f".repeat(64), { ...bundle, graph }, stamp, slices);
  const files = await tree(web);
  const key = Object.keys(slices.function)[0], slice = `graph-slices/function/${key}.json`;
  const reads = [];
  const read = async () => ({ manifest: await readWebManifest(cache), view: await readWebView(cache, "domains"),
    slice: (await readWebGraphSlice(cache, "function", key.toUpperCase())) !== null });
  reads.push(await read());
  for (const [file, text] of [["manifest.json", null], ["manifest.json", "null"], ["manifest.json", "{\"version\":5}"], ["manifest.json", "[6]"],
    ["domains.json", "{"], ["domains.json", "{\"version\":6,\"2\":1,\"1\":2}"], ["domains.json", "\ufeff{\"version\":6}"], [slice, null], [slice, "{\"version\":\"6\"}"]]) {
    if (text === null) await unlink(join(web, file));
    else await writeFile(join(web, file), text);
    reads.push({ file, text, ...await read() });
    await writeFile(join(web, file), files[file]);
  }
  const keys = [];
  for (const candidate of ["../../manifest", "", key + "0", key.slice(1) + "g"]) keys.push([candidate, await readWebGraphSlice(cache, "function", candidate)]);
  const sparse = join(root, "sparse");
  await writeWebCache(sparse, "demo", "f", { "domain-map": { records: [] } }, stamp);
  return { cases, capped, store: { bundle, first, files, reads, keys, sparse: await tree(join(sparse, "web")) } };
}

const scratch = await mkdtemp(join(tmpdir(), "anatomia-web-cache-"));
try {
  const bytes = JSON.stringify(await dump(scratch), null, 1) + "\n";
  if (check) {
    if (await readFile(out, "utf8") !== bytes) throw new Error("Golden differs: " + out);
  } else {
    await mkdir(dirname(out), { recursive: true });
    await writeFile(out, bytes);
  }
} finally {
  await rm(scratch, { recursive: true, force: true });
}
