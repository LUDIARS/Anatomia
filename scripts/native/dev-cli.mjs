// Run only private copies of the original scripts. In particular, do not
// accept a caller-supplied target, registry, home, cwd or provider settings.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { copyFileSync, cpSync, lstatSync, mkdirSync, readFileSync, readdirSync, realpathSync, symlinkSync, writeFileSync } from "node:fs";
import { dirname, join, relative, resolve } from "node:path";
import { fileURLToPath, pathToFileURL } from "node:url";
import { capture, isolated, mask, projectRecord, replayed, root, save } from "./entry-fixture.mjs";

// Recursive readdir can descend into a symlink before returning its Dirent.
// Walk real directories only, and admit exactly the verified runtime mount.
function* projectFiles(folder) {
  for (const entry of readdirSync(folder, { withFileTypes: true })) {
    if (entry.isDirectory()) yield* projectFiles(join(folder, entry.name));
    else yield entry;
  }
}

export function snapshot({ repo, dir }, name) {
  const files = new Map();
  const mount = name === "self-analyze" ? join(repo, "dist") : null;
  if (mount) {
    assert.ok(lstatSync(mount).isSymbolicLink(), mount);
    assert.equal(realpathSync(mount), realpathSync(join(root, "dist")));
  }
  for (const item of projectFiles(repo)) {
    const full = join(item.parentPath, item.name);
    if (full === mount) continue;
    const path = relative(repo, full).replaceAll("\\", "/");
    assert.ok(item.isFile(), path);
    const bytes = readFileSync(full);
    const text = bytes.toString("utf8");
    assert.deepEqual(Buffer.from(text), bytes, path);
    files.set(path, mask(text, dir));
  }
  return new Map([...files.entries()].sort(([a], [b]) => a < b ? -1 : a > b ? 1 : 0));
}

const sha = bytes => createHash("sha256").update(bytes).digest("hex");

// V8 reports scripts loaded by the real child process. Keep the executable
// closure separate from the project and discard coverage counters and times.
function runtimeInfo(folder) {
  const dist = realpathSync(join(root, "dist"));
  const prefix = pathToFileURL(dist + "/").href;
  const loaded = new Set();
  for (const file of readdirSync(folder)) {
    const { result } = JSON.parse(readFileSync(join(folder, file), "utf8"));
    for (const { url } of result) {
      if (url.startsWith(prefix)) loaded.add(relative(dist, fileURLToPath(url)).replaceAll("\\", "/"));
    }
  }
  for (const name of ["core", "dag/parser", "dag/extract", "dag/normalize", "dag/hash", "dag/measure"]) {
    assert.ok(loaded.has(name + ".js"), "missing runtime dependency " + name);
  }
  const entries = [...loaded].sort().map(path => [path, sha(readFileSync(join(dist, path)))]);
  return { modules: entries.length, modulesSha256: sha(JSON.stringify(entries)),
    lockSha256: sha(readFileSync(join(root, "package-lock.json"))) };
}

export function changes(before, after) {
  const created = [], updated = [], deleted = [];
  for (const [path, content] of after) {
    if (!before.has(path)) created.push({ path, content });
    else if (before.get(path) !== content) updated.push({ path, before: before.get(path), after: content });
  }
  for (const [path, content] of before) if (!after.has(path)) deleted.push({ path, content });
  return { created, updated, deleted };
}

