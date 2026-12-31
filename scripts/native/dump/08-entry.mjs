// Run after npm run build. The knowledge, scene, domain and project entry points of Node on one
// small project: every CLI branch in golden/08/entry-cli.json, every HTTP one in entry-web.json.
import assert from "node:assert/strict";
import { spawn } from "node:child_process";
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { setTimeout as delay } from "node:timers/promises";

const root = resolve(import.meta.dirname, "../../..");
const golden = join(root, "native/tests/golden/08");
const check = process.argv.includes("--check");

const okf = (id, title, text) => `---\ntype: feature\ntitle: ${title}\nservice: shop\nx-anatomia:\n`
  + `  kind: specification\n  id: ${id}\n---\n# ${title}\n\n${text}\n`;
const files = {
  "src/pages/CartPage.tsx": "import { total } from \"../cart/total.js\";\n"
    + "export default function CartPage() {\n  const navigate = useNavigate();\n"
    + "  const amount = total([1, 2]);\n  return <button onClick={() => navigate(\"/orders\")}>{amount}</button>;\n}\n",
  "src/pages/OrdersPage.tsx": "import { load } from \"../orders/store.js\";\n"
    + "export default function OrdersPage() {\n  return <ul>{load().length}</ul>;\n}\n",
  "src/routes.tsx": "export const routes = [\n  { path: \"/cart\", element: <CartPage /> },\n"
    + "  { path: \"/orders\", element: <OrdersPage /> },\n];\n",
  "src/cart/total.ts": "export function total(prices: number[]) {\n  return prices.reduce(add, 0);\n}\n"
    + "function add(a: number, b: number) {\n  return a + b;\n}\n",
  "src/orders/store.ts": "export function load() {\n  return [record(\"é\")];\n}\n"
    + "export function record(name: string) {\n  return { name };\n}\n",
  "tools/report.ts": "export function report() {\n  return 1;\n}\n",
  "spec/cart.md": okf("spec:shop/cart", "Cart / 合計", "The cart adds every price.\n\n## Rounding\n\nRound at the end."),
  "spec/orders.md": okf("spec:shop/orders", "Orders", "An order must keep its name."),
};
const ontology = {
  "spec/domains/cart.json": JSON.stringify({
    name: "cart", description: "Prices", presetRules: [], templateRules: [], source: "manual",
    membership: [{ pathPattern: "/cart/" }], mechanics: ["money", "合計"], note: "kept",
  }),
  "spec/domains/orders.json": JSON.stringify([{
    source: "spec-draft", name: "orders", description: "Orders",
    presetRules: [{ preset: "noCycle", params: {} }], templateRules: [],
    membership: [{ pathPattern: "/orders/" }],
  }]),
};
const layers = text => ({ ".anatomia/layers.json": typeof text === "string" ? text : JSON.stringify(text) });
const manual = scenes => ({
  "spec/data/shop.scenes.json": JSON.stringify({ version: 1, project: "shop", scenes }),
});
const taxonomy = domains => ({
  "spec/data/shop.taxonomy.json": JSON.stringify({ version: 1, note: "kept", project: "shop", iterations: 2, domains }),
});
// Fingerprints hash the paths of the sources, so a registered root is relative to the case's tree.
const registered = extra => [{ id: "shop", name: "shop", rootPath: "shop", ...extra, addedAt: "2026-01-02T03:04:05.000Z" }];

