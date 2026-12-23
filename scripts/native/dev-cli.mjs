// Run only private copies of the original scripts. In particular, do not
// accept a caller-supplied target, registry, home, cwd or provider settings.
import assert from "node:assert/strict";
import { createHash } from "node:crypto";
import { copyFileSync, cpSync, mkdirSync, readFileSync, readdirSync, symlinkSync } from "node:fs";
import { join, relative, resolve } from "node:path";
import { capture, isolated, mask, projectRecord, replayed, root, save } from "./entry-fixture.mjs";

function snapshot({ repo, dir }) {
  const files = new Map();
  for (const item of readdirSync(repo, { recursive: true, withFileTypes: true })) {
    if (item.isDirectory()) continue;
    const full = join(item.parentPath, item.name);
    const path = relative(repo, full).replaceAll("\\", "/");
    if (path === "dist" && item.isSymbolicLink()) continue;
    assert.ok(item.isFile(), path);
    const bytes = readFileSync(full);
    const text = bytes.toString("utf8");
    assert.deepEqual(Buffer.from(text), bytes, path);
    files.set(path, mask(text, dir));
  }
  return new Map([...files.entries()].sort(([a], [b]) => a < b ? -1 : a > b ? 1 : 0));
}

function changes(before, after) {
  const created = [], updated = [], deleted = [];
  for (const [path, content] of after) {
    if (!before.has(path)) created.push({ path, content });
    else if (before.get(path) !== content) updated.push({ path, before: before.get(path), after: content });
  }
  for (const [path, content] of before) if (!after.has(path)) deleted.push({ path, content });
  return { created, updated, deleted };
}

function prepare({ repo, dir }, name, variant) {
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
    } else {
      env = { ANATOMIA_SPEC_REPO: repo };
      mkdirSync(join(repo, "extras"));
      copyFileSync(join(repo, "src/fee.c"), join(repo, "extras/fee.cpp"));
      argv = ["src", "extras"];
    }
  }
  return { script, argv, env };
}

function saveCase(folder, { dir, argv, env, before, responses, result, delta }) {
  const inputs = Object.fromEntries([...before].map(([path, content]) =>
    [path, createHash("sha256").update(content).digest("hex")]));
  const input = { fixture: "market", cwd: "<CASE>/market", argv,
    env: JSON.parse(mask(JSON.stringify(env), dir)), inputs, responses };
  for (const [key, value] of Object.entries({ input, ...result, ...delta })) {
    save(join(folder, key + ".json"), value);
  }
}

async function collect(dest, name, variant) {
  await isolated(async box => {
    const { script, argv, env } = prepare(box, name, variant);
    const before = snapshot(box);
    Object.assign(box.env, env);
    const result = await capture(box, script, argv);
    const responses = replayed(box.dir);
    assert.equal(result.exitCode, 0, result.stderr);
    const report = JSON.parse(result.stdout);
    const delta = changes(before, snapshot(box));
    if (name === "retune") {
      assert.ok(responses.includes("taxonomy") && responses.includes("assignment"));
      assert.equal(report.haltForHuman, variant === "limit");
      assert.ok(delta.created.length && delta.deleted.some(f => f.path === "spec/domains/market.domain.json"));
      assert.ok(delta.updated.length);
    }
    saveCase(join(dest, name, variant), { dir: box.dir, argv, env, before, responses, result, delta });
  });
}

export async function devCli(dest) {
  assert.equal(process.versions.node.split(".")[0], "22");
  for (const variant of ["registry", "limit"]) await collect(dest, "retune", variant);
  for (const variant of ["multiple", "defaults"]) await collect(dest, "measure", variant);
  await collect(dest, "self-analyze", "src");
}
