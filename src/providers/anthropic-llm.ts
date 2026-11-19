/**
 * Anthropic-backed LLMClient (A-2) — domain-card distillation.
 *
 * Implements the injected `LLMClient` (domains/card.ts) using the official
 * Anthropic SDK (`@anthropic-ai/sdk`). The default model role is opus.
 *
 * Card distillation is a short JSON-shaped summarization task, so we omit
 * `thinking` for speed/cost and pin the response to JSON via the system prompt. card.ts
 * already parses the JSON leniently.
 *
 * SRP: this file only adapts the SDK to the LLMClient interface. The SDK is
 * imported lazily so environments without a configured key (offline stub path)
 * never load it.
 */

import { resolveModel } from "@ludiars/one-shot";
import type { LLMClient } from "../domains/card.js";
import type { LlmUsage } from "../cache/transcript.js";
import { contract } from './contracts/runtime.js'; /* augur-inject:import:997b0878 */
import augurContract_70c8087b from './contracts/anthropic-model.contract.js'; /* augur-inject:contract-predicate:ccdba8a8 */

export interface AnthropicLlmConfig {
  apiKey: string;
  /** Claude role or explicit model ID. Default role: opus. */
  model?: string;
  /** Output cap. Default 1024 (a card is small). */
  maxTokens?: number;
  /**
   * Usage sink — called once per real API call with the token usage. Lets the
   * caller record cache-miss cost (and any Anthropic prompt-cache read/creation
   * tokens) to the measurement transcript. Optional; absent => no reporting.
   */
  onUsage?: (usage: LlmUsage) => void;
}

const DEFAULT_MAX_TOKENS = 1024;

/**
 * Distiller system prompt — shared by every LLM backend (Anthropic SDK, claude
 * CLI) so the card schema is identical regardless of how the model is reached.
 */
export const CARD_DISTILLER_SYSTEM_PROMPT =
  "You are Anatomia's domain-card distiller. You receive a domain detection " +
  "report (the domain name, its implementing functions, and any rule " +
  "violations) and must summarise the domain canonically. Respond with ONLY a " +
  'JSON object of the shape {"summary": string, "rules": string[], ' +
  '"specRefs": string[], "complexity": "low"|"medium"|"high"}. ' +
  "No prose, no markdown fences — JSON only.";

const SYSTEM_PROMPT = CARD_DISTILLER_SYSTEM_PROMPT;

/** Resolve an SDK model ID; Lapilli can also return aliases for Claude Code. */
export function resolveAnthropicModel(model = "opus"): string {
  const modelId = resolveModel(model, "claude");
  if (!modelId.startsWith("claude-")) {
    throw new Error(`Anthropic SDK requires a model ID for "${model}". Configure the Concordia role map or set ANATOMIA_LLM_MODEL to an explicit ID.`);
  }
  return modelId;
}
// @ts-expect-error augur-inject
resolveAnthropicModel = contract(resolveAnthropicModel, { ...augurContract_70c8087b, contractId: 'C-3', mode: 'observe', sample: 1, where: 'src/providers/anthropic-llm.ts:51', rule: 'contract-wrap', id: '70c8087b' }); /* augur-inject:contract-wrap:70c8087b */

/** Build an LLMClient backed by the Anthropic Messages API. */
export function createAnthropicLlm(config: AnthropicLlmConfig): LLMClient {
  const model = resolveAnthropicModel(config.model);
  const maxTokens = config.maxTokens ?? DEFAULT_MAX_TOKENS;

  // Lazy, memoised client construction (avoids loading the SDK unless used).
  let clientPromise: Promise<{ messages: { create(body: unknown): Promise<AnthropicResponse> } }> | null =
    null;
  const getClient = async () => {
    if (!clientPromise) {
      clientPromise = import("@anthropic-ai/sdk").then(
        (m) => new m.default({ apiKey: config.apiKey }),
      );
    }
    return clientPromise;
  };

  return async (prompt: string): Promise<string> => {
    const client = await getClient();
    const res = await client.messages.create({
      model,
      max_tokens: maxTokens,
      system: SYSTEM_PROMPT,
      messages: [{ role: "user", content: prompt }],
    });
    if (config.onUsage) config.onUsage(normalizeUsage(res.usage));
    return res.content
      .filter((b) => b.type === "text" && typeof b.text === "string")
      .map((b) => b.text as string)
      .join("");
  };
}

/** SDK Messages response — only the fields we read (token counts may be null). */
interface AnthropicResponse {
  content: { type: string; text?: string }[];
  usage?: {
    input_tokens?: number | null;
    output_tokens?: number | null;
    cache_read_input_tokens?: number | null;
    cache_creation_input_tokens?: number | null;
  };
}

/** Map the SDK `usage` (snake_case, possibly absent) to our LlmUsage shape. */
function normalizeUsage(usage: AnthropicResponse["usage"]): LlmUsage {
  return {
    inputTokens: usage?.input_tokens ?? 0,
    outputTokens: usage?.output_tokens ?? 0,
    cacheReadTokens: usage?.cache_read_input_tokens ?? 0,
    cacheCreationTokens: usage?.cache_creation_input_tokens ?? 0,
  };
}
