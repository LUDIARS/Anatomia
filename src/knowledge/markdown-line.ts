/**
 * Linear-time readers for one Markdown line.
 *
 * They accept the same lines as patterns such as `#\s+(.+?)\s*$`, whose backtracking
 * grows much faster than the line, and look at each character a fixed number of times.
 */

/** The characters `.` does not match. */
const LINE_BREAK = /[\n\r\u2028\u2029]/;

/** What `\s+(.+?)\s*$` captures from `rest`, trimmed; null when it does not match. */
export function textAfterSpace(rest: string): string | null {
  if (!/^\s/.test(rest)) return null;
  const text = rest.trim();
  // Spaces alone still match when one is left over for the captured text.
  if (text === "") return /./.test(rest.slice(1)) ? "" : null;
  return LINE_BREAK.test(text) ? null : text;
}

/** An ATX heading of at most `maxLevel` marks. */
export function headingLine(line: string, maxLevel: number): { level: number; text: string } | null {
  const level = /^#*/.exec(line)![0].length;
  if (level === 0 || level > maxLevel) return null;
  const text = textAfterSpace(line.slice(level));
  return text === null ? null : { level, text };
}

/** `term : text` or `term :: text`; the term holds at most 120 characters and no colon. */
export function definitionLine(line: string): { term: string; text: string } | null {
  const colon = line.indexOf(":");
  if (colon < 2 || !/\s$/.test(line.slice(0, colon))) return null;
  const term = line.slice(0, colon).trim();
  if (term.length > 120) return null;
  const rest = line.slice(line.startsWith("::", colon) ? colon + 2 : colon + 1);
  if (!/^\s/.test(rest)) return null;
  const text = rest.trimStart();
  if (text === "") return rest.length > 1 && !LINE_BREAK.test(rest.at(-1)!) ? { term, text } : null;
  return LINE_BREAK.test(text) ? null : { term, text: text.trimEnd() };
}

/** `key: value` of a trimmed frontmatter line; the value may be empty. */
export function keyValueLine(trimmed: string): { key: string; value: string } | null {
  const colon = trimmed.indexOf(":");
  if (colon < 1) return null;
  const value = trimmed.slice(colon + 1).trimStart();
  return LINE_BREAK.test(value) ? null : { key: trimmed.slice(0, colon).trim(), value };
}
