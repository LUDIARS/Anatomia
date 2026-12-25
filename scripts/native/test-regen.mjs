// Independent readers for the shared wire formats. Run from the repository
// root with node --test scripts/native/test-regen.mjs after generating.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { createHash } from "node:crypto";
import { mkdtempSync, readFileSync, readdirSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, relative } from "node:path";
import { after, test } from "node:test";
import { analyze, langFor } from "../../dist/core.js";
import { parse } from "../../dist/dag/parser.js";
import { restoreFixtures } from "./analysis.mjs";

const golden = "native/tests/golden";
const read = file => readFileSync(file, "utf8");
const json = file => JSON.parse(read(join(golden, file)));

const scratch = mkdtempSync(join(tmpdir(), "anatomia-readback-"));
after(() => rmSync(scratch, { recursive: true, force: true }));
const repo = join(scratch, "repo");
restoreFixtures(repo);

// Enumerate the restored files independently, including the four spec inputs.
// This is the sha256sum listing of the 42 original blobs at 484f873c.
const sha = bytes => createHash("sha256").update(bytes).digest("hex");
const files = readdirSync(repo, { recursive: true, withFileTypes: true })
  .filter(entry => entry.isFile())
  .map(entry => relative(repo, join(entry.parentPath, entry.name)).replaceAll("\\", "/")).sort();
assert.equal(files.length, 42);
const sums = files.map(path => sha(readFileSync(join(repo, path))) + "  " + path + "\n").join("");
assert.equal(sha(sums), "7b83c87783a0493f7400265c6674c4d339a275eb78235d2f4864bfed9fa64e3b");
assert.equal(sums, read("native/tests/fixtures/SHA256SUMS"));

// The 06 oracle compares each checked-in file against the live Node result.
const checked = execFileSync(process.execPath, ["scripts/native/dump/06-core.mjs", "--check"], { encoding: "utf8" });
assert.deepEqual(checked.trim().split(/\r?\n/).sort(), ["core.json", "okf.json", "regex.json"]);

for (const file of readdirSync(join(golden, "context")).filter(f => f.endsWith(".json"))) {
  const ctx = json("context/" + file);
  const name = file.slice(0, -5);
  test(name + " context matches analyze and preserves lookups in both directions", async () => {
    const graph = ctx.graph;
    assert.equal(ctx.repoPath, "native/tests/fixtures/" + name);
    const cwd = process.cwd();
    try {
      process.chdir(repo);
      const actual = await analyze(ctx.repoPath);
      const data = JSON.stringify({ ...actual, graph: actual.graph.raw }, (_, value) =>
        value instanceof Map ? Array.from(value.entries()) : value instanceof Set ? Array.from(value.values()) : value);
      assert.deepEqual(JSON.parse(data), ctx);
    } finally {
      process.chdir(cwd);
    }
    const nodes = new Map(graph.nodes);
    for (const fn of ctx.functions) {
      assert.equal(nodes.get(fn.id).id, fn.id);
      assert.deepEqual(nodes.get(fn.id).sourceRange, fn.sourceRange);
    }
    for (const [key, side] of [["adjacency", "from"], ["reverseAdjacency", "to"]]) {
      const adjacency = new Map(graph[key]);
      assert.equal(adjacency.size, nodes.size);
      for (const id of nodes.keys()) {
        assert.deepEqual(adjacency.get(id), graph.edges.filter(edge => edge[side] === id));
      }
    }
    for (const item of ["domains", "links", "specClauses"]) assert.ok(ctx[item].length);
    assert.equal(ctx.skipped.length, 0);
  });

  test(name + " AST rows match every child and UTF-16 source position", async () => {
    for (const { path } of ctx.files) {
      const source = read(join(repo, path));
      const bytes = read(join(golden, "ast", name, relative(ctx.repoPath, path) + ".tsv"));
      assert.ok(bytes.endsWith("\n") && !bytes.includes("\r"), path);
      const rows = bytes.slice(0, -1).split("\n");
      const tree = await parse(source, langFor(path));
      const point = offset => {
        const lines = source.slice(0, offset).split("\n");
        return (lines.length - 1) + ":" + lines.at(-1).length;
      };
      let row = 0;
      function check(node, depth, field) {
        const actual = rows[row++].split("\t");
        assert.deepEqual(actual, [
          depth, node.type, field ?? "-", +node.isNamed, +node.isExtra, +node.isMissing,
          node.startIndex, node.endIndex, point(node.startIndex), point(node.endIndex),
        ].map(String), path + " row " + row);
        node.children.forEach((child, i) => check(child, depth + 1, node.fieldNameForChild(i)));
      }
      try {
        assert.equal(tree.rootNode.hasError, name === "recovery", path);
        check(tree.rootNode, 0, null);
        assert.equal(row, rows.length);
      } finally {
        tree.delete();
      }
    }
  });
}

test("sparse RegExp matches reconstruct every UTF-16 capture, including unmatched groups", () => {
  const { inputs, patterns } = json("js/regex.json");
  const decode = value => value?.utf16 ? String.fromCharCode(...value.utf16) : value;
  for (const { pattern, flags, matches } of patterns) {
    const re = new RegExp(pattern, flags.includes("d") ? flags : flags + "d");
    let next = 0;
    for (const [i, input] of inputs.entries()) {
      const results = re.global ? input.matchAll(re) : [re.exec(input)].filter(Boolean);
      const expected = [];
      for (const hit of results) {
        expected.push([hit.index, ...hit.indices.map(span => span ? input.slice(...span) : null)]);
      }
      if (!expected.length) continue;
      const [index, hits] = matches[next++];
      assert.equal(index, i);
      assert.deepEqual(hits.map(hit => hit.map(decode)), expected);
    }
    assert.equal(next, matches.length);
    assert.ok(next > 0);
  }
});
