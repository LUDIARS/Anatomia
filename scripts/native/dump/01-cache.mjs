// Build from the TypeScript distribution only. No native binary is needed.
import assert from "node:assert/strict";
import { mkdir, mkdtemp, readFile, readdir, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { createFileStore } from "../../../dist/cache/file-store.js";
import { versionedKey } from "../../../dist/cache/store.js";
import { createCachedEmbedder } from "../../../dist/cache/embedding.js";
import { aggregate, formatReport } from "../../../dist/cache/stats.js";
import { estimateCost, formatCost } from "../../../dist/cache/cost-estimate.js";
import launch from "../../../dist/adapters/web/contracts/launch-host.contract.js";
import source from "../../../dist/adapters/web/contracts/source-target.contract.js";
import header from "../../../dist/contracts/cpp-header-analysis.contract.js";

assert.equal(process.versions.node.split(".")[0], "22");
const options = process.argv.slice(2);
if (options.length) assert.deepEqual(options, ["--check"]);
const folder = new URL("../../../native/tests/golden/01/", import.meta.url);
const file = new URL("cache.json", folder);

async function stores(root) {
  const dir = join(root, ".anatomia", "cache");
  const store = createFileStore(dir);
  const items = [];
  for (const parts of [["ab", "c", "1"], ["a", "bc", "1"], ["a", "bc", "2"], ["範囲\0🍊", "M", "版"]]) {
    const key = versionedKey(...parts);
    await store.set(key, { parts, data: { b: 2, "17": null, "0": -0, "01": [false, 0.15, 1e-7] } });
    const bytes = await readFile(join(dir, key + ".json"), "utf8");
    items.push({ parts, key, bytes, read: await store.get(key) });
  }
  const batch = [];
  const embed = createCachedEmbedder(async texts => {
    batch.push(texts);
    return texts.map(text => [text.length, -0.125]);
  }, store, "試験");
  const inputs = [[], ["反復", "反復", "🌱"], ["🌱", "a", "反復"], ["a"]];
  const outputs = [];
  for (const texts of inputs) outputs.push(await embed(texts));
  const vectors = [];
  for (const name of (await readdir(dir)).sort()) {
    const value = await store.get(name.slice(0, -5));
    if (value.vector) vectors.push({ name, bytes: await readFile(join(dir, name), "utf8") });
  }
  return { items, inputs, outputs, batch, vectors };
}

function stats() {
  const events = ["a", "a!", "🍊", "\ue000", "17", "00", "0", "4294967295", "4294967294", "card"].map(
    (ns, i) => ({ kind: "get", ts: i, ns, session: String(30 - i), hit: i % 3 === 0, key: ns }),
  );
  const env = { ANATOMIA_COST_MODEL: "  独自 ", ANATOMIA_COST_INPUT_PER_MTOK: "0xA",
    ANATOMIA_COST_OUTPUT_PER_MTOK: "-2", ANATOMIA_COST_CALL_INPUT_TOKENS: "1.5e3",
    ANATOMIA_COST_CALL_OUTPUT_TOKENS: "0" };
  const report = aggregate(events);
  const cost = estimateCost(report, { env });
  const sessionCost = estimateCost(report, { env, session: "30" });
  return { env, events, json: JSON.stringify({ ...report, cost }, null, 2), sessionCost,
    text: formatReport(report) + "\n\n" + formatCost(cost, env) };
}

function contracts() {
  const hosts = ["localhost", "LOCALHOST:123", "127.0.0.1", "127.1.999.3:4", "[::1]", "[::FFFF:127.0.0.1]:80",
    "localhost:", "localhost.example", "127.0.1", "0.0.0.0", "[::1]:-1", "127.0.0.1234", "::1", ""];
  const reasons = ["not-analyzed", "invalid-request", "outside-repository", "other"];
  const paths = ["lib/a.HPP", "lib/a.cc", ".hpp", "a.hpp"];
  return {
    hosts: hosts.map(host => [host, launch.post({ local: true }, { header: () => host })]),
    sources: reasons.map(reason => [reason, source.post({ ok: false, reason },
      { repoPath: "/r", file: "b", analyzedFiles: ["/r/a"] })]),
    headers: paths.map(path => [path, header.post({
      files: [{ path, functions: [{ id: null }] }], graph: { raw: { nodes: new Map() } },
    })]),
  };
}

const root = await mkdtemp(join(tmpdir(), "anatomia-reference-"));
try {
  const golden = JSON.stringify({ stores: await stores(root), stats: stats(), contracts: contracts() }, null, 2) + "\n";
  if (options.length) assert.equal(await readFile(file, "utf8"), golden);
  else {
    await mkdir(folder, { recursive: true });
    await writeFile(file, golden);
  }
  console.log("cache.json", Buffer.byteLength(golden), "bytes");
} finally {
  await rm(root, { recursive: true, force: true });
}
