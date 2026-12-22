import assert from "node:assert/strict";
import { mkdirSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { dirname, extname, join, relative } from "node:path";
import { analyze, langFor, ANALYZED_SOURCE_EXTS } from "../../dist/core.js";
import { parse } from "../../dist/dag/parser.js";

function astRows(tree) {
  const rows = [];
  const point = ({ row, column }) => row + ":" + column;
  const cursor = tree.walk();
  try {
    for (;;) {
      const node = cursor.currentNode;
      const fields = [
        cursor.currentDepth, node.type, cursor.currentFieldName ?? "-",
        +node.isNamed, +node.isExtra, +node.isMissing, node.startIndex, node.endIndex,
        point(node.startPosition), point(node.endPosition),
      ];
      assert.ok(fields.every(value => !/[\r\n\t]/.test(value)), "invalid TSV field: " + JSON.stringify(fields));
      rows.push(fields.join("\t"));
      if (cursor.gotoFirstChild()) continue;
      while (!cursor.gotoNextSibling()) {
        if (!cursor.gotoParent()) return rows.join("\n") + "\n";
      }
    }
  } finally {
    cursor.delete();
  }
}

function contextJson(ctx) {
  // JSON.stringify would silently collapse maps (including nested type
  // registry maps) to {}. Keep their exact JS iteration order.
  return JSON.stringify({ ...ctx, graph: ctx.graph.raw }, (_, value) => {
    if (value instanceof Map || value instanceof Set) return [...value];
    return value;
  }, 2) + "\n";
}

export async function analysis(dest) {
  const fixtures = "native/tests/fixtures";
  const encoded = readFileSync(join(fixtures, "market/src/Cashier.cs"));
  assert.deepEqual(encoded.subarray(0, 3), Buffer.from([0xef, 0xbb, 0xbf]), "fixture lost its UTF-8 BOM");
  const lines = encoded.toString("utf8").split("\r\n");
  assert.ok(lines.length > 1 && lines.every(line => !/[\r\n]/.test(line)), "fixture must use CRLF");
  const extensions = new Set();
  const errors = { cpp: 0, c_sharp: 0, typescript: 0, tsx: 0 };
  mkdirSync(join(dest, "context"), { recursive: true });
  for (const entry of readdirSync(fixtures, { withFileTypes: true })) {
    if (!entry.isDirectory()) continue;
    // Supply a stable relative root before analyze hashes any spec identity.
    const root = join(fixtures, entry.name);
    const ctx = await analyze(root);
    const inputs = readdirSync(root, { recursive: true })
      .filter(file => ANALYZED_SOURCE_EXTS.has(extname(file).toLowerCase()));
    assert.deepEqual(ctx.skipped, []);
    assert.deepEqual(ctx.files.map(f => relative(root, f.path)).sort(), inputs.sort());
    assert.ok(ctx.domains.some(d => d.implementors.length) && ctx.specClauses.length && ctx.links.length, root);
    for (const path of inputs) {
      extensions.add(extname(path));
      const file = join(root, path);
      const source = readFileSync(file, "utf8");
      const lang = langFor(file);
      const tree = await parse(source, lang);
      try {
        if (tree.rootNode.hasError) ++errors[lang];
        const output = join(dest, "ast", entry.name, path + ".tsv");
        mkdirSync(dirname(output), { recursive: true });
        writeFileSync(output, astRows(tree));
      } finally {
        tree.delete();
      }
    }
    writeFileSync(join(dest, "context", entry.name + ".json"), contextJson(ctx));
    console.log(entry.name, inputs.length, "files,", ctx.functions.length, "functions,", ctx.graph.raw.edges.length, "edges");
  }
  for (const ext of [".hpp", ".cc", ".c", ".mts"]) assert.ok(extensions.has(ext), "missing fixture " + ext);
  for (const [language, count] of Object.entries(errors)) assert.ok(count >= 5, language + ": " + count);
  console.log("Recovered trees", errors);
}
