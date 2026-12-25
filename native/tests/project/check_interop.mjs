// Cross-read Node and C++ project data in an isolated home. No CLI or shared user state.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { mkdtempSync, readFileSync, readdirSync, renameSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join, resolve } from "node:path";
import { gunzipSync } from "node:zlib";
import { restoreFixtures } from "../../../scripts/native/analysis.mjs";

// Match each serialized byte except the two wall-clock fields created at write time.
function stableEnvelope(path, key) {
  const raw = readFileSync(path, "utf8");
  const value = JSON.parse(raw);
  assert.equal(value.version, 7);
  assert.equal(new Date(value[key]).toISOString(), value[key]);
  return raw.replace(JSON.stringify(value[key]), '"<time>"');
}

const probes = process.argv.slice(2).map(path => resolve(path));
assert(probes.length, "pass the native anatomia_test_project_store binaries");
const scratch = mkdtempSync(join(tmpdir(), "anatomia-project-"));
try {
  for (const key of Object.keys(process.env)) {
    if (key.startsWith("ANATOMIA_")) delete process.env[key];
  }
  Object.assign(process.env, { HOME: scratch, ANATOMIA_HOME: scratch, ANATOMIA_VESTIGIUM: "0",
    GIT_CONFIG_NOSYSTEM: "1", GIT_CONFIG_GLOBAL: "/dev/null" });
  const { ProjectManager } = await import("../../../dist/project/manager.js");
  const { ProjectRegistry } = await import("../../../dist/project/registry.js");
  const { saveRegistry, loadRegistry } = await import("../../../dist/project/store.js");
  const { computeFingerprint } = await import("../../../dist/project/fingerprint.js");
  const { FileAnalysisDiskCache } = await import("../../../dist/project/file-cache.js");
  const { analyze } = await import("../../../dist/core.js");
  const tree = join(scratch, "checkout");
  restoreFixtures(tree);
  for (const probe of probes) {
    for (const name of ["market", "recovery"]) {
      const home = mkdtempSync(join(scratch, "home-"));
      const output = join(home, "native");
      const rootPath = join(tree, "native/tests/fixtures", name);
      const specDirs = [join(rootPath, "spec")];
      const reg = new ProjectRegistry();
      reg.add({ name, rootPath, specDirs, languages: ["cpp", "c_sharp", "typescript", "tsx"] });
      await saveRegistry(reg, home);
      const fingerprint = await computeFingerprint(rootPath, { configDirs: specDirs });
      writeFileSync(join(home, "fingerprint"), fingerprint);
      const fileCache = new FileAnalysisDiskCache(join(home, "files"));
      const ctx = await analyze(rootPath, { fileCache, specDirs });
      const manager = await ProjectManager.load({ homeDir: home });
      const full = await manager.analyzeProject(name);
      const facts = await manager.cachedArtifact(name, "facts.json",
        async context => ({ files: context.files.length, functions: context.functions.length }));
      assert.equal(facts.files, full.files.length);
      const state = join(rootPath, ".anatomia/link-stability.json");
      const priorState = join(home, "node-stability.json");
      renameSync(state, priorState);
      execFileSync(probe, [], { cwd: scratch, stdio: "inherit",
        env: { ...process.env, ANATOMIA_PROJECT_EXCHANGE: home } });
      const native = await ProjectManager.load({ homeDir: output });
      const snapshot = native.cache.dirFor(name);
      const expected = manager.cache.dirFor(name);
      assert.deepEqual(readFileSync(state), readFileSync(priorState));
      assert.equal(stableEnvelope(join(snapshot, "snapshot.json"), "analyzedAt"),
        stableEnvelope(join(expected, "snapshot.json"), "analyzedAt"));
      const reopened = await native.cache.readSnapshot(name);
      assert.equal(reopened.fingerprint, fingerprint);
      assert.deepEqual(reopened.summary, await manager.summary(name));
      assert.deepEqual(await native.cache.readArtifact(name, "facts.json", fingerprint), facts);
      assert.equal(stableEnvelope(join(snapshot, "artifact-facts_json.json"), "builtAt"),
        stableEnvelope(join(expected, "artifact-facts_json.json"), "builtAt"));
      console.log(name, "manager v7 snapshot, artifact and stability bytes match");
      const actual = await loadRegistry(output);
      assert.deepEqual(actual.toSnapshot(), JSON.parse(JSON.stringify(reg.toSnapshot())));
      assert.deepEqual(readFileSync(join(home, "projects.json")), readFileSync(join(output, "projects.json")));
      const incoming = new FileAnalysisDiskCache(join(output, "files"));
      for (const file of ctx.files) {
        const key = [file.path, file.contentHash];
        assert.deepEqual(await incoming.get(...key), await fileCache.get(...key));
      }
      const entries = base => readdirSync(join(base, "files"), { recursive: true }).filter(path => path.endsWith(".json.gz")).sort();
      assert.equal(entries(home).length, ctx.files.length);
      assert.deepEqual(entries(output), entries(home));
      for (const path of entries(home)) {
        const data = base => gunzipSync(readFileSync(join(base, "files", path)));
        assert.deepEqual(data(output), data(home), path);
      }
      console.log(name, "projects.json, fingerprint and", ctx.files.length, "decompressed entries match");
    }
  }
} finally {
  rmSync(scratch, { recursive: true, force: true });
}
