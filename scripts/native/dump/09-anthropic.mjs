// @spec ドメインカード（LLM 蒸留）
// Run after npm ci and npm run build. The installed @anthropic-ai/sdk talks to a local server
// which answers with prepared replies. No real API is called.
import assert from "node:assert/strict";
import { once } from "node:events";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { createServer } from "node:http";
import { dirname, resolve } from "node:path";
import { createAnthropicLlm } from "../../../dist/providers/anthropic-llm.js";

assert.equal(process.versions.node.split(".")[0], "22");
const args = process.argv.slice(2);
assert.ok(!args.length || (args.length === 1 && args[0] === "--check"));
const output = resolve(import.meta.dirname, "../../../native/tests/golden/09/anthropic.json");
for (const key of Object.keys(process.env)) if (/^(ANATOMIA|ANTHROPIC|LUDIARS)_/.test(key)) delete process.env[key];

const watched = ["authorization", "x-api-key", "anthropic-version", "x-extra", "content-type"];
const reply = (status, body = "", headers = {}) => ({ status, body: typeof body === "string" ? body : JSON.stringify(body), headers });
const text = value => ({ content: [{ type: "text", text: value }] });
const soon = { "retry-after-ms": "1" };
const good = reply(200, { ...text("ok"), usage: { input_tokens: 1, output_tokens: 2 } });
const busy = reply(529, { type: "error" }, soon);

const cases = [
  { name: "blocks", env: { ANTHROPIC_AUTH_TOKEN: " token ", ANTHROPIC_CUSTOM_HEADERS: "X-Extra: a:b \nnone\nx-extra: last" }, replies: [reply(200, {
    content: [{ type: "text", text: "{\"a\":" }, { type: "thinking", thinking: "no" }, { type: "text" }, { type: "text", text: "1}" }, { type: "text", text: 5 }],
    usage: { input_tokens: 123, output_tokens: 4, cache_read_input_tokens: 5, cache_creation_input_tokens: null },
  })] },
  { name: "replaced header", env: { ANTHROPIC_CUSTOM_HEADERS: "x-api-key: other\nanthropic-version: 1999-01-01" }, replies: [good] },
  { name: "nameless header", env: { ANTHROPIC_CUSTOM_HEADERS: "X-Extra: a\n: empty" }, replies: [good] },
  { name: "spaced header", env: { ANTHROPIC_CUSTOM_HEADERS: "X Extra: a" }, replies: [good] },
  { name: "blank settings", env: { ANTHROPIC_AUTH_TOKEN: "  ", ANTHROPIC_CUSTOM_HEADERS: "" }, replies: [good] },
  { name: "prompt", prompt: "\u0000\"\\ 絵\ud83d\ude00\u2028</script>\n", replies: [good] },
  { name: "tokens", maxTokens: 20000, replies: [good] },
  { name: "tokens too many", maxTokens: 30000, replies: [good] },
  { name: "tokens at the limit", maxTokens: 21333.5, replies: [good] },
  { name: "recovers", replies: [busy, reply(409, "", soon), good] },
  { name: "gives up", replies: [busy, busy, busy, good] },
  ...[408, 429, 500, 503].map(status => ({ name: "retry " + status, replies: [reply(status, "x", soon), good] })),
  { name: "seconds", replies: [reply(429, "x", { "retry-after": "0.001" }), good] },
  { name: "past date", replies: [reply(429, "x", { "retry-after": "Thu, 01 Jan 2026 00:00:00 GMT" }), good] },
  { name: "unreadable date", replies: [reply(429, "x", { "retry-after": "soon" }), good] },
  { name: "zero then seconds", replies: [reply(429, "x", { "retry-after-ms": "0", "retry-after": "0" }), good] },
  { name: "told to retry", replies: [reply(400, "x", { ...soon, "x-should-retry": "true" }), good] },
  { name: "told to stop", replies: [reply(500, "null", { "x-should-retry": "false" }), good] },
  ...[
    { error: { message: "bad" } }, { message: "gone" }, { message: "" }, { message: 5 }, { message: { a: 1 } }, { message: null },
    "plain", "", "null", "0", "false", "[]", "\"quoted\"", "{broken", "  {\"message\":\"spaced\"}  ", { type: "error", error: { type: "invalid_request_error", message: "max_tokens: 必須" }, request_id: "r" },
  ].map((body, i) => ({ name: "client error " + i, replies: [reply([400, 401, 403, 404, 422][i % 5], body), good] })),
  { name: "no content", replies: [reply(200, {})] },
  { name: "null content", replies: [reply(200, { content: null })] },
  { name: "text content", replies: [reply(200, { content: "x" })] },
  { name: "number content", replies: [reply(200, { content: 5 })] },
  { name: "empty content", replies: [reply(200, { content: [], usage: null })] },
  { name: "null block", replies: [reply(200, { content: [null] })] },
  { name: "plain type", replies: [reply(200, JSON.stringify(text("x")), { "content-type": "text/plain" })] },
  { name: "vendor type", replies: [reply(200, JSON.stringify(text("x")), { "content-type": "application/vnd.api+json; charset=utf-8" })] },
  { name: "null message", replies: [reply(200, "null")] },
  { name: "text message", replies: [reply(200, "\"x\"")] },
  { name: "list message", replies: [reply(200, "[1]")] },
  { name: "no body", replies: [reply(204)] },
  { name: "empty body", replies: [reply(200)] },
  ...["<html>", "{\"content\":", "\ufeff{\"content\":[]}", "[1,]", "{\"a\":\"\u0001\"}", "絵 {"].map((body, i) => ({ name: "broken body " + i, replies: [reply(200, body)] })),
  { name: "odd usage", replies: [reply(200, { ...text("x"), usage: { input_tokens: 0.5, output_tokens: 1e21 } })] },
];