// Each case owns a fresh tree. Its commands share the registry, the cache and the knowledge log.
const cliCases = [
  { name: "knowledge arguments", commands: [
    ["knowledge"], ["knowledge", "plan"], ["knowledge", "status", "--project"],
    ["knowledge", "status", "--project", "--json"], ["knowledge", "status", "extra"],
    ["knowledge", "status", "-p", ""],
  ] },
  { name: "knowledge", projects: registered(), commands: [
    ["knowledge", "status"], ["knowledge", "status", "-p", "shop", "-j"], ["knowledge", "status", "--project", "missing"],
    ["knowledge", "migration-plan"], ["scenes", "--project", "shop"], ["scenes", "--project", "missing", "--json"],
    ["project", "analyze"], ["project", "analyze", "shop", "--json"], ["knowledge", "status", "--json"],
    ["knowledge", "migration-plan", "--project", "shop", "--json"],
  ] },
  { name: "migration sources", projects: registered(), files: {
    ...ontology, ...manual([{ id: "scene:web/CartPage", label: "買い物", domains: ["cart"] }]),
    ...taxonomy([{ name: "cart", description: "Prices", modules: [{ name: "total", description: "", paths: ["src/cart"] }] }]),
  }, commands: [["knowledge", "migration-plan"], ["project", "analyze"], ["knowledge", "status"]] },
  { name: "no registry", projects: [], commands: [
    ["knowledge", "status"], ["project", "analyze"], ["domains", "list", "--project", "shop"],
  ] },
  { name: "unwritable knowledge root", projects: registered({ knowledgeWriteRoot: "lost" }), commands: [
    ["project", "analyze", "shop", "--json"], ["knowledge", "status"], ["scenes", "-p", "shop"],
  ] },
  { name: "derived scenes", commands: [["scenes"], ["scenes", "--json"], ["scenes", "--max-depth", "1", "--json"]] },
  { name: "manual scenes", files: manual([
    { label: "買い物", id: "scene:web/CartPage", domains: ["cart", "cart"], note: { b: 1, a: 2 } },
    { id: "attract", domains: [] }, { id: "attract", domains: ["orders"] },
  ]), commands: [["scenes"], ["scenes", "--json"]] },
  { name: "manual scene without domains", files: manual([{ id: "attract" }]), commands: [["scenes"]] },
  { name: "manual scene null", files: manual([null]), commands: [["scenes", "--json"]] },
  { name: "manual scenes of another version", files: { "spec/data/shop.scenes.json": '{"version":2,"scenes":[{}]}' },
    commands: [["scenes", "--json"]] },
  { name: "domains arguments", commands: [
    ["domains"], ["domains", "add"], ["domains", "program", "--project", "shop", "--repo", "."],
    ["domains", "draft"], ["domains", "reconstruct", "--force", "--dir", "elsewhere"],
    ["domains", "list"], ["domains", "list", "--json"], ["domains", "list", "--dir", "lost"],
  ] },
  { name: "domains", files: ontology, commands: [
    ["domains", "list"], ["domains", "list", "--json"], ["domains", "list", "--dir", "spec/domains"],
    ["domains", "suggest", "--no-llm"], ["domains", "suggest", "--no-llm", "--json"],
    ["domains", "suggest", "--no-llm", "--only", " Orders , Cart ,,missing"],
    ["domains", "suggest", "--no-llm", "--only", "missing"],
  ] },
  { name: "broken domain documents", files: { ...ontology, "spec/domains/broken.json": "{" }, commands: [
    ["domains", "list"], ["domains", "list", "--dir", "spec/domains"],
  ] },
  { name: "registered domains", projects: registered({ ontologyDir: "shop/rules" }), files: {
    "rules/cart.json": ontology["spec/domains/cart.json"],
  }, commands: [
    ["domains", "list", "--project", "shop"], ["domains", "program", "-p", "shop"],
    ["domains", "suggest", "-p", "shop", "--no-llm"], ["domains", "list", "-p", "missing"],
  ] },
  { name: "lost ontology", projects: registered({ ontologyDir: "lost" }), files: ontology,
    commands: [["domains", "list", "--project", "shop"]] },
  { name: "program domains", commands: [
    ["domains", "program"], ["domains", "program", "--json"], ["domains", "program", "--unclassified"],
  ] },
  { name: "declared layers", files: layers({
    mergeCouplingThreshold: 1.5,
    layers: [{ layer: "domain", glob: "src/cart/**", note: "kept" }, { glob: "src/pages/**", layer: "presentation" },
      { glob: "src/**", layer: "application" }, { glob: "tools/**", layer: "infrastructure" }],
    allow: { presentation: ["application"], application: ["domain"], domain: [], infrastructure: [] }, order: ["presentation", "application", "domain", "infrastructure"],
  }), commands: [
    ["domains", "program"], ["domains", "program", "--json"], ["domains", "program", "--unclassified", "--json"],
  ] },
  { name: "invalid layers", files: layers({ layers: {} }), commands: [["domains", "program"]] },
];

function plant(dir, tree) {
  for (const [name, text] of Object.entries(tree)) {
    const path = join(dir, name);
    mkdirSync(dirname(path), { recursive: true });
    writeFileSync(path, text);
  }
}

