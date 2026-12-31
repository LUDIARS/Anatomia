// Record how the compiled Node version builds a domain map from the declarations of a
// repository. The golden file carries the repositories, so the C++ test reads the same bytes.
import assert from "node:assert/strict";
import { mkdir, mkdtemp, readFile, realpath, rm, writeFile } from "node:fs/promises";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { frontmatterTitleOf, headingOf } from "../../../dist/map/content-sources.js";
import { extractLinks, httpSurfaces } from "../../../dist/map/links.js";
import { fetchProjectCodes, resolveProjectCodesUrl } from "../../../dist/map/project-codes.js";
import { isGeneratedProjectId, normalizeMapSources, probeProjectRoot } from "../../../dist/map/project-roots.js";
import { buildProjectDomainMap, layersForPaths, pathHintsFromPattern } from "../../../dist/map/sources.js";

const target = fileURLToPath(new URL("../../../native/tests/golden/03/map/build.json", import.meta.url));
const check = process.argv.includes("--check");
const now = () => new Date("2026-09-05T00:00:00.000Z");
const CONTENT = "spec/domains/content-sources.json";
const LAYERS = ".anatomia/layers.json";

const domain = (name, description, patterns, extra = {}) => JSON.stringify({
  name, description, presetRules: [], templateRules: [], cardTemplate: "Summarise " + name,
  membership: patterns.map(pathPattern => ({ pathPattern })), ...extra,
});
const layers = (rows, extra = {}) => JSON.stringify({
  layers: rows.map(([glob, layer]) => ({ glob, layer })), mergeCouplingThreshold: 0.5, ...extra,
});
const roster = [
  { id: "interpres", name: "Interpres", code: "Ip" }, { id: "concordia", name: "Concordia", code: "Cc" },
  { id: "self", name: "Selfish", code: "Sf" }, { id: "short", name: "Ab", code: "A" }, { id: "odd", name: "C++ (x)", code: "C+" },
  ...["one", "two", "three", "four", "five", "six"].map(id => ({ id, name: "Linked-" + id, code: "" })),
];

const full = {
  "spec/domains/kirie.domain.json": domain("kirie", "切り絵を作る。Interpres の /api/kirie/run, を使う",
    ["(^|/)src/kirie/(?:.*\\/)?[^/]+$", "^spec/feature/kirie(?:-anim|-transform)?\\.md$", "^src/kirie/deep/"]),
  "spec/domains/jump.domain.json": domain("jump", "跳躍", ["^src/jump/(a|b)\\.ts$", "^docs/[a-z]+\\.md$"],
    { specRefs: ["spec/feature/uni-jump.md", "spec/feature/none.md#x", "https://example.com/a.md", "../out.md", "no-ext"] }),
  "spec/domains/rules.domain.json": domain("rules", "規則", ["^src/"], { role: "policy" }),
  "spec/domains/broken.domain.json": "{ not json",
  "spec/feature/kirie.md": "# 切り絵 `デモ`\n\n最初の段落。Ip と Cc を使う。\nloopback 4310 で待つ。\n\n次の段落",
  "spec/feature/kirie-anim.md": "intro\n#   *動く* 切り絵  \n\n- 箇条書き\n\n> 引用\n\n本文は /api/anim/{id} と (/api/list) です。\n",
  "spec/feature/kirie-transform.md": "---\ntitle: \"変形\"\n---\n\n## 小見出しだけ\n",
  "spec/feature/uni-jump.md": "# uni-jump: トランポリン カウンター\r\n\r\n```js\ncode\n```\r\n\r\n数える。\r\n",
  "spec/feature/orphan.MD": "# 孤児 #\n\n" + "とても長い説明".repeat(60) + "\n",
  "src/kirie/a.ts": "", "src/jump/a.ts": "",
  [LAYERS]: layers([["src/kirie/**", "domain"], ["src/jump/**", "presentation"], ["src/**/*.ts", "application"], ["lib", "domain"],
    ["*.md", "docs"]]),
};
const declared = rules => ({ ...full,
  "demos/shadow_play/index.html": "", "demos/uni-jump/index.html": "", "demos/plain.demo_x/index.html": "", "demos/.hidden/a": "",
  "catalog/one/manifest.json": "{\"title\":\" 一番 \"}", "catalog/two/manifest.json": "{\"name\":\"二番\"}",
  "catalog/three/manifest.json": "{\"title\":3}", "catalog/four/manifest.json": "[", "catalog/five/readme.md": "",
  "node_modules/x/manifest.json": "{\"title\":\"見ない\"}", "node_modules/readme.md": "# 見る",
  "notes/a.md": "---\ntitle: 'メモ'\nkey: 1\n---\n# 見出し", "notes/b.md": "# 題だけ", "notes/c.md": "---\ntitle:\n---\n",
  "tools/kirie_transform.mjs": "", "tools/shadow-play.test.mjs": "",
  [CONTENT]: typeof rules === "string" ? rules : JSON.stringify(rules) });
