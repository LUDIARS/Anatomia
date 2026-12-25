// Node 22 reference for the shared observation and cost layers. Run after npm run build.
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, resolve } from "node:path";
import { aggregateCostFeed } from "../../../dist/cost/aggregate.js";
import { callerLabel, observeRequest, REQUEST_EVENT } from "../../../dist/obs/request-usage.js";
import { usageDays, UsageTotals } from "../../../dist/obs/request-usage-report.js";
import { isVgLogWriteFailure, vestigiumDisabledNotice } from "../../../dist/obs/vestigium.js";

if (process.versions.node.split(".")[0] !== "22") throw new Error("Use Node.js 22 for golden data");
const args = process.argv.slice(2);
if (args.length > 1 || (args.length && args[0] !== "--check")) {
  throw new Error("usage: node scripts/native/dump/01-obs.mjs [--check]");
}

const row = {
  ts: 12, service: "discutere", sessionId: "S1", model: "opus", backend: "api",
  calls: 2, inputTokens: 10, outputTokens: 4, cacheReadTokens: 100, cacheCreationTokens: 20,
  costUsd: 0.02,
};
const entries = [
  row,
  { ...row, ts: 11, calls: 99 },
  { ...row, ts: 12, calls: 3, costUsd: 0.03 },
  { ...row, backend: "cli" },
  { ...row, model: "haiku", sessionId: "S2", costUsd: 0.005 },
  { ...row, service: "anatomia", calls: 1, costUsd: 0.03 },
  { ...row, service: "anatomia", model: undefined, backend: undefined },
  { ...row, service: "共有", model: "同率", backend: "cli" },
  { ...row, service: "z", model: "tied" },
];
const event = { transport: "http", operation: "GET /api/projects/:id/review", caller: "concordia",
  status: 200, duration_ms: 10, secret: "ignored" };
const line = changes => JSON.stringify({ msg: REQUEST_EVENT, ctx: { ...event, ...changes } });
const lines = [
  line({}), line({ status: 500 }), line({ duration_ms: 0.125 }), line({ caller: "unknown" }),
  line({ transport: "cli", operation: "plan" }), line({ transport: "mcp", operation: "where" }),
  line({ status: 200.5 }), line({ duration_ms: -1 }), line({ transport: "other" }),
  line({ caller: null }), line({ operation: 1 }), line({ duration_ms: "10" }),
  '{"msg":"anatomia cli start"}', "broken", "", "null", "\ufeff{}",
];
const totals = new UsageTotals();
for (const input of lines) totals.add(input);
const callers = ["Concordia", "node/22", "", "_test", "Test_03-x", "A".repeat(48), "a".repeat(49)];
const notices = ["Cannot find module '@ludiars/vestigium'\nRequire stack:\n- <repo>",
  "EACCES: permission denied", "permission\u001b[31m denied", "a\u200fb\u{e0061}c🚀",
  " \ufeff\t", ...["\r", "\n", "\u2028", "\u2029"].map(s => "boom" + s + "next")];
const paths = [
  { code: "EPERM", path: "C:/work/logs/anatomia/2026-09-04.jsonl" },
  { code: "EBUSY", path: "C:\\work\\logs\\anatomia\\2026-09-04.jsonl" },
  { code: "EPERM", path: "C:/work/logs-old/a" }, { code: "EPERM", path: "C:/work/cache/a" },
  { code: "ENOENT", path: "C:/work/logs/a" }, { code: "EPERM" }, null, "EPERM",
];
const ranges = [["2024-02-28", "2024-03-01"], ["0000-01-01", "0000-01-01"],
  ["2026-02-30", "2026-03-01"], ["2026-10-02", "2026-10-01"], ["2026-01-01", "2026-02-01"],
  ["../secret", "../secret"]];
const completed = [];
let tick = 0;
await observeRequest("cli", "verify", async () => 2, "Concordia", code => code ? 500 : 200,
  result => completed.push(result), () => ++tick);
const golden = {
  entries, aggregate: aggregateCostFeed(entries), empty: aggregateCostFeed([]),
  lines, usage: totals.snapshot(), completed,
  callers: callers.map(input => [input, callerLabel(input)]),
  notices: notices.map(input => [input, vestigiumDisabledNotice(input)]),
  paths: paths.map(error => [error, isVgLogWriteFailure(error, "C:/work/logs")]),
  ranges: ranges.map(([from, to]) => {
    try { return [from, to, usageDays(from, to)]; }
    catch (error) { return [from, to, error.message]; }
  }),
};

const file = resolve(import.meta.dirname, "../../../native/tests/golden/01/obs.json");
const bytes = Buffer.from(JSON.stringify(golden, null, 2) + "\n");
if (args.length) {
  if (!readFileSync(file).equals(bytes)) throw new Error("changed native/tests/golden/01/obs.json");
} else {
  mkdirSync(dirname(file), { recursive: true });
  writeFileSync(file, bytes);
}
console.log("native/tests/golden/01/obs.json", bytes.length, "bytes", args.length ? "checked" : "generated");
