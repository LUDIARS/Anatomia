export const CPP_SOURCE_EXTS: ReadonlySet<string> = new Set([
  ".c", ".cc", ".cpp", ".cxx",
  ".h", ".hh", ".hpp", ".hxx",
]);

export const TS_FAMILY_EXTS: ReadonlySet<string> = new Set([
  ".js", ".jsx", ".mjs", ".cjs",
  ".ts", ".tsx", ".mts", ".cts",
]);

export const ANALYZED_SOURCE_EXTS: ReadonlySet<string> = new Set([
  ...CPP_SOURCE_EXTS, ".cs", ...TS_FAMILY_EXTS,
]);

// Java and Go inform the default graph view even without a parser.
export const PROFILE_SOURCE_EXTS: ReadonlySet<string> = new Set([
  ...ANALYZED_SOURCE_EXTS, ".java", ".go",
]);

// The fingerprint also tracks Markdown because it can change spec links.
export const FINGERPRINT_SOURCE_EXTS: ReadonlySet<string> = new Set([
  ...PROFILE_SOURCE_EXTS, ".md",
]);