const rule = (glob, nameFrom) => ({ glob, nameFrom });

const builds = [
  { name: "empty", files: { "readme.txt": "" } },
  { name: "headings", files: full, roster },
  { name: "headings without roster", files: full, rosterError: "offline" },
  { name: "every rule", roster, files: declared([rule("demos/*/", "dirname"), rule("catalog/*", "manifest.json:title"),
    rule("notes/*.md", "frontmatter:title"), rule("notes/*.md", "h1"), rule("spec/feature/*.md", "h1"), rule("tools/*", "dirname"),
    rule("**/*.md", "h1")]) },
  { name: "headings before folders", files: declared({ sources: [rule("spec/feature/*.md", "h1"), rule("demos/**/", "dirname")] }) },
  { name: "own ontology", files: { "onto/a.domain.json": domain("a", "甲", ["^x$"]) }, ontology: "onto" },
  { name: "no declared rules", files: declared([]) },
  ...[["not json", "{"], ["object", "{}"], ["null", "null"], ["number", "1"], ["bad name", [rule("a", "h2")]], ["absolute", [rule("a", "h1"), rule("/a", "h1")]],
    ["drive", [rule("C:\\a", "h1")]], ["parent", [rule("a/../b", "h1")]], ["empty glob", [rule("", "h1")]], ["null rule", [null]],
    ["long glob", [rule("a".repeat(1025), "h1")]], ["many", Array(65).fill(rule("a", "h1"))]]
    .map(([name, rules]) => ({ name: "rules " + name, files: { [CONTENT]: typeof rules === "string" ? rules : JSON.stringify(rules) } })),
  { name: "rules folder", files: { [CONTENT + "/a"]: "" } },
  ...[["layers not json", "{"], ["layers wrong", "{\"layers\":1}"], ["layers empty", layers([])]]
    .map(([name, text]) => ({ name, files: { [LAYERS]: text } })),
];

