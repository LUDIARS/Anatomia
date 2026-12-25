// After npm run build, compare on the same worktree, using the default analysis options.
import assert from "node:assert/strict";
import { execFile } from "node:child_process";
import { createHash } from "node:crypto";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { fileURLToPath } from "node:url";
import { promisify } from "node:util";

const execute = promisify(execFile);
const sha256 = bytes => createHash("sha256").update(bytes).digest("hex");

// Only Node's file read completions are asynchronous. Keep every original link,
// including duplicates, in its original position within that file and tier.
// This self-check has no provider. Cross-tier moves and split blocks are errors.
function discoveryLinks(files, links) {
  const sources = new Map(files.map(({ path }) => [path, []]));
  assert.equal(sources.size, files.length, "duplicate source path");
  const result = [];
  let cursor = 0;
  for (const evidence of ["explicit", "structural"]) {
    let previous;
    while (cursor < links.length && links[cursor].evidence === evidence) {
      const link = links[cursor++];
      const block = sources.get(link.from);
      assert(block, "unknown link source: " + link.from);
      if (previous !== block) assert.equal(block.length, 0, "split file block: " + link.from);
      block.push(link);
      previous = block;
    }
    for (const block of sources.values()) {
      for (const link of block) result.push(link);
      block.length = 0;
    }
  }
  assert.equal(cursor, links.length, "unexpected evidence or tier order");
  assert.equal(result.length, links.length);
  return result;
}

async function reference(analyze, round) {
  const ctx = await analyze(".");
  assert.deepEqual(ctx.skipped, []);
  assert(ctx.files.some(file => file.path === "src/core.ts"));
  assert(ctx.files.some(file => file.path === "native/src/core/analyze.cpp"));
  assert(ctx.domains.length && ctx.specClauses.length && ctx.links.length);
  assert.equal(ctx.semanticLinked, false);
  const links = discoveryLinks(ctx.files, ctx.links);
  const bytes = Buffer.from(JSON.stringify({ ...ctx, graph: ctx.graph.raw, links },
    (_, value) => value instanceof Map || value instanceof Set ? [...value] : value));
  console.log("Node", round, ctx.files.length, "files,", ctx.functions.length, "functions,",
    ctx.graph.raw.nodes.size, "nodes,", ctx.graph.raw.edges.length, "edges,",
    ctx.domains.length, "domains,", ctx.specClauses.length, "clauses,", ctx.links.length,
    "links,", bytes.length, "bytes");
  console.log("Raw Node links SHA-256", sha256(JSON.stringify(ctx.links)));
  console.log("Discovery-order context SHA-256", sha256(bytes));
  return bytes;
}

const binaries = process.argv.slice(2).map(path => resolve(path));
assert(binaries.length, "pass the native anatomia_test_core_analyze binaries");
const root = fileURLToPath(new URL("../../../", import.meta.url));
const temp = mkdtempSync(join(tmpdir(), "anatomia-self-"));
try {
  process.chdir(root);
  for (const key of Object.keys(process.env)) {
    if (key.startsWith("ANATOMIA_")) delete process.env[key];
  }
  Object.assign(process.env, { HOME: temp, ANATOMIA_HOME: temp, ANATOMIA_VESTIGIUM: "0",
    GIT_CONFIG_NOSYSTEM: "1", GIT_CONFIG_GLOBAL: "/dev/null" });
  const { analyze } = await import("../../../dist/core.js");
  const bytes = await reference(analyze, 1);
  assert(bytes.equals(await reference(analyze, 2)), "Node contexts differ in discovery order");
  const oracle = join(temp, "context.json");
  writeFileSync(oracle, bytes, { flag: "wx" });
  for (const binary of binaries) {
    // Each process compares unmodified native output byte-for-byte to the same reference.
    const runs = await Promise.allSettled([1, 2].map(async round => {
      const home = mkdtempSync(join(temp, "native-"));
      const { stdout, stderr } = await execute(binary, [], { cwd: root,
        env: { ...process.env, HOME: home, ANATOMIA_HOME: home, ANATOMIA_CORE_SELF_ORACLE: oracle } });
      process.stdout.write(stdout);
      process.stderr.write(stderr);
      assert(stdout.split("\n").some(line => line.startsWith(".: ") && line.endsWith(bytes.length + " bytes")),
        "missing live context comparison");
      console.log(binary, "run", round, "matches", bytes.length, "bytes");
    }));
    for (const run of runs) if (run.status === "rejected") throw run.reason;
  }
} finally {
  rmSync(temp, { recursive: true, force: true });
}
