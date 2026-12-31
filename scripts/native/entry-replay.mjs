// Preloaded ONLY in fixture subprocesses. These are provider inputs, never
// expected application outputs. Unknown requests are fatal even when a
// consumer catches an SDK error. No HTTP requests are forwarded.
import { appendFileSync, writeFileSync } from "node:fs";
import { join } from "node:path";

// parity.mjs imports the recordings to serve them over HTTP. It must not replace its own fetch.
const preloaded = process.env.ANTHROPIC_BASE_URL === "https://replay.invalid" &&
  process.env.ANTHROPIC_API_KEY === "fixture-only";
if (!preloaded && !process.env.ANATOMIA_PARITY) throw new Error("isolated replay environment required");
const trace = preloaded ? join(process.env.TMPDIR, "replay.jsonl") : "";
if (preloaded) writeFileSync(trace, "", { flag: "wx" });
const log = row => appendFileSync(trace, JSON.stringify(row) + "\n");

// Fixed synthetic recordings, following src/domains/retune/steps.test.ts.
export const recordings = [
  ["taxonomy", "designing the DOMAIN taxonomy", { domains: [
    { name: "checkout", description: "商品会計", moduleHints: [{ name: "pricing", description: "金額計算" }] },
  ] }],
  ["assignment", "Assign each source directory", { assignments: [
    { dir: "src", domain: "checkout", module: "pricing", confidence: 0.95 },
  ] }],
  ["unassigned", "were NOT confidently assigned", { groups: [] }],
  ["split", "Split it into", { subdomains: [] }],
  ["merge", "These modules are very small", { merges: [] }],
  ["draft", "Return a JSON array. Each element:", [
    { name: "checkout", description: "商品会計", pathPatterns: ["(^|/)src/"], namePatterns: ["^checkout$"],
      specRefs: ["会計"], mechanics: [], rationale: "レシートの合計を計算する" },
  ]],
  ["search", "You convert a code-search query", { keywords: ["checkout"], kinds: [], intent: "会計" }],
  ["rank", "Rank these code-index candidates", [{ ref: "f700f5d85a3c74a0", reason: "会計" }]],
  ["card", "Return a JSON object with fields: summary", {
    summary: "会計処理", rules: ["割引を適用"], specRefs: ["会計"], complexity: "low",
  }],
];

if (preloaded) globalThis.fetch = async (input, init) => {
  const request = new Request(input, init);
  const url = new URL(request.url);
  if (url.origin === "https://replay.invalid" && url.pathname === "/v1/messages" && request.method === "POST") {
    const prompt = (await request.json()).messages[0].content;
    const item = recordings.find(([, marker]) => prompt.includes(marker));
    if (item) {
      log({ response: item[0] });
      return Response.json({
        content: [{ type: "text", text: JSON.stringify(item[2]) }],
        usage: { input_tokens: 32, output_tokens: 16 },
      });
    }
    log({ error: "unrecorded prompt", prefix: prompt.slice(0, 120) });
  } else {
    log({ error: "unexpected request", path: url.pathname });
  }
  return Response.json({ error: { message: "no recording" } }, { status: 400 });
};