const patterns = [
  "^src/a.ts$", "^src/a\\.ts$", "(^|/)src/x/[^/]+$", "^src/x/(?:.*\\/)?[^/]+$", "^src/x/.*$", "^src/x/", "^src/x", "^src/(a|b|)/c$",
  "^src/(?:a|b)?/c$", "^(a|b)(c|d)(e|f)(g|h)(i|j)$", "^(a|b)(c|d)(e|f)(g|h)(i|j)(k|l)$", "^test/uni-[a-z]+\\.mjs$", "^a\\d$", "^a\\-b\\/c$",
  "^/abs$", "^\\.\\./x$", "^a/\\./b$", "^a//b$", "^C:/x$", "", "^", "$", "^(a", "^(a|(b))$", "^(a\\|b|c)$", "^(a|b)+$", "^(a|b){2}$",
  "^src/x/**", "^src/x/.+", "^src/x/.*\\.ts$", "^spec/feature/a\\.md$", "^a/$", "^a///$", "^src/x/[^/]*$", "^(?=a)b$", "^(?:a)$",
  "^a\\\\b$", "^日本/(語|字)\\.md$", "^a b/c$", "^src/x\\", "^(a\\d|b)$", "^a|b$",
];
const texts = [
  "", "Interpres と interpres", "xIpx Ip", "Ip", "_Ip Ip_", "Cc,Ip", "Linked-one Linked-two Linked-three Linked-four Linked-five Linked-six Linked-seven Ip",
  "Selfish Sf", "C++ (x) と C+", "loopback 80 loopback:4310 LOOPBACK  : 99999 loopback 7 loopback 123456",
  "/api/a. `/api/b/:id`, \"/api/c-d_e\" '/api/f/' (/api/g) x/api/h /api/ /api/a 「/api/i」", "loopback 80\n/api/z", "A と Ab",
];
const markdown = [
  "# a", "#a", " # a", "#\ta  ", "x\n# b\n# c", "# `*#`\n# d", "## a", "# a #", "\r\n# r\r\n", "# ", "#  \n# e", "---\ntitle: a\n---", "---\r\ntitle: \"b\"\r\n---",
  "---\nx: 1\ntitle: 'c\n---", "---\ntitle: \"\"\n---", "---\ntitle:\n---", "---\ntitle:   d e  \nmore\n---\n", " ---\ntitle: f\n---", "---\nsubtitle: g\n title: h\n---",
  "---\ntitle:i\n---", "---\ntitle: j", "﻿# k", "#　全角", "# a b",
];
const replies = [
  [200, "[]"], [200, "[{\"id\":\"A\",\"name\":\" Alpha \",\"code\":\" Al \"},{\"name\":\"B Name\",\"short\":\"Bn\"},{\"id\":\"x\"},{\"name\":\"\"},1,null]"],
  [200, "{\"projects\":[{\"name\":\"Gamma\",\"shortCode\":\"Gm\",\"code\":7}]}"], [200, "{\"codes\":[{\"name\":\"Delta\"}]}"],
  [200, "{\"items\":[{\"name\":\"Eps\",\"code\":\"E\"}]}"], [200, "{}"], [200, "null"], [200, "{"], [404, "[]"], [500, ""],
];
const environments = [
  {}, { CONCORDIA_URL: "" }, { CONCORDIA_URL: "  http://localhost:4000//  " }, { CONCORDIA_URL: "http://host/base/" }, { CONCORDIA_URL: "ftp://host" },
  { CONCORDIA_URL: "host:4000" }, { CONCORDIA_URL: "://" }, { CONCORDIA_URL: "HTTPS://Example.COM:443/x?y#z" },
];
const urls = ["", " http://a/b ", "https://a", "file:///x", "nope", "http://a b/"];

async function writeTree(root, files) {
  await mkdir(root, { recursive: true });
  for (const [rel, text] of Object.entries(files)) {
    await mkdir(dirname(join(root, rel)), { recursive: true });
    await writeFile(join(root, rel), text);
  }
}

async function build(root) {
  const out = [];
  for (const [at, row] of builds.entries()) {
    const rootPath = join(root, "repo" + at);
    await writeTree(rootPath, row.files);
    const project = { id: "self", rootPath, ...(row.ontology ? { ontologyDir: join(rootPath, row.ontology) } : {}) };
    const options = { now, roster: row.roster ?? [], rosterError: row.rosterError ?? null };
    out.push({ ...row, map: await buildProjectDomainMap(project, options) });
  }
  return out;
}

