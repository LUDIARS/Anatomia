// Node side of f2381c9's symbols.py, project_cli.py and reacquire.py.
// Exercise the actual launchers with a fresh registry and local Git repository.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import {
  appendFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, renameSync, rmSync, writeFileSync,
} from "node:fs";
import { tmpdir } from "node:os";
import { basename, join } from "node:path";
import { fileURLToPath } from "node:url";
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";

const data = readFileSync(new URL("../ref-cache/git.golden", import.meta.url), "utf8").split("\n");
const initial = data.slice(1, 4).join("\n") + "\n";
const extra = "int count() { return 42; }\n";
const root = mkdtempSync(join(tmpdir(), "registered-"));
const repo = join(root, "repo");
const home = join(root, "home");
const registry = join(home, "projects.json");
const source = join(repo, "src/cache/a.cpp");
const ontology = join(repo, "spec/domains/cache.json");
const env = {
  HOME: root, TMPDIR: root, PATH: process.env.PATH, GIT_CONFIG_NOSYSTEM: "1", GIT_CONFIG_GLOBAL: "/dev/null",
  ANATOMIA_HOME: home, ANATOMIA_LLM_BACKEND: "stub", ANATOMIA_VESTIGIUM: "0",
};
const git = (...args) => execFileSync("git", args, { cwd: repo, env, encoding: "utf8" });
const bin = name => fileURLToPath(new URL("../../../bin/" + name + ".mjs", import.meta.url));
const sample = { id: "sample", name: "Sample", rootPath: repo, addedAt: "2026-01-02T03:04:05.000Z" };
const output = row => process.stdout.write(JSON.stringify(row) + "\n");

function register(projects = [sample], selected = "sample") {
  writeFileSync(registry, JSON.stringify({ version: 1, selected, projects }, null, 2) + "\n");
}

function cli(args, path) {
  const before = readFileSync(registry);
  const text = execFileSync(process.execPath, [bin("anatomia"), ...args], {
    cwd: root, env, encoding: "utf8", timeout: 30_000,
  });
  assert.deepEqual(readFileSync(registry), before);
  assert.ok(text.endsWith("\n"));
  return text.replaceAll(path, "<ROOT>");
}

function symbols() {
  const graph = readFileSync(new URL("graph.golden", import.meta.url), "utf8");
  const { sources } = JSON.parse(graph.split("\n")[0]);
  for (const [file, lines] of Object.entries(sources)) {
    assert.equal(basename(file), file);
    writeFileSync(join(repo, "src/cache", file), lines.join("\n") + "\n");
  }
  git("add", "src");
  for (const args of [
    ["find", "twin", "--project", "sample"],
    ["find", "--mode", "prefix", "T", "--limit", "1", "-j", "-p", "sample"],
    ["find", "WIN", "--project", "sample", "--mode", "substring", "--json"],
    ["find", "absent", "-p", "sample"],
    ["callers", "twin", "-p", "sample", "--json"],
    ["callers", "931946c26ba048eb", "-p", "sample"],
    ["callers", "base", "--limit", "1", "--project", "sample"],
    ["callees", "entry", "--project", "sample", "--json"],
    ["callees", "entry", "--project", "sample", "--limit", "1"],
    ["callees", "ffffffffffffffff", "-p", "sample", "--json"],
  ]) output([args, cli(args, repo)]);
}

function projects() {
  const name = "Same, [Name]";
  const other = { ...sample, id: "other", name, rootPath: join(root, "other") };
  mkdirSync(other.rootPath);
  for (const kind of ["plain", "configured", "auto"]) {
    const project = { ...sample, name };
    const commands = [["project", "list"], ["project", "list", "--json"]];
    if (kind !== "plain") {
      Object.assign(project, {
        languages: ["cpp", "typescript"], specDirs: [join(repo, "spec")], specDirsAuto: kind === "auto",
        ontologyDir: join(repo, "spec/domains"), knowledgeWriteRoot: join(repo, "spec"),
      });
      commands.push(["project", "spec", "sample"],
        kind === "auto" ? ["project", "spec", "--json"] : ["project", "spec", "-j", "sample"]);
    }
    register([other, project], kind === "configured" ? "other" : "sample");
    for (const args of commands) output([kind, args, cli(args, root)]);
  }
}

