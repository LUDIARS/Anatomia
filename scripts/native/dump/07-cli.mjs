// Runs the Node commands of the structure layers with every flag, branch and failure.
// The starting files go into the golden data too, so the native test needs no Node.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { chmodSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join, relative, resolve } from "node:path";
import { capture, isolated, mask } from "../entry-fixture.mjs";

const args = process.argv.slice(2);
if (process.versions.node.split(".")[0] !== "22" || args.length > 1 || (args.length && args[0] !== "--check")) {
  throw new Error("usage: Node 22 scripts/native/dump/07-cli.mjs [--check]");
}
const golden = resolve(import.meta.dirname, "../../../native/tests/golden/07/cli.json");
const hash = text => createHash("sha256").update(text).digest("hex");

const app = {
  "src/pages/HomePage.tsx": `import { useNavigate } from "react-router-dom";
import { CartDialog } from "../CartDialog";
export function HomePage() {
  const navigate = useNavigate();
  return <main onClick={() => navigate("/cart")}><CartDialog /></main>;
}
`,
  "src/CartDialog.tsx": "export function CartDialog() { return <Dialog open><p>会計</p></Dialog>; }\n",
  "src/App.tsx": `import { Routes, Route } from "react-router-dom";
import { HomePage } from "./pages/HomePage";
import { CartScreen } from "./CartScreen";
export function App() {
  return <Routes><Route path="/" element={<HomePage />} /><Route path="/cart" element={<CartScreen />} /></Routes>;
}
`,
  "src/CartScreen.tsx": "export function CartScreen() { return <a href=\"/\">戻る</a>; }\n",
  "src/loop.cpp": `#include <cstdio>
struct Store { void Update(); void Save(); };
void Store::Update() { Save(); missing(); }
void Store::Save() { std::puts("save"); }
int main() { Store store; for (;;) { store.Update(); } }
`,
};
const unity = {
  "ProjectSettings/ProjectVersion.txt": "m_EditorVersion: 2022.3.1f1\n",
  "Assets/Scripts/Player.cs": `using UnityEngine;
public class Player : MonoBehaviour {
    void Awake() { Reset(); }
    void Update() { Move(1); }
    void Reset() { }
    void Move(int step) { if (step > 0) { transform.Translate(step, 0, 0); } }
}
public class Helper { public void Run() { new Player(); } }
`,
};
const frames = [
  { type: "frame_begin", frameId: 1, timestampUs: 0 },
  { type: "zone_enter", anchorId: "f700f5d85a3c74a0", timestampUs: 1 },
  { type: "zone_exit", anchorId: "f700f5d85a3c74a0", timestampUs: 4 },
  { type: "frame_end", frameId: 1, timestampUs: 5 },
  { type: "frame_begin", frameId: 2, timestampUs: 6 },
  { type: "frame_end", frameId: 2, timestampUs: 9 },
].map(event => JSON.stringify(event)).join("\n") + "\nnot json\n";
const trace = { "run.jsonl": frames, "empty.jsonl": "" };

// A stand-in for the claude CLI. It reads the prompt and prints a recorded reply.
const claude = (reply, exit = 0) => ({
  "claude.sh": `#!/bin/sh\ncat > /dev/null\ncat <<'REPLY'\n${reply}\nREPLY\nexit ${exit}\n`,
});
const answer = text => JSON.stringify([{ type: "system" }, {
  type: "result", subtype: "success", result: text, usage: { input_tokens: 12, output_tokens: 3 },
}]);
const decision = { sufficientScope: "domain", keepAnchors: ["f700f5d85a3c74a0", "other"], keepDomains: ["market", "none"],
  confidence: 0.75, reason: "割引は会計の中で完結する" };
const judge = {
  ANATOMIA_LLM_BACKEND: "claude-cli", ANATOMIA_CLAUDE_BIN: "<CASE>/market/claude.sh",
  ANATOMIA_INTEGRAL_JUDGE_MODEL: "", ANATOMIA_CACHE_DIR: "<CASE>/llm-cache",
};