const iso = /\b20\d\d-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z/g;
const mask = (text, dir) => text.replaceAll(dir, "<tmp>").replaceAll(iso, "<time>")
  .replaceAll(/\banalysis-(\d+)-\d{13}\b/g, "analysis-$1-<ms>");

function seed(dir, { files: extra = {}, projects }) {
  mkdirSync(join(dir, "home"));
  plant(join(dir, "shop"), { ...files, ...extra });
  if (projects) plant(join(dir, "home"), {
    "projects.json": JSON.stringify({ version: 1, selected: projects[0]?.id ?? null, projects })
      .replaceAll("<tmp>", dir),
  });
}

const environment = dir => ({
  PATH: process.env.PATH, HOME: dir, USERPROFILE: dir, TMPDIR: dir, TEMP: dir, TMP: dir, TZ: "UTC",
  GIT_CONFIG_NOSYSTEM: "1", GIT_CEILING_DIRECTORIES: dir,
  ANATOMIA_HOME: join(dir, "home"), ANATOMIA_VESTIGIUM: "0",
});

async function command(dir, args, registry) {
  const child = spawn(process.execPath, [join(root, "bin/anatomia.mjs"), ...args], {
    cwd: registry ? dir : join(dir, "shop"), env: environment(dir), stdio: ["ignore", "pipe", "pipe"], timeout: 120_000,
  });
  const output = { stdout: [], stderr: [] };
  for (const name of ["stdout", "stderr"]) child[name].on("data", chunk => output[name].push(chunk));
  const code = await new Promise((done, failed) => {
    child.once("error", failed);
    child.once("close", (status, signal) => signal ? failed(new Error(args.join(" ") + " " + signal)) : done(status));
  });
  // Node dumps the stack of an uncaught exception. Its message is the contract.
  const text = name => mask(Buffer.concat(output[name]).toString("utf8"), dir)
    .replace(/\[anatomia-crash\] uncaughtException \w*Error: ([^]*?)\n {4}at [^]*$/, "$1\n");
  return { args, code, stdout: text("stdout"), stderr: text("stderr") };
}