export function prepare({ repo, dir }, name, variant) {
  // self-analyze resolves src relative to import.meta.url. Leave the retune
  // launcher outside its analysis target, and use a read-only input dist tree.
  const sandbox = name === "self-analyze" ? repo : join(dir, "oracle");
  const script = join(sandbox, "scripts", name + ".mjs");
  mkdirSync(join(sandbox, "scripts"), { recursive: true });
  copyFileSync(join(root, "scripts", name + ".mjs"), script);
  symlinkSync(join(root, "dist"), join(sandbox, "dist"), "dir");
  let argv = [], env = {};
  if (name === "retune") {
    env = { RETUNE_PROJECT: "market", RETUNE_REPO: repo };
    if (variant === "limit") {
      Object.assign(env, { RETUNE_MAX_MODULES_PER_DOMAIN: "4", RETUNE_MIN_NODES_PER_MODULE: "2",
        RETUNE_LARGE_PERCENTILE: "0.75", RETUNE_HALT_AFTER: "2" });
      save(join(repo, ".anatomia/retune-state.json"), {
        version: 1, project: "market", iterations: 1,
        history: [{ iteration: 1, domains: 1, modules: 1, unassigned: 0 }],
      });
    } else {
      save(join(repo, ".anatomia/projects.json"), projectRecord(repo));
    }
  }
  if (name === "measure") {
    if (variant === "defaults") {
      // On Linux the legacy drive spelling is relative to this fresh cwd.
      assert.equal(process.platform, "linux", "default measure roots require the Linux reference environment");
      const base = join(repo, "E:/Document/Ars/AdventureCube");
      cpSync(join(repo, "spec"), join(base, "spec"), { recursive: true });
      for (const part of ["combat", "skill", "equipment"]) mkdirSync(join(base, "src", part), { recursive: true });
      copyFileSync(join(repo, "src/order.cpp"), join(base, "src/combat/order.cpp"));
      copyFileSync(join(repo, "src/fee.h"), join(base, "src/skill/fee.h"));
      copyFileSync(join(repo, "src/fee.c"), join(base, "src/equipment/fee.cpp"));
    } else if (variant === "edits") {
      // Scopes, CRLF, repeated names, blanks inside strings, renamed locals and equal bodies.
      env = { ANATOMIA_SPEC_REPO: repo };
      const text = {
        "scope/s.h": "namespace N {\r\nstruct S {\r\n  int get(int a) const noexcept { int b = a;\tint  c = b + b; return c; }\r\n};\r\n}\r\n",
        "scope/deep/one.cpp": "int f(){ const char* t = \"a  b\"; int 語 = 1; return 語 + g(t); }\nint f(int x){ int y = x; obj.y = y; y(); return y; }\nint f2();\nint twin(){ return 1; }\n",
        "z/two.CPP": "int twin(){ return 1; }\nint lambda(){ auto h = [](int q){ int w = q; return w; }; return h(2); }\n",
        "m.cpp": "template <class T> T id(T v) { T k = v; for (int i = 0; i < 3; ++i) k += i; return k; }\nstruct A { A() : a(1) { go(); } };\n",
      };
      for (const [path, content] of Object.entries(text)) {
        mkdirSync(dirname(join(repo, "edits", path)), { recursive: true });
        writeFileSync(join(repo, "edits", path), content);
      }
      argv = ["edits", "missing"];
    } else {
      env = { ANATOMIA_SPEC_REPO: repo };
      mkdirSync(join(repo, "extras"));
      copyFileSync(join(repo, "src/fee.c"), join(repo, "extras/fee.cpp"));
      argv = ["src", "extras"];
    }
  }
  return { script, argv, env };
}

function saveCase(folder, { dir, argv, env, before, runtime, responses, result, delta }) {
  const inputs = Object.fromEntries([...before].map(([path, content]) =>
    [path, sha(content)]));
  const input = { fixture: "market", cwd: "<CASE>/market", argv,
    env: JSON.parse(mask(JSON.stringify(env), dir)), inputs, runtime, responses };
  for (const [key, value] of Object.entries({ input, ...result, ...delta })) {
    save(join(folder, key + ".json"), value);
  }
}

async function collect(dest, name, variant) {
  await isolated(async box => {
    const { script, argv, env } = prepare(box, name, variant);
    const before = snapshot(box, name);
    Object.assign(box.env, env);
    if (name === "self-analyze") box.env.NODE_V8_COVERAGE = join(box.dir, "coverage");
    const result = await capture(box, script, argv);
    const responses = replayed(box.dir);
    assert.equal(result.exitCode, 0, result.stderr);
    const report = JSON.parse(result.stdout);
    const delta = changes(before, snapshot(box, name));
    const runtime = name === "self-analyze" ? runtimeInfo(box.env.NODE_V8_COVERAGE) : undefined;
    if (name === "retune") {
      assert.ok(responses.includes("taxonomy") && responses.includes("assignment"));
      assert.equal(report.haltForHuman, variant === "limit");
      assert.ok(delta.created.length && delta.deleted.some(f => f.path === "spec/domains/market.domain.json"));
      assert.ok(delta.updated.length);
    }
    saveCase(join(dest, name, variant), { dir: box.dir, argv, env, before, runtime, responses, result, delta });
  });
}

export async function devCli(dest) {
  assert.equal(process.versions.node.split(".")[0], "22");
  for (const variant of ["registry", "limit"]) await collect(dest, "retune", variant);
  for (const variant of ["multiple", "defaults", "edits"]) await collect(dest, "measure", variant);
  await collect(dest, "self-analyze", "src");
}