const one = lines => lines.map(line => [line]);
const cases = [
  ...one([
    "screens", "screens --json", "screens -r src", "screens --repo missing", "screens --project market",
    "screens -p other", "screens --repo", "screens extra --unknown",
  ]).map(run => ({ files: app, run })),
  ...one([
    "entrypoints", "entrypoints --json", "entrypoints --unrooted", "entrypoints --frontier",
    "entrypoints --entry main", "entrypoints --entry nothing", "entrypoints --entry", "entrypoints --repo missing",
    "entrypoints --project other", "entrypoints --project market", "entrypoints --unrooted --frontier --json",
  ]).map(run => ({ files: app, run })),
  { files: unity, run: ["entrypoints", "entrypoints --entry Update", "entrypoints --frontier", "entrypoints --unrooted"] },
  { files: { ".anatomia/entrypoints.json": "{" }, run: ["entrypoints"] },
  { files: { ".anatomia/entrypoints.json": '{"include":[{"namePattern":"("}]}' }, run: ["entrypoints", "entrypoints --json"] },
  { files: { ".anatomia/entrypoints.json": '{"include":[],"maxDepth":0}' }, run: ["entrypoints"] },
  ...one([
    "integral", "integral --entry", "integral --entry checkout --json", "integral -e checkout",
    "integral --entry checkout --max-hops 0", "integral --entry checkout --max-hops x --max-nodes 1",
    "integral --entry checkout --max-nodes -1", "integral --entry checkout --climb function",
    "integral --entry checkout --climb module", "integral --entry checkout --climb domain --json",
    "integral --entry checkout --climb scene", "integral --entry checkout --climb scene-adjacent --json",
    "integral --entry checkout --climb other", "integral --entry market --scope domain",
    "integral --entry market -s domain --json", "integral --entry market --scope scene",
    "integral --entry checkout --scope other", "integral --entry checkout --scope", "integral --entry nothing",
    "integral --entry nothing --json", "integral --entry src/checkout.ts:3", "integral --entry src/checkout.ts:1",
    "integral --entry f700f5d85a3c74a0", "integral --entry checkout --repo missing",
    "integral --entry checkout --project other", "integral --entry checkout --project market",
  ]).map(run => ({ run })),
  { files: app, run: ["integral --entry main", "integral --entry main --json", "integral --entry HomePage"] },
  { files: claude(answer("判断: " + JSON.stringify({ ...decision, answer: "checkout" }))), env: judge,
    run: ["integral --entry checkout --judge", "integral --entry checkout --judge", "integral --entry checkout --judge --json",
      "integral --entry checkout --judge --max-hops 0", "integral --judge"] },
  { files: claude(answer(JSON.stringify(decision))), env: { ...judge, ANATOMIA_INTEGRAL_JUDGE_MODEL: "claude-haiku-4-5" },
    run: ["integral --entry market --scope domain --judge"] },
  { files: claude(answer("わからない")), env: judge, run: ["integral --entry checkout --judge --json"] },
  { files: claude("not json"), env: judge, run: ["integral --entry checkout --judge"] },
  { files: claude("limit reached", 3), env: judge, run: ["integral --entry checkout --judge", "integral --entry checkout"] },
  { env: { ...judge, ANATOMIA_CLAUDE_BIN: "<CASE>/market/none" }, run: ["integral --entry checkout --judge"] },
  ...one([
    "trace", "trace replay", "trace plan --lang rust", "trace plan --lang", "trace plan", "trace plan --json",
    "trace plan --lang csharp", "trace plan --lang csharp --json", "trace plan --out new/dir",
    "trace plan --out new/dir --json", "trace plan --lang csharp --out new", "trace plan --out",
    "trace plan --out src/checkout.ts", "trace plan --out src/checkout.ts/deep", "trace plan --project other",
    "trace plan --project market --lang cpp", "trace plan --repo missing", "trace ingest", "trace ingest --file",
    "trace ingest --file missing.jsonl", "trace ingest --file src", "trace ingest --file run.jsonl",
    "trace ingest --file run.jsonl --json", "trace ingest --file empty.jsonl", "trace ingest --file empty.jsonl --json",
    "trace ingest --file run.jsonl --entry checkout", "trace ingest --file run.jsonl --entry checkout --json",
    "trace ingest --file run.jsonl --entry market --scope domain", "trace ingest --file run.jsonl --entry market --scope other",
    "trace ingest --file run.jsonl --entry nothing",
  ]).map(run => ({ files: trace, run })),
  ...one([
    "export-graph", "export-graph --mode graph --output out.html", "export-graph --mode entrypoints -o out.html",
    "export-graph --mode", "export-graph --output missing/out.html", "export-graph --output src",
    "export-graph --output", "export-graph --project market", "export-graph --project other",
    "export-graph --repo missing",
  ]).map(run => ({ files: app, run })),
  { files: unity, run: ["export-graph", "export-graph --mode entrypoints"] },
];

