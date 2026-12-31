import { describe, expect, it } from "vitest";
import { definitionLine, headingLine, keyValueLine, textAfterSpace } from "./markdown-line.js";
import { parseOkfContent } from "./okf-parser.js";
import { frontmatterTitleOf, headingOf } from "../map/content-sources.js";

const PARTS = ["#", "##", "#######", " ", "  ", "\t", "\u00a0", "\r", "\u2028", "a", "日本", ":", "::", "-"];

/** Every line of up to four parts. */
function* lines(): Generator<string> {
  let level = [""];
  for (let length = 0; length <= 4; length++) {
    yield* level;
    level = level.flatMap((line) => PARTS.map((part) => line + part));
  }
}

describe("Markdown line readers", () => {
  it("accept the same lines as the patterns they replace", () => {
    const different: string[] = [];
    const same = (line: string, actual: unknown, expected: unknown): void => {
      if (JSON.stringify(actual) !== JSON.stringify(expected)) different.push(line);
    };
    for (const line of lines()) {
      const heading = /^(#{1,6})\s+(.+?)\s*$/.exec(line);
      same(line, headingLine(line, 6), heading && { level: heading[1]!.length, text: heading[2]!.trim() });
      const definition = /^\s*([^:]{1,120})\s+::?\s+(.+)$/.exec(line);
      same(line, definitionLine(line), definition && { term: definition[1]!.trim(), text: definition[2]!.trim() });
      const spaced = /^\s+(.+?)\s*$/.exec(line);
      same(line, textAfterSpace(line), spaced && spaced[1]!.trim());
      const trimmed = line.trim();
      const pair = /^([^:]+):(?:\s*(.*))?$/.exec(trimmed);
      same(line, keyValueLine(trimmed), pair && { key: pair[1]!.trim(), value: pair[2] ?? "" });
    }
    expect(different).toEqual([]);
  });

  it("keeps the 120 character limit of a definition's term", () => {
    expect(definitionLine(`${"a".repeat(120)} : b`)).toMatchObject({ text: "b" });
    expect(definitionLine(`${"a".repeat(121)} : b`)).toBeNull();
  });

  it("reads long lines that do not match without retrying every split", () => {
    const gap = " ".repeat(100_000);
    const document = [
      "---", `title: a${gap}\u2028b`, `- ${gap}\u2028b`, `key:${gap}\u2028b`, "---",
      `# ${gap}a\u2028b`, `${gap}b`, `[id:${gap}b`, `a${gap}{#b} c`, "| a |", `${gap}b`, `- ${gap}a\u2028b`,
    ].join("\n");
    expect(parseOkfContent(document, "a.md").clauses.length).toBeGreaterThan(0);
    expect(headingOf(document)).toBeNull();
    expect(frontmatterTitleOf(document)).toBe("a");
  });

  it("keeps an inline list as text once it nests too deeply", () => {
    const list = "[".repeat(20_000) + "]".repeat(20_000);
    expect(parseOkfContent(`---\nkey: ${list}\n---\n# Title\nbody`, "a.md").clauses).toHaveLength(1);
  });
});
