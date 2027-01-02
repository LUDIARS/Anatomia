import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, extname, join, relative, resolve } from "node:path";

const fixtures = "native/tests/fixtures";
const stored = resolve(import.meta.dirname, "../..", fixtures);

// The stored files are test inputs, including intentionally invalid programs.
// Restore only the manifest's paths, under an entirely new directory. No
// transcoding, newline conversion, or interpretation of input as JS.
export function restoreFixtures(root) {
  const inventory = readdirSync(stored, { recursive: true, withFileTypes: true })
    .filter(entry => !entry.isDirectory()).map(entry => {
      assert.ok(entry.isFile(), entry.name);
      return relative(stored, join(entry.parentPath, entry.name)).replaceAll("\\", "/");
    }).sort();
  const manifest = readFileSync(join(stored, "SHA256SUMS"), "utf8");
  const rows = manifest.trimEnd().split("\n").map(line => {
    const match = /^([a-f0-9]{64})  native\/tests\/fixtures\/([A-Za-z0-9_/-]+\.[A-Za-z0-9_.-]+)$/.exec(line);
    assert.ok(match, "invalid fixture manifest row: " + line);
    return { hash: match[1], path: match[2] };
  });
  assert.equal(rows.length, 42);
  assert.deepEqual(inventory, ["SHA256SUMS", ...rows.map(row => row.path + ".fixture")].sort());
  mkdirSync(root);
  for (const { hash, path } of rows) {
    const bytes = readFileSync(join(stored, path + ".fixture"));
    assert.equal(createHash("sha256").update(bytes).digest("hex"), hash, path);
    const output = join(root, fixtures, path);
    mkdirSync(dirname(output), { recursive: true });
    writeFileSync(output, bytes, { flag: "wx" });
  }
}

if (process.argv[1] && resolve(process.argv[1]) === import.meta.filename) {
  const mode = process.argv[2];
  assert.ok(process.argv.length === 4 && ["--restore", "--host-reference"].includes(mode),
    "usage: node scripts/native/analysis.mjs --restore|--host-reference <new-directory>");
  const destination = resolve(process.argv[3]);
  if (mode === "--restore") {
    restoreFixtures(destination);
  } else {
    mkdirSync(destination);
    process.env.ANATOMIA_VESTIGIUM = "0";
    await analysis(destination);
  }
}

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
  const cwd = process.cwd();
  const output = resolve(dest);
  const scratch = mkdtempSync(join(tmpdir(), "anatomia-inputs-"));
  try {
    const worktree = join(scratch, "repo");
    restoreFixtures(worktree);
    process.chdir(worktree);
    await analyzeFixtures(output);
  } finally {
    process.chdir(cwd);
    rmSync(scratch, { recursive: true, force: true });
  }
}

async function analyzeFixtures(dest) {
  const { analyze, langFor, ANALYZED_SOURCE_EXTS } = await import("../../dist/core.js");
  const { parse } = await import("../../dist/dag/parser.js");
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
    const root = fixtures + "/" + entry.name;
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
        assert.equal(tree.rootNode.hasError, entry.name === "recovery", file);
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
