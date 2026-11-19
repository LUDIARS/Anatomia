/**
 * Anthropic LLM adapter test (A-2). The SDK is mocked — no network — to verify
 * the adapter joins text content blocks and drops non-text blocks (thinking),
 * and that onUsage receives the normalized token usage (A-3 measurement).
 */

import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { afterEach, beforeEach, describe, it, expect, vi } from "vitest";

const { createMessage } = vi.hoisted(() => ({ createMessage: vi.fn() }));
vi.mock("@anthropic-ai/sdk", () => ({
  default: class {
    messages = { create: createMessage };
  },
}));

import { createAnthropicLlm } from "../anthropic-llm.js";
import { resolveProviders } from "../index.js";
import type { LlmUsage } from "../../cache/transcript.js";

describe("createAnthropicLlm", () => {
  const mappedModel = "claude-test-mapped";
  const pinnedModel = "claude-test-pinned";
  let tempDir: string;

  beforeEach(() => {
    tempDir = mkdtempSync(join(tmpdir(), "an-model-"));
    const roleMap = join(tempDir, "roles.json");
    writeFileSync(roleMap, JSON.stringify({
      schemaVersion: 1,
      roles: { claude: { opus: mappedModel } },
    }));
    vi.stubEnv("LUDIARS_MODEL_ROLES_FILE", roleMap);
    vi.stubEnv("LUDIARS_ONESHOT_MODEL_OPUS", undefined);
    createMessage.mockReset().mockResolvedValue({
        content: [
          { type: "text", text: '{"summary":"' },
          { type: "thinking", thinking: "internal — must be ignored" },
          { type: "text", text: 'S","rules":[],"specRefs":[],"complexity":"low"}' },
        ],
        usage: {
          input_tokens: 123,
          output_tokens: 45,
          cache_read_input_tokens: 100,
          cache_creation_input_tokens: null,
        },
    });
  });

  afterEach(() => {
    vi.unstubAllEnvs();
    rmSync(tempDir, { recursive: true, force: true });
  });

  it("concatenates text blocks and ignores non-text blocks", async () => {
    const llm = createAnthropicLlm({ apiKey: "sk-test" });
    const out = await llm("Domain: combat");
    expect(out).toBe('{"summary":"S","rules":[],"specRefs":[],"complexity":"low"}');
    expect(JSON.parse(out)).toMatchObject({ summary: "S", complexity: "low" });
    expect(createMessage).toHaveBeenCalledWith(expect.objectContaining({ model: mappedModel }));
  });

  it("reports normalized token usage via onUsage (null -> 0)", async () => {
    const seen: LlmUsage[] = [];
    const llm = createAnthropicLlm({
      apiKey: "sk-test",
      model: pinnedModel,
      onUsage: (u) => seen.push(u),
    });
    await llm("Domain: combat");
    expect(createMessage).toHaveBeenCalledWith(expect.objectContaining({ model: pinnedModel }));
    expect(seen).toHaveLength(1);
    expect(seen[0]).toEqual({
      inputTokens: 123,
      outputTokens: 45,
      cacheReadTokens: 100,
      cacheCreationTokens: 0, // null normalized to 0
    });
  });

  it("reports the same mapped ID in the provider metadata and SDK request", async () => {
    const providers = resolveProviders({ anthropicApiKey: "sk-test", llmModel: "opus" });
    await providers.llm("Domain: combat");
    expect(providers.llmModelId).toBe(mappedModel);
    expect(createMessage).toHaveBeenCalledWith(expect.objectContaining({ model: providers.llmModelId }));
  });

  it("rejects a CLI alias when the SDK has no mapped ID", () => {
    vi.stubEnv("LUDIARS_MODEL_ROLES_FILE", join(tempDir, "missing.json"));
    expect(() => createAnthropicLlm({ apiKey: "sk-test" })).toThrow(/requires a model ID/);
    expect(createMessage).not.toHaveBeenCalled();
  });
});