// Registered roots: what is left of a deleted worktree, a missing one and folded duplicates.
async function roots(root) {
  const files = { "gone-cache/.anatomia/a": "", "alive/a": "", "alive/sub/b": "", "bare/.git/HEAD": "ref: refs/heads/main\n",
    "bare/.git/objects/.keep": "", "bare/.git/refs/.keep": "", "bare/x/y": "",
    "tree/.git": "gitdir: <root>/bare/.git/worktrees/tree\n", "tree/x/y": "",
    "bare/.git/worktrees/tree/HEAD": "ref: refs/heads/other\n", "bare/.git/worktrees/tree/commondir": "../..\n",
    "bare/.git/worktrees/tree/gitdir": "<root>/tree/.git\n", "file": "" };
  await writeTree(root, Object.fromEntries(Object.entries(files).map(([rel, text]) => [rel, text.replaceAll("<root>", root)])));
  const names = ["gone-cache", "missing", "alive", "alive/sub", "bare", "bare/x", "tree", "tree/x", "file"];
  const probes = [];
  for (const name of names) {
    const probe = await probeProjectRoot(join(root, name));
    probes.push({ name, ...probe });
  }
  const ids = [["longer-name", "bare"], ["tree", "tree"], ["name-0123456789ab", "bare"], ["zed", "bare"], ["abc", "bare"], ["gone", "gone-cache"],
    ["lost", "missing"], ["lost-2", "missing"], ["alive", "alive"], ["sub", "alive/sub"], ["treex", "tree/x"]];
  const { sources, notes } = await normalizeMapSources(ids.map(([id, name]) => ({ id, rootPath: join(root, name) })));
  return { files, probes, ids, kept: sources.map(source => source.id), notes,
    generated: ["a-0123456789ab", "a-0123456789abc", "a-0123456789AB", "-0123456789ab", "0123456789ab", "a"].map(id => [id, isGeneratedProjectId(id)]) };
}

async function rosters() {
  const out = [];
  for (const [status, body] of replies) {
    const fetchImpl = async () => new Response(body, { status });
    out.push({ status, body, roster: await fetchProjectCodes({ url: "http://roster.invalid/", fetchImpl }) });
  }
  for (const name of ["AbortError", "TypeError"]) {
    const fetchImpl = async () => { throw Object.assign(new Error("x"), { name }); };
    out.push({ failure: name, roster: await fetchProjectCodes({ url: "http://roster.invalid/", fetchImpl }) });
  }
  out.push({ missing: true, roster: await fetchProjectCodes({ env: {} }) });
  return { fetched: out, environments: environments.map(env => ({ env, url: resolveProjectCodesUrl({ env }) })),
    urls: urls.map(url => ({ given: url, url: resolveProjectCodesUrl({ url, env: {} }) })) };
}

const root = await realpath(await mkdtemp(join(tmpdir(), "anatomia-map-build-")));
const warn = console.warn;
console.warn = () => {};
try {
  const config = JSON.parse(full[LAYERS]);
  const paths = [[], ["src/kirie"], ["src/jump/a.ts"], ["src"], ["lib/x"], ["library"], ["src/kirie/deep", "src/jump"], ["readme.md"], ["docs/readme.md"]];
  const data = {
    builds: await build(root), patterns: patterns.map(pattern => ({ pattern, hints: pathHintsFromPattern(pattern) })),
    links: texts.map(text => ({ text, links: extractLinks(text, roster, "self"), surfaces: httpSurfaces(text) })), roster,
    markdown: markdown.map(text => ({ text, heading: headingOf(text), title: frontmatterTitleOf(text) })),
    layers: { config, cases: paths.map(row => ({ paths: row, layers: layersForPaths(config, row) })) },
    roots: await roots(join(root, "roots")), codes: await rosters(),
  };
  const text = JSON.stringify(data, null, 1).replaceAll(join(root, "roots"), "<root>").replaceAll(root, "<tmp>") + "\n";
  if (check) assert.equal(await readFile(target, "utf8"), text, "Golden differs: 03/map/build.json");
  else {
    await mkdir(dirname(target), { recursive: true });
    await writeFile(target, text);
  }
  console.log("map build: %d repositories, %d patterns, %d texts", data.builds.length, patterns.length, texts.length);
} finally {
  console.warn = warn;
  await rm(root, { recursive: true, force: true });
}
