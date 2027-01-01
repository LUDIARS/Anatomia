// Every launcher gets a new project, registry, home and Git configuration.
import assert from "node:assert/strict";
import { execFileSync, spawn } from "node:child_process";
import { cpSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { restoreFixtures } from "./analysis.mjs";

export const root = resolve(import.meta.dirname, "../..");
export const task = "会計 checkout";
export const diff = "--- a/src/checkout.ts\n+++ b/src/checkout.ts\n@@ -5 +5 @@\n-  return { label, total: discount(price) };\n+  return { label, total: discount(price + 1) };\n";
export const anchor = "f700f5d85a3c74a0";
export const date = "2026-01-02T03:04:05.000Z";

export function save(file, data) {
  mkdirSync(dirname(file), { recursive: true });
  writeFileSync(file, JSON.stringify(data, null, 2) + "\n", { flag: "wx" });
}

export function seedRepo(repo) {
  const base = mkdtempSync(join(tmpdir(), "entry-source-"));
  try {
    restoreFixtures(join(base, "inputs"));
    cpSync(join(base, "inputs/native/tests/fixtures/market"), repo, { recursive: true, errorOnExist: true, force: false });
  } finally {
    rmSync(base, { recursive: true, force: true });
  }
}

export function projectRecord(repo) {
  return { version: 1, selected: "market", projects: [
    { id: "market", name: "Market", rootPath: repo, addedAt: date },
  ] };
}

export function environment(dir) {
  const home = join(dir, "home");
  mkdirSync(home);
  return {
    PATH: process.env.PATH, HOME: home, USERPROFILE: home, TMPDIR: dir, TEMP: dir, TMP: dir,
    TZ: "UTC", LANG: "en_US.UTF-8", LC_ALL: "C.UTF-8",
    GIT_CONFIG_GLOBAL: "/dev/null", GIT_CONFIG_NOSYSTEM: "1",
    ANATOMIA_HOME: home, ANATOMIA_VESTIGIUM: "0", ANATOMIA_IDLE_SHUTDOWN_MS: "100",
    ANATOMIA_LLM_BACKEND: "anthropic", ANTHROPIC_API_KEY: "fixture-only",
    ANTHROPIC_BASE_URL: "https://replay.invalid", ANATOMIA_LLM_MODEL: "claude-opus-4-8",
    ANATOMIA_INTEGRAL_JUDGE_MODEL: "claude-opus-4-8", ANATOMIA_RETUNE_MODEL: "claude-opus-4-8",
    ANATOMIA_SEARCH_MODEL: "claude-opus-4-8", ANATOMIA_AUGUR_DIR: join(dir, "no-augur"),
  };
}

export async function isolated(run, git = false) {
  const dir = mkdtempSync(join(tmpdir(), "entry-"));
  try {
    const repo = join(dir, "market");
    seedRepo(repo);
    // OKF otherwise derives a provisional id from the random absolute path.
    const md = join(repo, "spec/feature/market.md");
    const header = ["---", "type: feature", "title: Market", "service: market", "x-anatomia:",
      "  kind: specification", "  id: spec:market/checkout", "---", ""].join("\n");
    writeFileSync(md, header + readFileSync(md, "utf8"));
    save(join(repo, ".anatomia/entrypoints.json"), { include: [{ namePattern: "^start$" }] });
    const env = environment(dir);
    save(join(env.ANATOMIA_HOME, "projects.json"), projectRecord(git === "server" ? "market" : repo));
    if (git) {
      const runGit = (...args) => execFileSync("git", args, { cwd: repo, env: {
        ...env, GIT_AUTHOR_DATE: date, GIT_COMMITTER_DATE: date,
        GIT_AUTHOR_NAME: "Fixture", GIT_COMMITTER_NAME: "Fixture",
        GIT_AUTHOR_EMAIL: "fixture@example.invalid", GIT_COMMITTER_EMAIL: "fixture@example.invalid",
      } });
      runGit("init", "-q", "--initial-branch=fixture", "--object-format=sha1");
      runGit("add", "src", "spec");
      runGit("commit", "-qm", "market");
    }
    if (git === "diff") {
      const file = join(repo, "src/checkout.ts");
      writeFileSync(file, readFileSync(file, "utf8").replace("discount(price)", "discount(price + 1)"));
    }
    return await run({ dir, repo, env });
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

function maskFixtureRoot(text, path, placeholder) {
  const windows = /^(?:[A-Za-z]:[\\/]|\\\\)/.test(path);
  const roots = windows ? [...new Set([path, path.replaceAll("\\", "/")])] : [path];
  const separators = windows ? "[\\\\/]" : "/";
  const escape = value => value.replace(/[.*+?^$\x7b\x7d()|[\]\\]/g, "\\$&");

  function maskPath(value) {
    for (const root of roots) {
      const tail = value.slice(root.length);
      if (value.startsWith(root) && (!tail || new RegExp("^" + separators).test(tail))) {
        return placeholder + (windows ? tail.replaceAll("\\", "/") : tail);
      }
    }
    return value;
  }

  function maskStructured(output) {
    if (!/^\s*[[{"]/.test(output)) return null;
    try {
      JSON.parse(output);
    } catch {
      return null;
    }
    // Keep the original JSON formatting, key order and all untouched escapes.
    return output.replace(/"(?:[^"\\]|\\[\s\S])*"/g, (token, offset) => {
      if (/^\s*:/.test(output.slice(offset + token.length))) return token;
      const value = JSON.parse(token);
      const path = maskPath(value);
      if (path !== value) return JSON.stringify(path);
      // Node's filesystem errors embed a quoted filename in the error value.
      const diagnostic = value.replace(/(\bENOENT: no such file or directory, (?:open|lstat) ')([^'\r\n]+)(')/g,
        (_match, prefix, filename, quote) => prefix + maskPath(filename) + quote);
      if (diagnostic !== value) return JSON.stringify(diagnostic);
      const nested = maskStructured(value);
      return nested !== null && nested !== value ? JSON.stringify(nested) : token;
    });
  }

  const structured = maskStructured(text);
  if (structured !== null) return structured;
  return text.replace(/^.*$/gm, line => {
    const jsonLine = maskStructured(line);
    if (jsonLine !== null) return jsonLine;
    for (const root of roots) {
      const literal = escape(root);
      if (line === root) return placeholder;
      // In diagnostics only an explicitly quoted root or a root followed by
      // a path separator is unambiguous. Punctuation and spaces can be part
      // of the name of a sibling directory.
      line = line.replace(new RegExp("([\"'\\x60])" + literal + "\\1", "g"),
        (_match, quote) => quote + placeholder + quote);
      const tail = windows ? "([\\\\/][^\\s\"'\\x60<>|]*?)" + "(?=$|[\\s\"'\\x60<>|])" : "(/)";
      const child = new RegExp("(^|[\\s\"'\\x60(=\\[:,])" + literal + tail, "g");
      line = line.replace(child, (_match, prefix, suffix) =>
        prefix + placeholder + (windows ? suffix.replaceAll("\\", "/") : suffix));
    }
    return line;
  });
}

// Keep whitespace, line endings, exit status, file contents and error messages.
export function mask(text, dir) {
  return maskFixtureRoot(maskFixtureRoot(text, dir, "<CASE>"), root, "<ANATOMIA>")
    // A Node stack names Node's own source lines, which move between patch releases.
    .replaceAll(/\n {4}at [^\n]*/g, "")
    .replaceAll(/(elapsed )\d+ms/g, "$1<TIME>ms")
    .replaceAll(/("elapsedMs": *)\d+(?:\.\d+)?/g, '$1"<TIME>"')
    .replaceAll(/\b20\d\d-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z/g, value => value === date ? value : "<TIME>");
}

// A box with `exe` runs that native executable with the same arguments instead of the script.
export function launch({ repo, env, cwd = repo, exe }, script, args) {
  if (exe) return spawn(exe, args, { env, cwd, stdio: ["pipe", "pipe", "pipe"], timeout: 120_000 });
  const replay = pathToFileURL(join(import.meta.dirname, "entry-replay.mjs")).href;
  return spawn(process.execPath, ["--import", replay, resolve(root, script), ...args], {
    env, cwd, stdio: ["pipe", "pipe", "pipe"], timeout: 120_000,
  });
}

export async function capture(box, script, args, input = "") {
  const child = launch(box, script, args);
  const stdout = [], stderr = [];
  child.stdout.on("data", b => stdout.push(b));
  child.stderr.on("data", b => stderr.push(b));
  const status = new Promise((resolve, reject) => {
    child.once("error", reject);
    child.once("close", (code, signal) => signal ? reject(new Error(script + " " + signal)) : resolve(code));
  });
  child.stdin.on("error", () => {}); // The command may exit without reading its input.
  child.stdin.end(input);
  const exitCode = await status;
  const read = parts => mask(Buffer.concat(parts).toString("utf8"), box.dir);
  return { stdout: read(stdout), stderr: read(stderr), exitCode };
}

export function replayed(dir) {
  const trace = readFileSync(join(dir, "replay.jsonl"), "utf8").trim();
  const calls = trace ? trace.split("\n").map(line => JSON.parse(line)) : [];
  assert.ok(calls.every(c => !c.error), JSON.stringify(calls.filter(c => c.error)));
  return calls.map(c => c.response);
}