function put(repo, files) {
  for (const [name, text] of Object.entries(files ?? {})) {
    mkdirSync(dirname(join(repo, name)), { recursive: true });
    writeFileSync(join(repo, name), text);
    if (name.endsWith(".sh")) chmodSync(join(repo, name), 0o755);
  }
}

// Text files keep their content. The case directory becomes a placeholder.
function snapshot(dir, box = dir) {
  const files = {};
  for (const entry of readdirSync(dir, { recursive: true, withFileTypes: true })) {
    const path = join(entry.parentPath, entry.name);
    // The log of observed contracts carries times and Node source lines.
    if (!entry.isFile() || relative(dir, path).startsWith("logs")) continue;
    const bytes = readFileSync(path);
    const text = bytes.toString("utf8");
    assert.ok(Buffer.from(text).equals(bytes), path);
    files[relative(dir, path)] = text.replaceAll(box, "<CASE>");
  }
  return Object.fromEntries(Object.entries(files).sort(([a], [b]) => a < b ? -1 : 1));
}

async function record({ files, env, run }) {
  return isolated(async box => {
    put(box.repo, files);
    for (const [name, value] of Object.entries(env ?? {})) box.env[name] = value.replaceAll("<CASE>", box.dir);
    const steps = [];
    for (const line of run) {
      const before = snapshot(box.repo, box.dir);
      const result = await capture(box, "bin/anatomia.mjs", line.split(" "));
      rmSync(join(box.dir, "replay.jsonl"));
      const { stdout, exitCode } = result;
      // Node appends the error object to an uncaught exception. Its message is the contract.
      const stderr = result.stderr.replace(/\n {2}errno: [^]*\n\}\n$/, "\n");
      const after = snapshot(box.repo, box.dir);
      const wrote = {};
      for (const [name, text] of Object.entries(after)) if (before[name] !== text) wrote[name] = hash(mask(text, box.dir));
      steps.push({ argv: line.split(" "), stdout, stderr, exitCode, wrote });
    }
    return { files: files ?? {}, env: env ?? {}, steps };
  });
}

const base = await isolated(box => snapshot(box.dir));
const rows = [];
let next = 0;
await Promise.all(Array.from({ length: 8 }, async () => {
  while (next < cases.length) {
    const index = next++;
    rows[index] = await record(cases[index]);
  }
}));
const bytes = Buffer.from(JSON.stringify({ base, cases: rows }) + "\n");
if (args.length) {
  if (!readFileSync(golden).equals(bytes)) throw new Error("Node mismatch in cli.json");
} else {
  mkdirSync(dirname(golden), { recursive: true });
  writeFileSync(golden, bytes);
}
console.log("cli.json", bytes.length, "bytes");
