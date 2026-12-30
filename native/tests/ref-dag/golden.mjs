// Oracle only. Regeneration is explicit, normal tests compare without writing.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { assignAnchorId } from "../../../dist/dag/hash.js";
import { buildFileNode, buildRepoNode } from "../../../dist/dag/merkle.js";

function anchor(body, path) {
  const fn = { bodyAst: { parent: null } };
  return assignAnchorId(fn, body, path);
}
const file = ids => buildFileNode("f.cpp", ids.map(id => ({ name: "f", id }))).hash;
const repo = hashes => buildRepoNode(hashes.map(hash => ({ path: "f.cpp", hash }))).hash;
const a = anchor("λ\0x", "./src\\a.cpp/");
const b = anchor("body", "b.cpp");
const c = anchor("λ\0y", "src/a.cpp");
const first = file([b, a]);
const second = file([b]);
const changed = file([b, c]);
const cases = {
  anchor: a, normalized: anchor("λ\0x", "src/a.cpp"), other: b, edited: c,
  emptyFile: file([]), emptyRepo: repo([]), single: second,
  file: first, reversedFile: file([a, b]), duplicate: file([b, b]),
  short: file(["2222", "1111"]), extremes: file(["f".repeat(16), "0".repeat(16)]),
  many: file(Array(4097).fill(a)), changed,
  repo: repo([first, second]), reversedRepo: repo([second, first]),
  repeatedRepo: repo([first, first]), changedRepo: repo([changed, second]),
};
for (const [name, run, pattern] of [
  ["missingAnchor", () => file([a, null]), /has no AnchorId/],
  ["missingFile", () => repo([undefined, first]), /has no hash/],
]) {
  assert.throws(run, pattern);
  cases[name] = "missing";
}
const data = Object.entries(cases).map(([key, value]) => key + " " + value + "\n").join("");
if (process.argv[2] === "--emit") process.stdout.write(data);
else assert.equal(data, readFileSync(new URL("merkle.golden", import.meta.url), "utf8"));