async function record({ name, env = {}, prompt = "Domain: 会計", maxTokens, replies }) {
  const requests = [];
  const server = createServer((request, response) => {
    const chunks = [];
    request.on("data", chunk => chunks.push(chunk));
    request.on("end", () => {
      const headers = Object.fromEntries(watched.flatMap(key => key in request.headers ? [[key, request.headers[key]]] : []));
      requests.push({ method: request.method, path: request.url, headers, body: Buffer.concat(chunks).toString() });
      const next = replies[requests.length - 1] ?? reply(500, "unexpected", { "x-should-retry": "false" });
      response.writeHead(next.status, {
        "content-type": "application/json", ...(next.status === 204 ? {} : { "content-length": Buffer.byteLength(next.body) }), ...next.headers,
      });
      response.end(next.body);
    });
  });
  server.listen(0, "127.0.0.1");
  await once(server, "listening");
  Object.assign(process.env, env, { ANTHROPIC_BASE_URL: ` http://127.0.0.1:${server.address().port}/ ` });
  const usage = [];
  let result;
  try {
    const llm = createAnthropicLlm({ apiKey: "key", model: "claude-pinned", ...(maxTokens === undefined ? {} : { maxTokens }), onUsage: value => usage.push(value) });
    result = { value: await llm(prompt) };
  } catch (error) {
    result = { error: error.message };
  }
  for (const key of [...Object.keys(env), "ANTHROPIC_BASE_URL"]) delete process.env[key];
  server.closeAllConnections();
  server.close();
  return { name, env, prompt, ...(maxTokens === undefined ? {} : { maxTokens }), replies, result, usage, requests };
}

const recorded = [];
for (const item of cases) recorded.push(await record(item));
const bytes = JSON.stringify(recorded) + "\n";
if (args.length) {
  assert.equal(readFileSync(output, "utf8"), bytes);
} else {
  mkdirSync(dirname(output), { recursive: true });
  writeFileSync(output, bytes);
}
console.log("anthropic", recorded.length, "exchanges", bytes.length, "bytes");
