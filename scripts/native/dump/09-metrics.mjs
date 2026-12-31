// @spec feature: 決定的コード構造レビュー
// Run after npm run build. Expected rows always come from Node computeMetrics.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, resolve } from "node:path";
import { InMemoryCodeGraph } from "../../../dist/graph/in-memory.js";
import { computeMetrics } from "../../../dist/supply/metrics.js";
import { membershipOf } from "../../../dist/supply/verify-inputs.js";

assert.equal(process.versions.node.split(".")[0], "22");
const args = process.argv.slice(2);
assert.ok(!args.length || (args.length === 1 && args[0] === "--check"));
const root = resolve(import.meta.dirname, "../../../native/tests/golden");
const output = resolve(root, "09/metrics.json");

function query({ nodes, edges, adjacency, reverseAdjacency }) {
  return new InMemoryCodeGraph({
    nodes: new Map(nodes), edges,
    adjacency: new Map(adjacency), reverseAdjacency: new Map(reverseAdjacency),
  });
}

const contexts = [];
for (const name of ["market", "recovery"]) {
  const ctx = JSON.parse(readFileSync(resolve(root, "context", name + ".json"), "utf8"));
  const graph = query(ctx.graph);
  contexts.push({
    name,
    empty: await computeMetrics(graph, new Map()),
    detected: await computeMetrics(graph, membershipOf(ctx)),
  });
}

const samples = [];
async function sample(name, ids, links, owners, maxDepth) {
  const point = { line: 1, column: 0 };
  const sourceRange = { start: point, end: point, filePath: "metrics.ts" };
  // Leave both indexes empty to require the bulk edge sequence, including dangling edges.
  const graph = {
    nodes: ids.map(id => [id, { id, name: id, kind: "function", sourceRange }]),
    edges: links.map(([from, to, kind = "calls"]) => ({ from, to, kind })),
    adjacency: [], reverseAdjacency: [],
  };
  const domains = owners.map(([domain, implementors]) => ({ domain, implementors, violations: [], conforms: true }));
  const context = { repoPath: "metrics", files: [], functions: [], graph, domains };
  const expected = await computeMetrics(query(graph), membershipOf(context), maxDepth);
  samples.push({ name, context, maxDepth, expected });
}

await sample("empty", [], [], []);
await sample("degree", ["z", "y", "x", "isolated"], [
  ["x", "y"], ["x", "y"], ["x", "y", "writes"], ["z", "y", "reads"],
  ["z", "y", "depends"], ["x", "z", "implements"], ["z", "x", "overrides"],
  ["y", "z", "includes"], ["missing", "x", "writes"], ["z", "missing"],
], [["b", ["z", "y", "y"]], ["a", ["x", "y", "missing"]]]);
await sample("self", ["unknown", "owned"], [["unknown", "unknown"], ["owned", "owned"]],
  [["same", ["owned"]]]);
await sample("utf16", ["\ue000", "😀"], [["\ue000", "😀"], ["😀", "\ue000"]],
  [["b", ["\ue000"]], ["a", ["😀"]]]);
const cycle = [["a", "b"], ["a", "c"], ["b", "c"], ["c", "b"], ["c", "d"]];
await sample("first-b", ["d", "b", "c", "a"], cycle, []);
await sample("first-c", ["d", "b", "c", "a"], cycle.toReversed(), []);
const path = [["a", "b", "reads"], ["b", "c", "depends"], ["c", "d", "writes"], ["d", "e"]];
const owners = [["front", ["a", "b", "c"]], ["back", ["d", "e"]]];
for (const depth of [0, 1, 4]) {
  await sample("limit-" + depth, ["a", "b", "c", "d", "e"], path, owners, depth);
}
await sample("shared", ["c", "b", "a"], [["a", "b"], ["b", "a"], ["b", "c"]],
  [["left", ["a", "b"]], ["right", ["b", "c"]]]);

// Hash every row of a deep graph to keep the fixture small. Only the last edge crosses.
const count = 16384;
const ids = Array.from({ length: count }, (_, index) => String(index));
const chain = query({
  nodes: ids.map(id => [id, { id }]),
  edges: ids.slice(1).map((to, i) => ({ from: ids[i], to, kind: "calls" })),
});
const membership = new Map([["prefix", ids.slice(0, -1)]]);
const deep = { count };
for (const depth of [16, count]) {
  const rows = await computeMetrics(chain, membership, depth);
  deep[depth] = createHash("sha256").update(JSON.stringify(rows)).digest("hex");
}
const bytes = JSON.stringify({ contexts, samples, deep }) + "\n";
if (args.length) {
  assert.equal(readFileSync(output, "utf8"), bytes);
} else {
  mkdirSync(dirname(output), { recursive: true });
  writeFileSync(output, bytes);
}
console.log("metrics", contexts.length, "contexts", samples.length, "samples", count, "chain nodes");