async function inTree(options, run) {
  const dir = mkdtempSync(join(tmpdir(), "entry-08-"));
  try {
    seed(dir, options);
    return await run(dir);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

async function cli() {
  const rows = new Array(cliCases.length);
  const queue = cliCases.map((item, index) => [item, index]);
  await Promise.all(Array.from({ length: 4 }, async () => {
    for (let next; (next = queue.shift());) {
      const [{ commands, ...item }, index] = next;
      rows[index] = { ...item, commands: await inTree(item, async dir => {
        const outputs = [];
        for (const args of commands) outputs.push(await command(dir, args, item.projects));
        return outputs;
      }) };
    }
  }));
  return { files, cases: rows };
}

const api = "/api/projects/shop";
const organization = api + "/domain-organization";

// Requests over one server. A body is the exact text sent. `last` holds the parsed responses.
async function gates({ get, post }) {
  const review = "test:gate";
  await get(organization);
  await get("/api/projects/missing/domain-organization");
  await get("/api/projects/missing/knowledge/status");
  await get(api + "/knowledge/status");
  const bundle = await post(organization + "/proposals/spec");
  await post("/api/projects/missing/domain-organization/proposals/spec");
  for (const body of [
    "", "{", "null", "[]", "5", "\"x\"", "{}", { confirmApply: "yes" }, { confirmApply: true },
    { confirmApply: true, proposals: 3 }, { confirmApply: true, proposals: [null] }, { confirmApply: true, proposals: [{}] },
    { confirmApply: true, proposals: [], hierarchy: [], expectedHead: null },
    { confirmApply: true, proposals: bundle.proposals, hierarchy: [], expectedHead: "sha256:other", reviewRef: review },
    { confirmApply: true, proposals: bundle.proposals, expectedHead: null, reviewRef: review },
    { confirmApply: true, proposals: bundle.proposals, hierarchy: [{ childId: "a", parentId: "b" }], expectedHead: null, reviewRef: review },
    { confirmApply: true, proposals: [{ ...bundle.proposals[0], sourceClauseIds: [] }], hierarchy: [], expectedHead: null, reviewRef: review },
    { confirmApply: true, proposals: [{ ...bundle.proposals[0], name: "unassigned" }], hierarchy: [], expectedHead: null, reviewRef: review },
    { confirmApply: true, proposals: [{ ...bundle.proposals[0], responsibilities: null }], hierarchy: [], expectedHead: null, reviewRef: review },
  ]) await post(organization + "/gate-a", body);
  const approval = { confirmApply: true, proposals: bundle.proposals, hierarchy: [], expectedHead: null, reviewRef: review };
  await post(organization + "/gate-a", approval);
  await post(organization + "/gate-a", approval);
  const view = await get(organization);
  const symbol = name => view.unassignedCodeSymbols.find(item => item.qualifiedName === name);
  const [domain] = view.domains;
  for (const body of ["", "null", "{}", { anchorId: "", domainId: "x" }, { anchorId: "0000000000000000", domainId: domain.id },
    { anchorId: symbol("total").anchorId, domainId: "domain:shop/missing" }, { anchorId: 5, domainId: true }]) {
    await post(organization + "/proposals/assignment", body);
  }
  const proposal = await post(organization + "/proposals/assignment", { anchorId: symbol("total").anchorId, domainId: domain.id });
  const assign = { confirmApply: true, actions: [proposal.action], expectedHead: proposal.expectedHead,
    codeRevision: proposal.codeRevision, reviewRef: review };
  for (const body of ["{", "{}", { confirmApply: true }, { ...assign, expectedHead: null }, { ...assign, codeRevision: "sha256:old" },
    { ...assign, actions: [] }, { ...assign, actions: [null] }, { ...assign, actions: [null], expectedHead: null }, { ...assign, actions: [{}] },
    { ...assign, actions: [{ ...proposal.action, symbol: null }] },
    { ...assign, actions: [{ ...proposal.action, afterOwner: "domain:shop/missing" }] }, assign, assign]) {
    await post(organization + "/gate-b", body);
  }
  await get(organization);
  const drift = { domainId: domain.id, clauseIds: ["c"], symbolIds: ["s"], expectedSymbolIds: [] };
  for (const body of ["", "null", "{}", { inputs: {} }, { inputs: [] }, { inputs: [null] }, { inputs: [{}] }, { inputs: [drift] },
    { inputs: [{ ...drift, staleClauseIds: ["c"], hierarchyValid: false, contradictsBoundary: true,
      overlapDomainIds: ["domain:shop/other"], boundaryDriftEvidence: ["境界"] }, { ...drift, symbolIds: [] }] }]) {
    await post(organization + "/proposals/reconciliation", body);
  }
  const note = { domainId: domain.id, note: " 説明が違う ", reviewRef: "answer:1", kind: "description" };
  for (const body of ["null", { notes: [] }, { notes: "x" }, { notes: [note] },
    { notes: [{ ...note, domainId: null, kind: undefined }, { ...note, domainId: 5 }, { ...note, note: "" }, { ...note, kind: "x" },
      { ...note, domainId: "domain:shop/missing" }, { note: "a" }] }, { notes: [null] }]) {
    await post(organization + "/proposals/review-notes", body);
  }
  const head = (await get(api + "/knowledge/status")).knowledgeHead;
  const contradiction = await post(organization + "/proposals/reconciliation", { inputs: [{ ...drift, contradictsBoundary: true, boundaryDriftEvidence: ["境界"] }] });
  const semantic = { confirmApply: true, kind: "boundary", proposals: [], okfWrites: [], operations: [], expectedHead: head, reviewRef: review };
  const split = { ...semantic, kind: "split", proposals: contradiction.proposals };
  for (const body of ["", "{}", "null", { ...semantic, okfWrites: [{}] }, { ...semantic, okfWrites: [null] }, { ...semantic, operations: 1 },
    { ...semantic, okfWrites: [{ path: "../../escape.md", content: "x", expectedContentHash: null }] },
    { ...semantic, kind: "rename" }, { ...semantic, expectedHead: null }, { ...semantic, confirmApply: false }, semantic,
    { ...semantic, proposals: contradiction.proposals }, { ...split, operations: [{ op: "drop" }] },
    { ...split, expectedHead: null },
    { ...split, okfWrites: [{ path: "data/domains/other.md", content: "x", expectedContentHash: "sha256:y" }] },
    { ...split, operations: [{ op: "upsert-node", record: { id: "domain:shop/other", kind: "domain",
      revision: { sourceRevision: contradiction.sourceRevision, contentFingerprint: "sha256:x" }, data: { name: "Other" } } }] }, split]) {
    await post(organization + "/gate-c", body);
  }
  await get(organization);
}

async function migration({ get, post }) {
  const url = api + "/knowledge/migration";
  const plan = await post(url + "/plan");
  await post("/api/projects/missing/knowledge/migration/plan");
  await post("/api/projects/missing/knowledge/migration/apply", "{");
  const apply = { confirmApply: true, expectedSourceFingerprint: plan.sourceFingerprint, expectedHead: plan.expectedHead };
  for (const body of ["", "null", "5", "[]", "{}", { ...apply, plan }, { ...apply, expectedHead: 5 }, { ...apply, expectedHead: undefined },
    { ...apply, expectedSourceFingerprint: 1 }, { ...apply, confirmApply: "true" }, { ...apply, expectedHead: "sha256:other" },
    { ...apply, expectedSourceFingerprint: "sha256:other" }, apply, apply]) await post(url + "/apply", body);
  await post(url + "/plan");
  await get(api + "/scenes");
  await get(api + "/adjust/model");
}

async function scenes({ get, post }) {
  await get("/scene-knowledge/shop");
  await get("/domain-organization/%3Ca%20%26%20%22b'%3E");
  await get("/scene-knowledge/%3C%2Fscript%3E%E5%9B%B3");
  await get(api + "/scenes");
  await get("/api/projects/missing/scenes");
  await get(api + "/adjust/model");
  await get("/api/projects/missing/adjust/model");
  for (const body of ["", "{", "null", "5", "\"x\"", "[]", "{}", { expectedHead: null }, { confirmSync: "true", expectedHead: null },
    { confirmSync: true }, { confirmSync: true, expectedHead: "sha256:other" }, { confirmSync: true, expectedHead: null }]) {
    await post(api + "/scenes/sync", body);
  }
  await post("/api/projects/missing/scenes/sync", { confirmSync: true, expectedHead: null });
  const { knowledgeHead } = (await get(api + "/scenes")).manifest;
  await post(api + "/scenes/sync", { confirmSync: true, expectedHead: null });
  await post(api + "/scenes/sync", { confirmSync: true, expectedHead: knowledgeHead });
  await get(api + "/adjust/model");
  await get(api + "/knowledge/status");
  for (const name of ["domain", "module", "scene", "domain-organization", "retune"]) await post(api + "/adjust/" + name, "{");
}

async function projects({ get, post, put, remove, settle, dir }) {
  await get("/api/projects");
  await get("/api/analyze-jobs");
  await post("/api/projects/missing/analyze");
  await post(api + "/analyze", "{");
  await settle("/api/analyze-jobs");
  for (const body of ["", "null", "{}", "5", { name: "Copy" }, { name: "", rootPath: "x" }, { name: 5, rootPath: "x" },
    { name: "Copy", rootPath: join(dir, "shop"), knowledgeWriteRoot: join(dir, "lost") },
    { name: "Copy", rootPath: join(dir, "shop") }, { name: "Copy", rootPath: join(dir, "shop"), knowledgeWriteRoot: "" }]) {
    await post("/api/projects", body);
  }
  await get("/api/projects");
  await get(api + "/spec-config");
  await get("/api/projects/missing/spec-config");
  const specDir = join(dir, "shop/spec");
  for (const body of ["", "5", "{}", { specDirs: "x" }, { specDirs: [""] }, { specDirs: [5] }, { specDirs: ["lost"] },
    { knowledgeWriteRoot: " " }, { knowledgeWriteRoot: 5 }, { knowledgeWriteRoot: join(dir, "lost") }, { specDirs: [specDir] },
    { knowledgeWriteRoot: specDir }, { specDirs: null, knowledgeWriteRoot: null }, "null"]) {
    await put(api + "/spec-config", body);
  }
  await put("/api/projects/missing/spec-config", { specDirs: null });
  await remove("/api/projects/copy");
  await remove("/api/projects/copy");
  await get("/api/projects");
}

const webCases = [
  { name: "gates", projects: registered(), run: gates },
  { name: "migration", projects: registered(), run: migration, files: {
    ...ontology, ...manual([{ id: "scene:web/CartPage", label: "買い物", domains: ["cart"] }]),
    ...taxonomy([{ name: "cart", description: "Prices", modules: [] }]),
  } },
  { name: "migration without conflicts", projects: registered(), run: migration },
  { name: "migration of scenes", projects: registered(), run: migration, files:
    manual([{ id: "scene:web/CartPage", label: "買い物", domains: [] }]) },
  { name: "scenes", projects: registered(), run: scenes },
  { name: "reserved taxonomy", projects: registered(), files: taxonomy([{ name: "unassigned", modules: [] }]),
    run: ({ get }) => get(api + "/adjust/model") },
  { name: "broken scene manifest", projects: registered(), files: { "data/generated/anatomia/scene-manifest.json": "{" },
    run: async ({ get }) => { await get(api + "/scenes"); await get(api + "/adjust/model"); await get(api + "/knowledge/status"); } },
  { name: "projects", projects: registered(), run: projects },
  { name: "single", files: manual([{ id: "attract", domains: [], note: 1 }]), run: async ({ get, post, put, remove }) => {
    await get("/api/projects");
    for (const path of ["/api/analyze-jobs", organization, api + "/knowledge/status", api + "/adjust/model",
      api + "/scenes", "/api/projects/other/scenes", api + "/spec-config"]) await get(path);
    for (const path of ["/api/projects", api + "/analyze", organization + "/gate-a", organization + "/proposals/spec",
      api + "/knowledge/migration/apply", api + "/scenes/sync", api + "/adjust/scene"]) await post(path, "{");
    await put(api + "/spec-config", "{");
    await remove(api);
  } },
];

async function web() {
  const { createApp } = await import("../../../dist/adapters/web/server.js");
  const { ProjectManager } = await import("../../../dist/project/manager.js");
  const { analyze } = await import("../../../dist/core.js");
  const start = process.cwd();
  const quiet = { warn: console.warn, log: console.log, error: console.error };
  for (const name of Object.keys(quiet)) console[name] = () => {};
  try {
    const cases = [];
    for (const { run, ...item } of webCases) cases.push({ ...item, calls: await inTree(item, async dir => {
      process.chdir(dir);
      const source = item.projects
        ? await ProjectManager.load({ homeDir: join(dir, "home") })
        : await analyze("shop", { quiet: true });
      const app = createApp(source);
      const calls = [];
      const send = async (method, path, body, recorded = true) => {
        const text = body === undefined || typeof body === "string" ? body : JSON.stringify(body);
        const response = await app.request(path, { method, body: text });
        const answer = await response.text();
        if (recorded) calls.push({
          method, path, ...(text === undefined ? {} : { body: text.replaceAll(dir, "<tmp>") }),
          status: response.status, contentType: response.headers.get("content-type"), text: mask(answer, dir),
        });
        try { return JSON.parse(answer); } catch { return null; }
      };
      const settle = async path => {
        for (let i = 0; i < 1200; ++i) {
          if (!(await send("GET", path, undefined, false)).active) {
            await send("GET", path);
            calls.at(-1).settle = true;
            return;
          }
          await delay(25);
        }
        throw new Error("the queue did not finish");
      };
      try { await run({
        dir, settle, get: path => send("GET", path), post: (path, body) => send("POST", path, body),
        put: (path, body) => send("PUT", path, body), remove: path => send("DELETE", path),
      }); } finally { process.chdir(start); }
      return calls;
    }) });
    return { files, cases };
  } finally {
    Object.assign(console, quiet);
  }
}

for (const key of Object.keys(process.env)) if (/^(ANATOMIA|ANTHROPIC|OPENAI)_/.test(key)) delete process.env[key];
process.env.ANATOMIA_VESTIGIUM = "0";
process.env.GIT_CEILING_DIRECTORIES = tmpdir();
const [commands, requests] = await Promise.all([cli(), web()]);
for (const [name, data] of [["entry-cli.json", commands], ["entry-web.json", requests]]) {
  const text = JSON.stringify(data, null, 1) + "\n";
  assert.ok(!text.includes(tmpdir() + "/entry-08-"), name + " keeps a temporary path");
  const path = join(golden, name);
  if (check) assert.equal(text, readFileSync(path, "utf8"), name);
  else {
    mkdirSync(golden, { recursive: true });
    writeFileSync(path, text);
  }
  console.log(check ? "checked" : "generated", name, Buffer.byteLength(text));
}
process.exit(0);
