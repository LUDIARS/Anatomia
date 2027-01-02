// Run after npm run build. The mounted Hono routes work on a real registry and real files. Only
// the model and the Discord transport are scripted, and both see what the native test must send.
import assert from "node:assert/strict";
import { existsSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { Hono } from "hono";

assert.equal(process.versions.node.split(".")[0], "22");
const args = process.argv.slice(2);
const check = args.length === 1 && args[0] === "--check";
const hostReference = args.length === 2 && args[0] === "--host-reference" ? resolve(args[1]) : null;
assert.ok(args.length === 0 || check || hostReference, "usage: 10-flow.mjs [--check|--host-reference <file>]");
const root = resolve(import.meta.dirname, "../../..");
for (const key of Object.keys(process.env)) if (/^(ANATOMIA_|ANTHROPIC_|VESTIGIUM_)/.test(key)) delete process.env[key];
process.env.ANATOMIA_VESTIGIUM = "0";
process.env.ANATOMIA_LLM_BACKEND = "stub";
const { ProjectManager } = await import("../../../dist/project/manager.js");
const { createMemoryStore } = await import("../../../dist/cache/store.js");
const { createDiscordAttachmentLoader } = await import("../../../dist/adapters/web/discord-attachment.js");
const { mountFlowRoutes } = await import("../../../dist/adapters/web/routes/flow.js");

const domain = (name, extra = {}) => JSON.stringify({ name, description: name + " の説明", presetRules: [], templateRules: [], membership: [{ pathPattern: "(^|/)src/cart/" }], ...extra }, null, 2) + "\n";
const files = {
  "src/cart/cart.ts": "export function add(n: number) { return n + 1; }\nexport function remove(n: number) { return add(n) - 2; }\nexport function total(n: number) { return remove(add(n)); }\n",
  "src/stock/stock.ts": "export function reserve(n: number) { return check(n); }\nexport function check(n: number) { return n > 0; }\nexport function release(n: number) { return check(n); }\nexport function audit() { return reserve(1); }\n",
  "src/log.ts": "export function log() { return 1; }\n",
  "spec/feature/shop.md": "# 店\n\n店の説明。\n\n## 買い物かご\n\n品物を足す。合計を出す。\n\n## 在庫 / 引き当て\n\n在庫を確保する。\n",
  "spec/domains/cart.domain.json": domain("cart", { source: "manual", note: "人が書いた項目", specRefs: ["買い物かご"] }),
};
const suggestion = [
  { name: " stock ", description: "在庫", pathPatterns: ["(^|/)src/stock/"], namePatterns: ["^reserve$"], specRefs: ["在庫"], mechanics: [], rationale: "在庫の関数" },
  { name: "cart", description: "かご", pathPatterns: ["(^|/)src/cart/"] },
  { description: "名前なし" }, "text", null,
];
const orphan = { name: "stock", description: "在庫の引き当て", rationale: "まとまっている", responsibilities: [" 確保 ", "", 3], inScope: ["在庫"], outOfScope: "かご",
  dependencies: [], acceptanceCriteria: ["足りないときは断る"], assumptions: [null], openQuestions: ["単位"], specRefs: ["無い", "在庫 / 引き当て", "店"], mechanics: ["reserve"] };
const post = (path, body, extra = {}) => ({ method: "POST", path, body: typeof body === "string" ? body : JSON.stringify(body), ...extra });
const get = (path, query = "") => ({ method: "GET", path, query });
const own = "/api/projects/shop/flow/";
const json = response => JSON.parse(response.text);
const approve = (draft, extra = {}) => ({ confirmApply: true, snapshotId: json(draft).snapshotId, drafts: json(draft).drafts, overrideNames: [], ...extra });

// Each scenario starts from the same files. A step is a request, or a change to the files.
const scenarios = {
  async drafts(run) {
    await run(get(own + "drafts"));
    for (const path of ["drafts", "orphans"]) await run(get("/api/projects/none/flow/" + path));
    for (const path of ["draft", "apply", "orphan-proposals", "orphan-apply"]) await run(post("/api/projects/none/flow/" + path, {}));
    for (const query of ["", "dir=", "dir=repo%2Fspec%2Fdomains", "dir=nowhere"]) await run(get("/api/flow/drafts", query));
    for (const body of [{ noLlm: true }, "", "{", "[]", "7", "null", { noLlm: 1 }]) await run(post(own + "draft", body));
    for (const only of [["店"], ["買い物かご", 7, null, ["店"]], [], "店", [""]]) await run(post(own + "draft", { noLlm: true, only }));
    await run(post(own + "draft", { only: ["cart"] }));
    for (const body of [{}, "", "{", "null", "[]", "3", { repoPath: 1 }, { repoPath: "" }, { specPath: "repo/spec/feature/shop.md" },
      { specPath: "repo/spec/feature/shop.md", dir: "" }, { specPath: "repo/spec/feature/shop.md", dir: 4 },
      { specPath: "repo/spec/feature/shop.md", dir: "repo/spec/domains", noLlm: true }, { specPath: "none.md", dir: "elsewhere", noLlm: true },
      { repoPath: "repo", noLlm: true }, { repoPath: "repo", dir: "elsewhere", noLlm: true, only: ["店"] }, { repoPath: "repo", dir: "", noLlm: true },
    ]) await run(post("/api/flow/draft", body));
  },
  async model(run) {
    for (const reply of ["no list", "[1, 2", "x [] y", JSON.stringify([{ name: "a/b", description: "" }]), JSON.stringify([{ name: "unassigned" }]), { error: "model stopped" }]) {
      await run({ write: "repo/spec/feature/more.md", text: `# 追加 ${JSON.stringify(reply).length}\n\n本文\n` });
      await run(post(own + "draft", {}, { replies: [reply] }));
    }
  },
  async broken(run) {
    await run({ write: "repo/spec/domains/broken.domain.json", text: "{" });
    await run(get(own + "drafts"));
    await run(post(own + "draft", { noLlm: true }));
    await run(get(own + "orphans"));
    await run(get("/api/flow/drafts", "dir=repo/spec/domains"));
  },
  async approval(run) {
    const draft = await run(post(own + "draft", {}, { replies: ["見つけた物です。\n" + JSON.stringify(suggestion) + "\n以上"] }));
    const { drafts, snapshotId } = json(draft);
    const apply = (body, extra) => run(post(own + "apply", body, extra));
    for (const body of ["", "null", "[]", {}, { confirmApply: "true" }, { confirmApply: true, manualNames: [] }, { confirmApply: true, force: false },
      { confirmApply: true }, { confirmApply: true, drafts: {} }, { confirmApply: true, drafts: [7] }, { confirmApply: true, drafts: [null] },
      ...[{}, { name: " " }, { name: "a" }, { name: "a", description: "b", pathPatterns: "x" }, { name: "a", description: "b", pathPatterns: ["("] },
        { name: "a", description: "b", namePatterns: ["ok", "(?i)x"] }, { name: "a", description: "b", specRefs: [1] }, { name: "a", description: "b", mechanics: ["m", " "] },
      ].map(item => ({ confirmApply: true, drafts: [drafts[0], item] })),
      { confirmApply: true, drafts: [drafts[0], drafts[0]] },
      { confirmApply: true, drafts }, { confirmApply: true, drafts, overrideNames: ["a", "a"] }, { confirmApply: true, drafts, overrideNames: ["a", 1] },
      { confirmApply: true, drafts, overrideNames: [] }, { confirmApply: true, drafts, overrideNames: [], snapshotId: " " },
      ...[0, 1.5, "x", "2x", true, [], [2], [1, 2], {}, false].map(minGroupFunctions => ({ ...approve(draft), snapshotId: "old", minGroupFunctions })),
      approve(draft, { snapshotId: "old" }), approve(draft), approve(draft, { overrideNames: ["unknown"] }),
    ]) await apply(body);
    for (const query of ["", "minGroupFunctions=0"]) await run(get(own + "orphans", query));
    await apply(approve(draft, { overrideNames: ["cart"], snapshotId: ` ${snapshotId} `, minGroupFunctions: "2" }));
    await run(get(own + "drafts"));
    await apply(approve(draft, { overrideNames: ["cart"] }));
    const again = await run(post(own + "draft", { noLlm: true, only: ["買い物かご"] }));
    await apply(approve(again));
    await run(get(own + "orphans"));
    await run({ write: "repo/spec/domains/cart.domain.json", text: domain("cart") });
    await run(get(own + "orphans"));
    await run(post(own + "orphan-proposals", {}));
  },
  async orphans(run) {
    const only = { only: ["cart"] };
    const draft = await run(post(own + "draft", only, { replies: [JSON.stringify(suggestion)] }));
    await run(post(own + "apply", approve(draft, { overrideNames: ["cart"] })));
    for (const query of ["", "minGroupFunctions=", "minGroupFunctions=5", "minGroupFunctions=0", "minGroupFunctions=abc", "minGroupFunctions=0x3", "minGroupFunctions=1"]) await run(get(own + "orphans", query));
    const ask = (body, extra) => run(post(own + "orphan-proposals", body, extra));
    const { investigation } = json(await run(get(own + "orphans")));
    const { snapshotId } = investigation;
    for (const body of ["", "null", {}, { snapshotId: 3 }, { snapshotId: "old" }, { minGroupFunctions: -1 }, { snapshotId, minGroupFunctions: 50 },
      { snapshotId, groupIds: "x" }, { snapshotId, groupIds: ["x"] }, { snapshotId, groupIds: ["", "x"] }]) await ask(body);
    await ask({ snapshotId }, { stub: true });
    for (const reply of ["none", "{", '{"name": }', '{"name":"stock"}', '{"name":"stock",}', "{'name':1}", { error: "model stopped" }]) await ask({ snapshotId }, { replies: [reply] });
    const proposed = await ask({ snapshotId, groupIds: [investigation.candidateGroups[0].groupId] }, { replies: ["以下\n" + JSON.stringify(orphan)] });
    await ask({ snapshotId, groupIds: null });
    const [proposal] = json(proposed).proposals;
    const good = { ...proposal, humanSupplement: " 人の補足\n\n二段目 " };
    const apply = body => run(post(own + "orphan-apply", body));
    const body = { confirmApply: true, snapshotId, proposals: [good] };
    for (const wrong of ["", "null", {}, { confirmApply: true }, { ...body, proposals: {} }, { ...body, proposals: [3] }, { ...body, proposals: [[]] },
      { ...body, proposals: [proposal] }, ...["spec", "evidence", "proposalId", "snapshotId", "specSnapshotId", "groupId", "domain"].map(key => ({ ...body, proposals: [{ ...good, [key]: undefined }] })),
      { ...body, proposals: [{ ...good, spec: [] }] }, { ...body, proposals: [{ ...good, evidence: [1] }] },
      ...[["line", 0], ["line", "1"], ["endLine", 1.5], ["enclosingType", undefined], ["enclosingType", ""], ["anchor", ""], ["name", 1], ["signature", " "], ["signatureShape", null], ["file", undefined]]
        .map(([key, value]) => ({ ...body, proposals: [{ ...good, evidence: [{ ...good.evidence[0], [key]: value }] }] })),
      ...[["title", ""], ["purpose", 1], ["responsibilities", "x"], ["openQuestions", [""]]].map(([key, value]) => ({ ...body, proposals: [{ ...good, spec: { ...good.spec, [key]: value } }] })),
      { ...body, proposals: [{ ...good, domain: { ...good.domain, pathPatterns: ["["] } }] },
      { ...body, snapshotId: "" }, { ...body, minGroupFunctions: 0 }, { ...body, snapshotId: "old" }, { ...body, proposals: [] },
      { ...body, proposals: [good, good] }, { ...body, proposals: [{ ...good, specSnapshotId: "old" }] }, { ...body, proposals: [{ ...good, snapshotId: "old" }] },
      { ...body, proposals: [{ ...good, groupId: "other" }] },
      { ...body, proposals: [{ ...good, evidence: [] }] }, { ...body, proposals: [{ ...good, evidence: [{ ...good.evidence[0], line: 9 }] }] },
      { ...body, proposals: [{ ...good, domain: { ...good.domain, name: "cart" } }] }, { ...body, minGroupFunctions: 50 },
    ]) await apply(wrong);
    await apply(body);
    await run(get(own + "drafts"));
    await run(get(own + "orphans"));
    await apply(body);
  },
  async changedSpec(run) {
    const draft = await run(post(own + "draft", { noLlm: true, only: ["店"] }));
    await run({ write: "repo/spec/feature/shop.md", text: "# 店\n\n変えた説明。\n" });
    await run(post(own + "apply", approve(draft)));
    const next = await run(post(own + "draft", { noLlm: true, only: ["店"] }));
    await run({ write: "repo/src/cart/cart.ts", text: "// 文だけの変更\n" + files["src/cart/cart.ts"] });
    await run(post(own + "apply", approve(next)));
  },
  async registered(run) {
    await run({ write: "repo/own/cart.json", text: domain("cart") });
    await run(get(own + "drafts"));
    const draft = await run(post(own + "draft", { noLlm: true, only: ["店"] }));
    await run(post(own + "apply", approve(draft)));
    await run({ remove: "repo/own" });
    await run(get(own + "drafts"));
  },
  async discord(run) {
    const url = "https://discord.com/channels/123456789012345678/223456789012345678/323456789012345678";
    const cdn = "https://cdn.discordapp.com/attachments/1/2/shop.md?ex=1&is=2&hm=3";
    const text = "# 掲示板\n\n投稿の仕様。\n\n## 検索\n\n探す。\n";
    const file = { id: "900", filename: "仕様 a/b.md", size: 30, url: cdn, content_type: "text/markdown; charset=utf-8" };
    const message = (...attachments) => ({ status: 200, body: JSON.stringify({ id: "3", channel_id: "2", attachments }) });
    const send = (fetches, body = {}, path = "/api/flow/draft") => run(post(path, { discordMessageUrl: url, dir: "repo/spec/domains", noLlm: true, ...body }, { fetches }));
    await run(post("/api/flow/draft", { discordMessageUrl: url, dir: "x" }));
    await run(post("/api/flow/draft", { discordMessageUrl: url }));
    await run(post(own + "draft", { discordMessageUrl: url }));
    for (const value of [null, "", " ", 5, "text", "/channels/1/2", "http://discord.com/channels/1/2", "https://discord.example/channels/1/2", "https://discord.com", "https://discord.com/channels/1",
      "https://discord.com/users/1/2", url + "/4", "https://discord.com/channels/@me/12345/323456789012345678", "https://discord.com/channels/@me/223456789012345678/3234567890123456789012345"]) await send([], { discordMessageUrl: value });
    for (const extra of [{ attachmentId: "" }, { attachmentName: 4 }]) await send([], extra);
    for (const status of [404, 401, 500, 302]) await send([{ status, body: "{}" }]);
    for (const body of ["", "null", "3", "[]", "{}", '{"attachments":{}}']) await send([{ status: 200, body }]);
    await send([{ failure: true }]);
    for (const list of [[], [{ ...file, id: 1 }], [null, 3], [{ ...file, filename: "a.png", content_type: "image/png" }], [{ ...file, filename: "a.png", content_type: null }],
      [file, { ...file, id: "901", filename: "b.TXT" }], [{ ...file, size: "30" }], [{ ...file, size: -1 }], [{ ...file, size: 1.5 }], [{ ...file, size: undefined }], [{ ...file, size: 201 }],
      [{ ...file, url: "text" }], [{ ...file, url: "http://cdn.discordapp.com/a" }], [{ ...file, url: "https://files.example/a" }]]) await send([message(...list)]);
    const both = [file, { ...file, id: "901", filename: "b.TXT", content_type: undefined }];
    await send([message(...both), { status: 200, body: text }], { attachmentId: "901" });
    await send([message(...both), { status: 200, body: text }], { attachmentName: " 仕様 a/b.md " });
    await send([message(...both)], { attachmentId: "901", attachmentName: "c" });
    await send([message({ ...file, filename: "a.bin", content_type: "TEXT/plain" }), { status: 200, body: "\ufeff" + text }]);
    for (const status of [403, 304]) await send([message(file), { status, body: status === 304 ? null : "x" }]);
    await send([message(file), { failure: true }]);
    await send([message(file), { status: 200, body: "a".repeat(201) }]);
    await send([message(file), { status: 200, bytes: [0xff, 0x41] }]);
    const hop = location => ({ status: 302, headers: { location }, body: "" });
    await send([message(file), hop("https://media.discordapp.net/x.md?a=1"), hop("/y.md"), { status: 200, body: text }]);
    await send([message(file), { status: 301, body: "" }]);
    await send([message(file), hop("https://files.example/x")]);
    await send([message(file), hop("http://media.discordapp.net/x")]);
    await send([message(file), hop("https://[")]);
    await send([message(file), ...[1, 2, 3, 4].map(i => hop("/" + i))]);
    const draft = await send([message(file), { status: 200, body: text }], {}, own + "draft");
    await run(post(own + "apply", approve(draft)));
  },
  async single(run) {
    for (const path of ["drafts", "orphans"]) await run(get(own + path));
    for (const path of ["draft", "apply", "orphan-proposals", "orphan-apply"]) await run(post(own + path, {}));
  },
};

// The tree fingerprint covers modification times, so it differs on every run.
const mask = (text, base) => text.replaceAll(JSON.stringify(base).slice(1, -1), "<CASE>").replaceAll(base, "<CASE>").replaceAll(/\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z/g, "<TIME>").replaceAll(/("lastFingerprint": ")[0-9a-f]{32}/g, "$1<TREE>");
const tree = folder => existsSync(folder) ? Object.fromEntries(readdirSync(folder, { recursive: true, withFileTypes: true }).filter(entry => entry.isFile())
  .map(entry => join(entry.parentPath, entry.name)).sort().map(path => [path, readFileSync(path, "utf8")])) : {};

async function record(name, base) {
  const registry = { version: 1, selected: "shop", projects: [{ id: "shop", name: "Shop", rootPath: "repo", addedAt: "2026-01-02T03:04:05.000Z",
    ...(name === "registered" ? { ontologyDir: "repo/own" } : {}) }] };
  const inputs = { ...Object.fromEntries(Object.entries(files).map(([path, text]) => ["repo/" + path, text])), "home/projects.json": JSON.stringify(registry) };
  const write = (path, text) => { mkdirSync(dirname(path), { recursive: true }); writeFileSync(path, text); };
  for (const [path, text] of Object.entries(inputs)) write(path, text);
  const manager = name === "single" ? null : await ProjectManager.load({ homeDir: "home" });
  const caches = { draftCache: createMemoryStore(), orphanProposalCache: createMemoryStore() };
  const steps = [];
  async function run(step) {
    if (!step.method) {
      if (step.remove) rmSync(step.remove, { recursive: true });
      else write(step.write, step.text);
      steps.push(step);
      return;
    }
    const app = new Hono();
    const replies = [...step.replies ?? []], prompts = [];
    const fetches = [...step.fetches ?? []], requests = [];
    const fetchImpl = async (url, init) => {
      requests.push({ url: String(url), redirect: init.redirect, headers: init.headers });
      const answer = fetches.shift();
      assert.ok(answer, "unexpected request " + url);
      if (answer.failure) throw new TypeError("fetch failed");
      return new Response(answer.bytes ? Buffer.from(answer.bytes) : answer.body, { status: answer.status, headers: answer.headers });
    };
    mountFlowRoutes(app, { manager, ...caches,
      ...(step.stub || name === "single" ? { draftLlm: async () => assert.fail(), draftModelId: "stub-llm" } : { draftModelId: "fixture-model", draftLlm: async prompt => {
        prompts.push(prompt);
        const reply = replies.shift() ?? "[]";
        if (reply.error) throw new Error(reply.error);
        return reply;
      } }),
      ...(step.fetches ? { discordAttachmentLoader: createDiscordAttachmentLoader({ botToken: " fixture-token ", fetchImpl, maxBytes: 200 }) } : {}),
    });
    const quiet = console.error;
    console.error = () => {};
    const response = await app.request(step.path + (step.query ? "?" + step.query : ""), { method: step.method, body: step.body });
    console.error = quiet;
    assert.equal(fetches.length, 0, step.body);
    const text = mask(await response.text(), base);
    assert.ok(!text.includes("fixture-token") && !text.includes("hm=3"));
    steps.push({ ...step, prompts, requests, status: response.status, type: response.headers.get("content-type"), text });
    return steps.at(-1);
  }
  await scenarios[name](run);
  const written = Object.fromEntries(Object.entries({ ...tree("repo/spec"), ...tree("repo/own"), ...tree("repo/.anatomia"), "home/projects.json": readFileSync("home/projects.json", "utf8") })
    .map(([path, text]) => [path, mask(text, base)]));
  return { inputs, steps, written };
}

const previous = process.cwd();
const output = {};
let requests = 0;
for (const name of Object.keys(scenarios)) {
  const base = mkdtempSync(join(tmpdir(), "anatomia-flow-"));
  try {
    process.chdir(base);
    output[name] = await record(name, base);
    requests += output[name].steps.filter(step => step.method).length;
  } finally {
    process.chdir(previous);
    rmSync(base, { recursive: true, force: true });
  }
}
const text = JSON.stringify(output, null, 1) + "\n";
const target = hostReference ?? join(root, "native/tests/golden/10/flow.json");
if (check) assert.equal(readFileSync(target, "utf8"), text);
else {
  mkdirSync(dirname(target), { recursive: true });
  writeFileSync(target, text, { flag: hostReference ? "wx" : "w" });
}
console.log(requests, "learning flow requests");
