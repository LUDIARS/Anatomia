import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import test from "node:test";
import { hashFunction, assignAnchorId } from "../../../dist/dag/hash.js";
import { normalize } from "../../../dist/dag/normalize.js";
import { parse } from "../../../dist/dag/parser.js";
import { extractFunctions } from "../../../dist/dag/extract.js";

function compare(fn, body, location) {
  const id = assignAnchorId(fn, body, location);
  const output = execFileSync(process.env.ANCHOR_PROBE,
    [fn.signatureShape, location ?? fn.sourceRange.filePath],
    { input: body, encoding: "utf8" });
  assert.equal(output, [hashFunction(body), fn.structuralHash, id, ""].join("\n"));
  return id;
}

const vectors = [
  ["", ""], ["abc", "/"], ["abc", "\\"], ["abc", "//"],
  ["\0a\r\nb", "././a///"], ["λ🧬", ".\\日本語\\例.hpp\\"],
  ["|file||sig|", "a//b/../c"], ["e\u0301", "C:\\src\\a.cpp"],
  ["x".repeat(65537), undefined],
];
for (const [index, [body, location]] of vectors.entries()) {
  test(`Node hash and anchor vector ${index}`, () => {
    compare({ bodyAst: { parent: null }, sourceRange: { filePath: "fallback.cpp" } },
      body, location);
  });
}

test("CLI find reports the native anchor for a parsed C++ function", async (t) => {
  const repo = mkdtempSync(join(tmpdir(), "anatomia-anchor-"));
  t.after(() => rmSync(repo, { recursive: true, force: true }));
  const source = "int increment(int x) { return x + 1; }\n";
  const file = "sample.cpp";
  writeFileSync(join(repo, file), source);
  const tree = await parse(source, "cpp");
  t.after(() => tree.delete());
  const [fn] = extractFunctions(tree, source, file);
  const id = compare(fn, normalize(fn.bodyAst), file);
  const result = JSON.parse(execFileSync(process.execPath,
    ["bin/anatomia.mjs", "find", "increment", "--repo", repo, "--json"],
    { encoding: "utf8" }));
  assert.deepEqual(result.hits.map(hit => hit.anchor), [id]);
});
