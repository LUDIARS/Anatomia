import { resolveModel } from "@ludiars/one-shot";

export default {
  post: (result: string, model?: string): true | string =>
    (result.startsWith("claude-") && result === resolveModel(model ?? "opus", "claude"))
      || "Anthropic SDK model differs from the resolved Claude model ID",
};
