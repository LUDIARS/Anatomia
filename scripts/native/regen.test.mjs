// Independent readers for the shared wire formats. Run from the repository
// root with node --test scripts/native/regen.test.mjs after generating.
import assert from "node:assert/strict";
import { readFileSync, readdirSync } from "node:fs";
import { join, relative } from "node:path";
import { test } from "node:test";
import { langFor } from "../../dist/core.js";
import { parse } from "../../dist/dag/parser.js";

const golden = "native/tests/golden";
const read = file => readFileSync(file, "utf8");
const json = file => JSON.parse(read(join(golden, file)));

for (const file of readdirSync(join(golden, "context")).filter(f => f.endsWith(".json"))) {
  const ctx = json("context/" + file);
  const name = file.slice(0, -5);
  test(name + " context preserves graph lookups in both directions", () => {
    const graph = ctx.graph;
    assert.equal(ctx.repoPath, "native/tests/fixtures/" + name);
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
      const source = read(path);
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