async function analyze() {
  const client = new Client({ name: "local-read", version: "1" });
  const transport = new StdioClientTransport({ command: process.execPath, args: [bin("anatomia-mcp")], cwd: home, env });
  const rows = [];
  try {
    await client.connect(transport);
    for (const hit of [false, true]) {
      const result = await client.callTool({ name: "anatomia.projects.analyze", arguments: { project: "sample" } });
      assert.ok(!result.isError);
      assert.equal(JSON.parse(result.content[0].text).cacheHit, hit);
      rows.push(result);
    }
  } finally {
    await client.close();
  }
  const snapshot = JSON.parse(readFileSync(join(home, "cache/sample/snapshot.json"), "utf8"));
  assert.equal(snapshot.projectId, "sample");
  assert.equal(snapshot.version, 7);
  const generated = join(repo, ".anatomia");
  if (existsSync(generated)) renameSync(generated, join(mkdtempSync(join(root, "artifacts-")), "generated"));
  return { rows, snapshot };
}

async function reacquire() {
  let previous;
  for (let phase = 0; phase < 5; ++phase) {
    if (phase === 3) register([{ ...sample, ontologyDir: join(repo, "spec/domains"), specDirs: [join(repo, "spec")] }]);
    const { rows, snapshot } = await analyze();
    assert.equal(previous === snapshot.fingerprint, phase === 2);
    previous = snapshot.fingerprint;
    output(rows);
    if (phase === 0) appendFileSync(source, extra);
    if (phase === 1 || phase === 3) appendFileSync(ontology, " ");
    git("add", "src", "spec");
  }
}

async function trees() {
  const renamed = join(repo, "src/cache/renamed.cpp");
  const base = [source, initial], edit = [source, initial + extra], move = [renamed, initial];
  function update([path, body]) {
    const other = path === source ? renamed : source;
    if (existsSync(other)) renameSync(other, path);
    writeFileSync(path, body);
  }
  for (const [label, staged, worktree] of [
    ["base", base, base], ["worktree-only", base, edit], ["index-only", edit, base],
    ["both-edited", edit, edit], ["rename-worktree", base, move], ["rename-index", move, base],
    ["rename-both", move, move], ["restored", base, base],
  ]) {
    update(staged);
    git("add", "-A", "--", "src");
    update(worktree);
    const index = readFileSync(join(repo, ".git/index"));
    const { rows, snapshot } = await analyze();
    assert.deepEqual(readFileSync(join(repo, ".git/index")), index);
    const { functions } = JSON.parse(rows[0].content[0].text);
    assert.equal(functions, worktree === edit ? 2 : 1);
    output({ case: label, file: basename(worktree[0]), functions, merkle: snapshot.merkleHash });
  }
}

async function approved() {
  git("-c", "user.name=Fixture", "-c", "user.email=test@example.invalid", "commit", "-qm", "base");
  appendFileSync(source, extra);
  git("add", "src");
  appendFileSync(source, "int third() { return 3; }\n");
  for (let n = 0; n < 3; ++n) {
    if (n === 1) writeFileSync(join(repo, "src/cache/new.cpp"), "int extra() { return 4; }\n");
    if (n === 2) {
      writeFileSync(join(repo, ".gitignore"), "/src/cache/ignored.cpp\n/src/cache/skip/\n/src/cache/a.cpp\n");
      git("worktree", "add", "-q", "--detach", "src/linked", "HEAD");
      for (const file of ["src/cache/ignored.cpp", "src/cache/skip/b.cpp", "src/dist/b.cpp",
        "node_modules/b.cpp", "src/.anatomia/b.cpp"]) {
        mkdirSync(join(repo, file, ".."), { recursive: true });
        writeFileSync(join(repo, file), "int excluded() { return 9; }\n");
      }
    }
    const { rows, snapshot } = await analyze();
    assert.equal(snapshot.fileCount, n ? 2 : 1);
    assert.equal(snapshot.functionCount, snapshot.fileCount + 2);
    output(rows);
  }
}

try {
  for (const dir of [home, join(repo, "src/cache"), join(repo, "spec/domains")]) mkdirSync(dir, { recursive: true });
  writeFileSync(source, initial);
  writeFileSync(ontology, data[0]);
  git("init", "-q", "--object-format=sha1");
  git("add", "src", "spec");
  register();
  const modes = { symbols, project_cli: projects, reacquire, trees, approved };
  assert.ok(Object.hasOwn(modes, process.argv[2]));
  await modes[process.argv[2]]();
} finally {
  rmSync(root, { recursive: true, force: true });
}
