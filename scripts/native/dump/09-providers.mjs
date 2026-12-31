// @spec 実 LLM / embedder（任意）
// Run after npm run build. Expected values come from the Node modules of src/providers/. All
// servers are local and the claude executable is a script written here. No real API is called.
import assert from "node:assert/strict";
import { once } from "node:events";
import { chmodSync, mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { tmpdir } from "node:os";
import { dirname, join, resolve } from "node:path";
import { createHashEmbedder } from "../../../dist/providers/hash-embedder.js";
import { createOpenAiEmbedder } from "../../../dist/providers/openai-embedder.js";
import { createClaudeCliLlm } from "../../../dist/providers/claude-cli-llm.js";
import { reportConcordiaCostOneShot } from "../../../dist/providers/concordia-cost.js";
import { envConfig, resolveProviders } from "../../../dist/providers/index.js";

assert.equal(process.versions.node.split(".")[0], "22");
const args = process.argv.slice(2);
assert.ok(!args.length || (args.length === 1 && args[0] === "--check"));
const output = resolve(import.meta.dirname, "../../../native/tests/golden/09/providers.json");

// The model roles must not depend on the machine that records the data.
const prefixes = ["ANATOMIA_", "ANTHROPIC_", "CONCORDIA_", "LUDIARS_"];
for (const key of Object.keys(process.env)) if (prefixes.some(prefix => key.startsWith(prefix))) delete process.env[key];
const scratch = mkdtempSync(join(tmpdir(), "anatomia-09-"));
process.env.LUDIARS_MODEL_ROLES_FILE = join(scratch, "missing.json");
process.env.VESTIGIUM_LOGS_DIR = join(scratch, "logs");

async function outcome(run) {
  try { return { value: await run() }; }
  catch (error) { return { error: error.message.replaceAll(scratch, "<root>") }; }
}

async function withEnv(env, run) {
  Object.assign(process.env, env);
  try { return await run(); }
  finally { for (const key of Object.keys(env)) delete process.env[key]; }
}

// Answer each request with the next reply and keep what the client sent.
async function served(replies, run) {
  const requests = [];
  const server = createServer((request, response) => {
    const chunks = [];
    request.on("data", chunk => chunks.push(chunk));
    request.on("end", () => {
      const { authorization, "content-type": type } = request.headers;
      requests.push({ method: request.method, path: request.url, ...(authorization ? { authorization } : {}), type, body: Buffer.concat(chunks).toString() });
      const reply = replies[requests.length - 1] ?? { status: 500, body: "unexpected request" };
      response.writeHead(reply.status, reply.headers ?? { "content-type": "application/json" });
      response.end(reply.body);
    });
  });
  server.listen(0, "127.0.0.1");
  await once(server, "listening");
  const result = await run(`http://127.0.0.1:${server.address().port}`);
  server.closeAllConnections();
  server.close();
  return { result, requests };
}

const hash = [];
const texts = ["", "apply damage to target", "Apply DAMAGE, to-target! target", "calculateTotal(items: Item[]): number",
  "切り絵 kirie_demo 2", "İstanbul K", "a".repeat(300), "漢字だけ"];
for (const dim of [undefined, 256, 64, 1, 7, 0, -3, 2.5]) {
  const expected = await outcome(async () => (await createHashEmbedder(dim)(texts)).map(vector => ({
    size: vector.length, counts: [...vector.entries()].filter(([, count]) => count),
  })));
  hash.push({ ...(dim === undefined ? {} : { dim }), expected, none: await createHashEmbedder(dim)([]) });
}

const describe = providers => ({ llm: providers.llmModelId, embed: providers.embedModelId, text: providers.describe() });
const configs = [];
for (const config of [
  {}, { llmBackend: "stub" }, { llmBackend: "stub", embedDim: 64 }, { llmBackend: "stub", embedDim: 2.5 }, { llmBackend: "stub", embedDim: 0 },
  { llmBackend: "anthropic" }, { llmBackend: "anthropic", anthropicApiKey: "" }, { anthropicApiKey: "key", llmModel: "claude-pinned" },
  { anthropicApiKey: "key" }, { anthropicApiKey: "key", llmModel: "fable" }, { anthropicApiKey: "", llmModel: "claude-pinned" },
  { llmBackend: "claude-cli", anthropicApiKey: "key", llmModel: "haiku" }, { llmModel: "sol" }, { llmModel: "not a model" }, { llmModel: "" },
  { llmModel: "gpt-x" }, { llmModel: "opus[1m]" },
  { llmBackend: "stub", embedBaseUrl: "http://localhost:11434/v1", embedModel: "nomic" }, { llmBackend: "stub", embedBaseUrl: "http://localhost:11434/v1" },
  { llmBackend: "stub", embedBaseUrl: "" },
]) configs.push({ config, expected: await outcome(() => describe(resolveProviders(config))) });

const environments = [];
for (const env of [
  {}, { ANATOMIA_LLM_BACKEND: "" }, { ANATOMIA_LLM_BACKEND: "openai" }, { ANATOMIA_LLM_BACKEND: "stub", ANATOMIA_EMBED_DIM: "128" },
  { ANATOMIA_LLM_BACKEND: "stub", ANATOMIA_EMBED_DIM: " 0x10 " }, { ANATOMIA_LLM_BACKEND: "stub", ANATOMIA_EMBED_DIM: "many" },
  { ANATOMIA_LLM_BACKEND: "stub", ANATOMIA_EMBED_DIM: "Infinity" }, { ANATOMIA_LLM_BACKEND: "stub", ANATOMIA_EMBED_DIM: "" },
  { ANTHROPIC_API_KEY: "key", ANATOMIA_LLM_MODEL: "claude-pinned", ANATOMIA_CLAUDE_BIN: "/bin/claude" },
  { ANATOMIA_LLM_BACKEND: "stub", ANATOMIA_EMBED_BASE_URL: "http://localhost:1/v1/", ANATOMIA_EMBED_API_KEY: "secret", ANATOMIA_EMBED_MODEL: "m" },
]) {
  environments.push({ env, expected: await withEnv(env, async () => ({ config: await outcome(envConfig), resolved: await outcome(() => describe(resolveProviders())) })) });
}

const stub = [];
for (const prompt of ["", "Domain: combat\nImplementing functions (1):", "x\r\nDomain:   会計  \r\ny", "Domain:", " Domain: indented", "Domain:a\nDomain:b"]) {
  stub.push({ prompt, expected: await resolveProviders({ llmBackend: "stub" }).llm(prompt) });
}

const vectors = data => ({ status: 200, body: JSON.stringify({ data }) });
const embeddings = [];
for (const { path = "/v1", key, input = ["a", "b"], replies } of [
  { replies: [vectors([{ embedding: [2, 0.1], index: 1 }, { embedding: [1, -1e-7], index: 0 }])] },
  { path: "/v1///", key: "secret", replies: [vectors([{ embedding: [1] }, { embedding: [2] }])] },
  { key: "", input: ["漢字\n\"quote\"\u2028"], replies: [vectors([{ embedding: [1], index: 0 }])] },
  { input: [], replies: [] },
  { replies: [{ status: 401, body: "{\"error\":\"no key\"}" }] },
  ...["<html>", "", "[1,", "null", "\ufeff{\"data\":[{\"embedding\":[1]},{\"embedding\":[2]}]}"].map(body => ({ replies: [{ status: 200, body }] })),
  { replies: [{ status: 429, body: "混雑".repeat(150) }] },
  { replies: [{ status: 503, body: "" }] },
  { replies: [{ status: 307, headers: { location: "/moved" }, body: "" }, vectors([{ embedding: [3] }, { embedding: [4] }])] },
]) {
  const { result, requests } = await served(replies, base =>
    outcome(() => createOpenAiEmbedder({ baseUrl: base + path, model: "model", apiKey: key })(input)));
  embeddings.push({ path, ...(key === undefined ? {} : { key }), input, replies, requests, expected: result });
}

// Stand in for the claude CLI: keep the arguments and stdin, then print the prepared answer.
const cli = [];
const event = rest => JSON.stringify([{ type: "system" }, "noise", null, { type: "result", ...rest }, { type: "other" }]);
const usage = { input_tokens: 10, output_tokens: 4, cache_read_input_tokens: 3, cache_creation_input_tokens: null };
const accepted = { status: 200, body: "{}" };
for (const { stdout = "", stderr = "", code = 0, sleep = 0, config = {}, prompt = "Domain: 会計\n", env = {}, reply = accepted, missing = false } of [
  { stdout: event({ result: "回答 ```json```", usage }) },
  { stdout: event({ result: "", subtype: "success", is_error: false, usage: { input_tokens: "7" } }) },
  { stdout: JSON.stringify({ result: "bare" }), config: { model: "claude-pinned", systemPrompt: "別の指示", binArgs: ["--first"] } },
  { stdout: event({ result: "x", is_error: true }) }, { stdout: event({ result: "x", subtype: "error_max_turns" }) },
  { stdout: event({ result: "x", subtype: "" }), reply: { status: 500, body: "" } },
  { stdout: event({ result: 5 }) }, { stdout: "[]" }, { stdout: "{}" }, { stdout: "null" }, { stdout: "漢字".repeat(150) }, { stdout: "" },
  { stdout: "out", stderr: "  bad flag\n", code: 3 }, { stdout: " only out \n", code: 1 }, { code: 2 },
  { sleep: 5, config: { timeoutMs: 80 } }, { missing: true },
]) {
  const box = mkdtempSync(join(scratch, "cli-"));
  const bin = join(box, "claude");
  if (!missing) {
    writeFileSync(join(box, "stdout"), stdout);
    writeFileSync(join(box, "stderr"), stderr);
    writeFileSync(bin, `#!/bin/sh
here=$(dirname "$0")
cat > "$here/stdin"
for arg in "$@"; do printf '%s\\n' "$arg"; done > "$here/argv"
printf '%s' "$ANTHROPIC_API_KEY$CLAUDECODE$ANTHROPIC_BASE_URL" > "$here/leaked"
[ ${sleep} = 0 ] || exec sleep ${sleep}
cat "$here/stdout"
cat "$here/stderr" >&2
exit ${code}
`);
    chmodSync(bin, 0o755);
  }
  const reported = [];
  const queue = join(box, "queue/cost.jsonl");
  const { result, requests } = await served([reply], async base => withEnv({
    ...env, ANTHROPIC_API_KEY: "secret", CLAUDECODE: "1", CONCORDIA_URL: ` ${base}/ `, CONCORDIA_COST_ONESHOT_QUEUE: queue,
  }, async () => {
    const answer = await outcome(() => createClaudeCliLlm({ ...config, bin, onUsage: value => reported.push(value) })(prompt));
    // The report is sent behind the answer.
    if ("value" in answer) await new Promise(done => setTimeout(done, 200));
    return answer;
  }));
  const scrub = text => {
    const payload = JSON.parse(text);
    assert.ok(payload.duration_ms >= 0);
    return { ...payload, command: payload.command.replaceAll(box, "<box>"), cwd: "<cwd>", duration_ms: 0 };
  };
  const read = name => { try { return readFileSync(join(box, name), "utf8"); } catch { return null; } };
  const queued = read("queue/cost.jsonl");
  if (result.error) result.error = result.error.replaceAll(box.replace(scratch, "<root>"), "<box>");
  cli.push({
    stdout, stderr, code, sleep, missing, config, prompt, reply, expected: result, usage: reported,
    ...(missing || sleep ? {} : { argv: read("argv"), stdin: read("stdin"), leaked: read("leaked") }),
    costs: requests.map(({ body, ...rest }) => ({ ...rest, body: scrub(body) })), queued: queued && scrub(queued),
  });
}

const costs = [];
for (const payload of [
  { service: "s", provider: "p", command: "c", prompt: "x", status: "unknown" },
  { service: "s", provider: "p", command: "c", model: null, cwd: null, prompt: "日本語", status: "error", exit_code: null, duration_ms: null,
    input_tokens: 0, output_tokens: 1.5, total_tokens: 2, cost_usd: 1e-7, metadata: { b: 1, a: [null] } },
]) {
  const { requests } = await served([accepted], base => withEnv({ CONCORDIA_URL: base }, () => reportConcordiaCostOneShot(payload)));
  costs.push({ payload, requests });
}

const bytes = JSON.stringify({ hash: { texts, cases: hash }, configs, environments, stub, embeddings, cli, costs }) + "\n";
rmSync(scratch, { recursive: true, force: true });
if (args.length) {
  assert.equal(readFileSync(output, "utf8"), bytes);
} else {
  mkdirSync(dirname(output), { recursive: true });
  writeFileSync(output, bytes);
}
console.log("providers", configs.length, "configs", embeddings.length, "embedding calls", cli.length, "CLI runs");
