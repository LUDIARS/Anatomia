// Run after npm run build. Only the Node implementations below produce expected values.
import assert from "node:assert/strict";
import { mkdir, mkdtemp, readFile, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { extname, join, relative } from "node:path";
import { fileURLToPath } from "node:url";
import { writeGeneratedArtifacts } from "../../../dist/knowledge/artifact-writer.js";
import { canonicalJson } from "../../../dist/knowledge/canonical-json.js";
import { describeCodeSymbol } from "../../../dist/knowledge/code-symbol.js";
import { materializeTransaction, replayKnowledgeLog, writeKnowledgeTransaction } from "../../../dist/knowledge/log.js";

const golden = fileURLToPath(new URL("../../../native/tests/golden/", import.meta.url));
const check = process.argv.includes("--check");

async function emit(name, bytes) {
  const path = join(golden, "08", name);
  if (check) assert.deepEqual(await readFile(path), Buffer.from(bytes), name);
  else {
    await mkdir(join(golden, "08"), { recursive: true });
    await writeFile(path, bytes);
  }
  console.log(check ? "checked" : "generated", name, Buffer.byteLength(bytes));
}

function diagnostic(run) {
  try {
    run();
  } catch (error) {
    return error.message;
  }
  throw new Error("expected a Node diagnostic");
}

const revision = { sourceRevision: "git:a", contentFingerprint: "sha256:a" };
const node = (id, kind) => ({ id, kind, revision });
const edge = (id, kind, from, to) => ({ id, kind, from, to });
const insert = record => ({ op: "upsert-node", record });
const link = record => ({ op: "upsert-edge", record });

function draft(transactionId, operations, origin = "human-approval", kind = "human") {
  return {
    transactionId, analysisSnapshotId: "analysis:a", origin, operations,
    sourceRevisions: { spec: "sha256:a", code: { gitHead: "git:a", contentFingerprint: "sha256:a" }, trace: null },
    provenance: { proposalIds: [], approval: { kind, reviewRef: kind === "human" ? "PR-1" : null }, generatorSchema: 1 },
  };
}

function transactions() {
  const owner = "owner:図";
  const symbol = {
    ...node("code:a", "code-symbol"), aliases: ["old", "旧"],
    revision: { ...revision, sourcePath: "src/a.ts", sourceRange: { startLine: 2, endLine: 7 } },
    data: { nested: [{ "2": 2, "10": 10 }], selected: false },
  };
  return [
    draft("tx:1", [
      insert(node("child", "domain")), insert(node("parent", "domain")),
      link(edge("parent-of", "subdomain-of", "child", "parent")), insert(symbol),
    ]),
    draft("tx:2", [{ op: "replace-derived-set", owner, nodes: [node("s", "scene")],
      edges: [{ ...edge("activate", "scene-activates-code", "s", "code:a"), evidence: { score: 0.125 } }] }],
    "code-sync", "automatic"),
    draft("tx:3", [
      { op: "remove-node", id: "parent" }, { op: "remove-edge", id: "parent-of" },
      { op: "replace-derived-set", owner, nodes: [node("s2", "scene")], edges: [] },
      insert({ ...node("child", "domain"), aliases: [] }),
    ], "migration", "migration"),
  ];
}

function allRelations() {
  const entities = [
    node("domain", "domain"), node("parent", "domain"), node("document", "spec-document"),
    node("spec", "spec-clause"), node("code", "code-symbol"), node("program", "program-domain"),
    node("scene", "scene"), node("super", "scene"), node("element", "scene-element"),
    node("entry", "entry-point"), node("proposal", "refactoring-proposal"),
  ];
  const relations = [
    ["subdomain-of", "domain", "parent"], ["domain-relates-domain", "parent", "domain"],
    ["domain-owns-spec", "domain", "spec"], ["domain-relates-spec", "parent", "spec"],
    ["domain-owns-code", "domain", "code"], ["program-domain-contains-code", "program", "code"],
    ["domain-uses-code", "parent", "code"], ["code-relates-spec", "code", "spec"],
    ["scene-contains", "scene", "element"], ["subscene-of", "scene", "super"],
    ["scene-transitions-to", "super", "scene"], ["scene-has-entry", "scene", "code"],
    ["scene-activates-code", "scene", "code"], ["scene-activates-domain", "scene", "domain"],
    ["scene-relates-spec", "scene", "spec"], ["scene-element-realized-by", "element", "code"],
    ["entry-point-has-symbol", "entry", "code"], ["entry-point-activates-domain", "entry", "domain"],
  ];
  const ops = [...entities.map(insert), ...relations.map(([kind, from, to]) => link(edge(kind, kind, from, to)))];
  const transaction = materializeTransaction(draft("schema", ops, "human-approval", "agent"), null);
  const bytes = canonicalJson(transaction) + "\n";
  assert.equal(replayKnowledgeLog(bytes).edges.size, relations.length);
  return bytes;
}

async function logs(root) {
  const path = join(root, "history.jsonl");
  let head = null;
  for (const input of transactions()) head = (await writeKnowledgeTransaction(path, input, head)).transactionHash;
  const bytes = await readFile(path, "utf8");
  assert.equal(replayKnowledgeLog(bytes).head, head);
  await emit("transactions.jsonl", bytes);
  const line = (ops, previous = null) => canonicalJson(materializeTransaction(draft("malformed", ops), previous)) + "\n";
  const good = line([]);
  const domains = ["a", "b", "c"].map(id => insert(node(id, "domain")));
  const parent = (from, to) => link(edge(from + to, "subdomain-of", from, to));
  const own = from => link(edge(from, "domain-owns-code", from, "code"));
  const errors = [
    "\n", "{}", "{}\r\n", "{\n", "[]\n", "{}\n", '{"schemaVersion":1}\n',
    '{"schemaVersion":1,"transactionId":"x"}\n', '{"schemaVersion":1,"transactionId":"x","operations":[]}\n',
    " " + good, line([], "not-the-head"), good.replace("malformed", "changed"),
    good + line([], JSON.parse(good).transactionHash), line([{ op: "alien" }]),
    line([parent("a", "b")]), line([...domains, parent("a", "b"), parent("b", "a")]),
    line([...domains, parent("a", "b"), parent("a", "c")]),
    line([...domains, insert(node("code", "code-symbol")), own("a"), own("b")]),
    line([...domains, own("a"), insert(node("code", "domain"))]),
    line([insert(node("a", "scene")), link(edge("loop", "subscene-of", "a", "a"))]),
  ];
  return errors.map(text => ({ text, message: diagnostic(() => replayKnowledgeLog(text)) }));
}

async function artifacts(root) {
  const generatedRoot = join(root, "generated");
  const inputs = [
    ["Z/one.md", "a\r\nb\r"], ["./é.md", "é"], ["e\u0301.md", "e\u0301"],
    ["a\\two.md", "あ\n"], ["a/10", "10"], ["a/2", "2"], ["Ω.bin", Uint8Array.of(0, 13, 10, 255)],
  ];
  const artifacts = inputs.map(([path, content], i) => ({ path, content, entityId: "scene:p/" + i }));
  const request = { generatedRoot, artifacts, knowledgeHead: null, sourceRevision: "git:a",
    sourceFingerprint: "sha256:source", generatorSchema: 1, projectionSchema: 2 };
  const result = await writeGeneratedArtifacts(request);
  const paths = result.written;
  const files = await Promise.all(paths.map(async path => [path, (await readFile(join(generatedRoot, path))).toString("hex")]));
  const names = [...paths, "a/./2"];
  const comparisons = names.flatMap(a => names.map(b => [a, b, a.localeCompare(b)]));
  const manifest = await readFile(join(generatedRoot, "manifest.json"), "utf8");
  const repeat = await writeGeneratedArtifacts(request);
  // Two distinct keys resolve to the same staged file. The second rename fails after the first write.
  const colliding = ["a/2", "a/./2"].map(path => ({ path, content: "changed", entityId: "scene:p/5" }));
  await assert.rejects(writeGeneratedArtifacts({ ...request, artifacts: colliding }), { code: "ENOENT" });
  const restored = await readFile(join(generatedRoot, "a/2"), "utf8");
  const restoredManifest = await readFile(join(generatedRoot, "manifest.json"), "utf8");
  assert.equal(restoredManifest, manifest);
  const removed = await writeGeneratedArtifacts({ ...request, artifacts: [] });
  return { files, comparisons, manifest, restored, unchanged: repeat.unchanged, removed: removed.removed };
}

async function symbols(name) {
  const context = JSON.parse(await readFile(join(golden, "context", name + ".json"), "utf8"));
  return context.functions.map(fn => {
    const path = relative(context.repoPath, fn.sourceRange.filePath).replaceAll("\\", "/");
    const extension = extname(path).toLowerCase();
    return { path, extension, evidence: describeCodeSymbol(name, context.repoPath, fn, "git:a") };
  });
}

const root = await mkdtemp(join(tmpdir(), "anatomia-08-"));
try {
  const cases = [
    { "\ue000": "\b\f\u0000", "𐀀": "\u2028", "2": false, "10": [{ z: [], a: {} }, null] },
    [-0, 1e-7, 1e-6, 1e20, 1e21, 5e-324, 9007199254740993, Number.MAX_VALUE],
    { abc: ["\\", "\"", "\n", "あ", "/", true] },
  ];
  await emit("knowledge.json", JSON.stringify({
    canonical: cases.map(input => ({ input, bytes: canonicalJson(input) })),
    invalid: [NaN, Infinity, -Infinity, new Uint8Array(), undefined].map(x => diagnostic(() => canonicalJson(x))),
    errors: await logs(root), relations: allRelations(), artifacts: await artifacts(root),
    market: await symbols("market"), recovery: await symbols("recovery"),
  }, null, 2) + "\n");
} finally {
  await rm(root, { recursive: true, force: true });
}
