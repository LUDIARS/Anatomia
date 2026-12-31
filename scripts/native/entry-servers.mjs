import assert from "node:assert/strict";
import { once } from "node:events";
import { mkdirSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { createInterface } from "node:readline";
import { anchor, capture, diff, isolated, launch, mask, replayed, save, task } from "./entry-fixture.mjs";

// Preserve the JSON-RPC envelopes on the actual stdio transport. The registry,
// scene projection and populated locator come from the preceding HTTP run.
async function mcp(box, dest) {
  const temp = join(box.dir, "mcp");
  mkdirSync(temp);
  const child = launch({ ...box, env: { ...box.env, TMPDIR: temp } }, "bin/anatomia-mcp.mjs", []);
  const closed = once(child, "close");
  const stderr = [];
  child.stderr.on("data", chunk => stderr.push(chunk));
  const lines = createInterface({ input: child.stdout })[Symbol.asyncIterator]();
  const messages = [];
  let id = 0;
  async function send(method, params, notification = false) {
    const request = { jsonrpc: "2.0", ...notification ? {} : { id: ++id }, method, params };
    child.stdin.write(JSON.stringify(request) + "\n");
    if (notification) {
      messages.push({ request });
      return;
    }
    const line = await lines.next();
    assert.ok(!line.done, "MCP closed during " + method + ": " + Buffer.concat(stderr));
    const response = JSON.parse(line.value);
    assert.equal(response.id, request.id);
    assert.equal(response.jsonrpc, "2.0");
    assert.ok(response.result && !response.result.isError, JSON.stringify({ request, response }).slice(0, 650));
    messages.push({ request, response });
    return response.result;
  }
  try {
    await send("initialize", {
      protocolVersion: "2025-06-18", capabilities: {}, clientInfo: { name: "anatomia-fixture", version: "1.0" },
    });
    await send("notifications/initialized", {}, true);
    const { tools } = await send("tools/list", {});
    const inputs = {
      "map.domains": {}, "map.functions": { domainId: "market" }, "map.function": { anchor },
      context: { task }, verify: { diff }, where: { task }, find: { name: "checkout" },
      callers: { symbol: "checkout" }, callees: { symbol: "checkout" }, impact: { anchor },
      "domains.suggest": { noLlm: false }, scenes: {}, "knowledge.status": {},
      "knowledge.migration.plan": {}, "projects.list": {},
      "projects.add": { name: "Counter", rootPath: join(box.dir, "counter") },
      "projects.analyze": { project: "market" },
    };
    assert.equal(tools.length, 17);
    assert.deepEqual(tools.map(t => t.name).sort(), Object.keys(inputs).map(key => "anatomia." + key).sort());
    for (const { name } of tools) {
      await send("tools/call", { name, arguments: inputs[name.slice("anatomia.".length)] });
    }
  } finally {
    child.stdin.end();
    const [code, signal] = await closed;
    assert.equal(signal, null);
    assert.equal(code, 0, Buffer.concat(stderr).toString());
  }
  save(join(dest, "mcp/stdio.json"), {
    messages: JSON.parse(mask(JSON.stringify(messages), box.dir)), responses: replayed(temp),
  });
}

export async function servers(dest) {
  await isolated(async box => {
    box.cwd = box.dir; // Stable relative registry path also keeps content fingerprints comparable.
    const web = await capture(box, "scripts/native/entry-http.mjs", []);
    assert.equal(web.exitCode, 0, web.stderr);
    const rows = mask(readFileSync(join(box.dir, "web.json"), "utf8"), box.dir)
      .replaceAll(/\b(analysis|job)-(\d+)-\d{13}\b/g, "$1-$2-<TIME>");
    save(join(dest, "web/routes.json"), { calls: JSON.parse(rows), responses: replayed(box.dir) });
    await mcp(box, dest);
  }, "server");
}
