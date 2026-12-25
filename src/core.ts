/**
 * core.ts — Wiring module for G6 adapters.
 *
 * Exposes `analyze(repoPath)` which runs the full G1-G5 pipeline and returns
 * an AnalysisContext. Also exposes convenience helpers that adapters call
 * without duplicating pipeline logic.
 *
 * SRP: wiring only. No new analysis logic lives here.
 */

import { createHash } from "node:crypto";
import { readFile } from "node:fs/promises";
import { basename, extname, join, relative } from "node:path";
import type { Tree } from "web-tree-sitter";
import { collectProjectFiles } from "./fs/walk.js";
import { ANALYZED_SOURCE_EXTS, PROFILE_SOURCE_EXTS, TS_FAMILY_EXTS } from "./fs/source-extensions.js";
import { parse, SyntaxTooDeepError } from "./dag/parser.js";
import { extractFunctions, extractTypeDecls } from "./dag/extract.js";
import { normalize } from "./dag/normalize.js";
import { assignAnchorId } from "./dag/hash.js";
import { buildFileNode } from "./dag/merkle.js";
import { toRepoRelative } from "./fs/repo-path.js";
import { buildGraph, extractEdgeInfo, extractFunctionEdgeInfo, augmentGraph } from "./graph/build.js";
import { extractReferenceSyntax } from "./graph/reference-syntax.js";
import type { CodeGraph } from "./graph/build.js";
import { graphCacheKey, filesContentKey, localizeCachedGraph } from "./graph/cache.js";
import { InMemoryCodeGraph } from "./graph/in-memory.js";
import { assembleBundle } from "./supply/bundle.js";
import { sharedBundleCache, BUNDLE_CACHE_VERSION } from "./supply/cache.js";
import { verify, buildDefaultGates } from "./supply/verify.js";
import { resolveLanding } from "./supply/landing.js";
import { nearestEntriesFor } from "./entrypoints/context.js";
import { computeEntryPointConfigRevision } from "./entrypoints/config.js";
import { landingInjections } from "./supply/detectors.js";
import { rankExemplars, rankSpecClauses, RELEVANCE_VERSION } from "./supply/relevance.js";
import { selectSiblings, verifyThresholds } from "./supply/verify-inputs.js";
import {
  loadOntology,
  resolveCommittedOntologyDir,
  type BuiltinSelection,
} from "./domains/ontology.js";
import type { DomainOntology } from "./domains/ontology.js";
import { detectDomains, partitionDetectionResults } from "./domains/detect.js";
import {
  prepareTemplateMatchers,
  recordTemplateMatches,
  templateMatchKey,
} from "./domains/template.js";
import type { PreparedTemplateMatcher, TemplateRule } from "./domains/template.js";
import { detectionCacheKey } from "./domains/cache.js";
import { compileDomainRules } from "./domains/compile.js";
import { generateCard, createCardCache } from "./domains/card.js";
import type { CardCache, LLMClient } from "./domains/card.js";
import { createCachedEmbedder, sharedEmbeddingCache } from "./cache/embedding.js";
import type { CachedVector } from "./cache/embedding.js";
import { versionedKey } from "./cache/store.js";
import type { CacheStore } from "./cache/store.js";
import type { CacheTranscript } from "./cache/transcript.js";
import type { Providers } from "./providers/index.js";
import { parseSpecFiles } from "./spec/parse.js";
import { findExplicitLinks } from "./spec/explicit.js";
import { findStructuralLinks } from "./spec/structural.js";
import { findSemanticLinks } from "./spec/semantic.js";
import { cachedEmbeddingClient } from "./spec/embed-cache.js";
import { specLinkCacheKey } from "./spec/cache.js";
import type { SpecLinkResult } from "./spec/cache.js";
import { loadRatifiedLinks } from "./spec/persist.js";
import { combineEvidence } from "./spec/harden.js";
import type { AnchorId, ContextBundle, FileNode, FunctionNode, GateResult, Link, NearestEntry, Rule, SpecClause, TypeDecl, Verdict } from "./types.js";
import type { Landing, LandingTask } from "./supply/landing.js";
import type { DetectionResult } from "./domains/detect.js";
import type { DiffInput } from "./supply/gates/types.js";
import { planConformanceGate } from "./supply/gates/plan_conformance.js";
import type { Plan } from "./supply/plan/types.js";
import type { Lang } from "./types.js";
import { vgCrash, vgWrite } from "./obs/vestigium.js";
import { buildProjectProfile } from "./project/profile.js";
import type { ProjectProfile } from "./project/profile.js";
import { contract } from './contracts/runtime.js'; /* augur-inject:import:1c65f85f */
import augurContract_836d3589 from './contracts/cpp-header-analysis.contract.js'; /* augur-inject:contract-predicate:3c61ac25 */

// ---------------------------------------------------------------------------
// Public types
// ---------------------------------------------------------------------------

export interface AnalysisContext {
  repoPath: string;
  /** Implements CodeGraphQuery over the built graph. */
  graph: InMemoryCodeGraph;
  files: FileNode[];
  functions: FunctionNode[];
  /** Project/framework classification used to gate framework-specific maps. */
  projectProfile?: ProjectProfile;
  /**
   * The following are always populated by `analyze()`. They are optional in the
   * type so adapter tests / external callers can build a minimal context (just
   * graph + files + functions) without the G3/G4 layers.
   */
  /** Spec clauses parsed from spec/*.md + DESIGN.md under repoPath (G4). */
  specClauses?: SpecClause[];
  /** Explicit + structural code↔spec links (G4). */
  links?: Link[];
  /** Semantic project-domain results. Builtin policy examples never appear here. */
  domains?: DetectionResult[];
  /** Policy evaluation results retained for rules/violations, never ownership. */
  policyResults?: DetectionResult[];
  /**
   * Preset rules compiled from the active ontology (builtin + plugins). These
   * are the rules the supply bundle lists and the verify pipeline evaluates.
   */
  rules?: Rule[];
  /** Files that could not be read or parsed (skipped, with reason). */
  skipped?: { filePath: string; reason: string }[];
  /**
   * True when the semantic linker was active in this analysis (an embedder
   * capability was injected and spec files existed). False/absent means links
   * carry only explicit/structural (+ ratified) evidence — the embedder-less
   * skip is a capability absence, and this flag is what makes it observable.
   */
  semanticLinked?: boolean;
  /**
   * Present iff this context came from a partial / staged analyze(): a path
   * scope was applied and/or a phase was skipped. Consumers that need the FULL
   * picture (verify, supply, snapshot persistence) must treat such a context
   * as non-canonical — absence of a domain/link here does not mean absence in
   * the repo.
   */
  partial?: AnalysisScope;
}

/**
 * Scope of a partial / staged analysis. All fields optional; an empty object
 * means "full" (and analyze() then omits the `partial` marker entirely).
 */
export interface AnalysisScope {
  /**
   * Repo-relative forward-slashed path prefixes. When set, only source files
   * under one of these prefixes are parsed/analyzed. Spec-clause discovery is
   * NOT filtered (clauses are cheap and linkers only link the scoped sources).
   */
  paths?: string[];
  /** Run Phase 4 (domain detection). Default true. */
  domains?: boolean;
  /** Run Phase 5 (spec linking). Default true. */
  spec?: boolean;
}

/** True when the scope restricts anything (→ the result is non-canonical). */
export function isPartialScope(scope: AnalysisScope | undefined): boolean {
  if (!scope) return false;
  return (scope.paths?.length ?? 0) > 0 || scope.domains === false || scope.spec === false;
}

export interface BundleRequest {
  task: string;
  domainHints?: string[];
  topClauses?: number;
  topExemplars?: number;
  maxBundleBytes?: number;
}

/** Options for analyze(). */
export interface AnalyzeOptions {
  /** Suppress per-file skip warnings (default: warn to console). */
  quiet?: boolean;
  /** Explicit domain-ontology plugin dir (else ANATOMIA_PLUGIN_DIR). */
  pluginDir?: string;
  /**
   * Which builtin example policies to apply. Builtins are opt-in: omitting this
   * falls back to $ANATOMIA_BUILTIN_DOMAINS, then the ontology dir's
   * `builtins.json`, then none (domains/ontology.ts).
   */
  builtins?: BuiltinSelection;
  /**
   * Extra directories to scan for `spec/*.md` clauses, in addition to repoPath.
   * Needed when a project's code root is a subdirectory (e.g. `<repo>/src`) but
   * its spec lives at a sibling (`<repo>/spec`): register the code root for a
   * clean graph, point specDirs at the spec tree for linkage.
   */
  specDirs?: string[];
  /** Single write root used to route authored and generated OKF subtrees. */
  knowledgeWriteRoot?: string;
  /**
   * Per-file analysis reuse: prior FileNodes keyed by absolute path. When a
   * file's current source SHA-256 equals the prior FileNode's `contentHash`, the
   * whole FileNode (with its already-detached bodyAst mirrors) is reused as-is
   * and parse/extract/normalize is skipped for that file. Only the project's
   * changed files are re-parsed — the rest come straight from this map. The
   * project's fingerprint already short-circuits the all-unchanged case
   * (project/cache.ts); this is the partial-change fast path. In-process only
   * (bodyAst mirrors are not serialisable), so prior FileNodes must come from a
   * live earlier analyze() of the same project.
   */
  priorFiles?: Map<string, FileNode>;
  /**
   * Content-keyed cache for the Phase-4 domain-detection result. Keyed by file
   * paths + source content hashes + ontology (domains/cache.ts), so a fingerprint
   * miss that left the code identical (spec/config edit) reuses detection instead
   * of re-running O(domains × functions). Omit → always recompute.
   */
  detectionCache?: CacheStore<DetectionResult[]>;
  /**
   * Content-keyed cache for the Phase 2/3 built code graph. Keyed by file paths +
   * source content hashes (graph/cache.ts), so a fingerprint miss that left the code
   * identical (spec/config edit) reuses the graph instead of re-extracting edges
   * and rebuilding. Omit → always rebuild.
   */
  graphCache?: CacheStore<CodeGraph>;
  /**
   * Content-keyed cache for the Phase-5 spec-link result (clauses + links).
   * Keyed by spec file contents + source file paths/raw-content hashes
   * (spec/cache.ts), so a re-analysis whose spec and sources are unchanged
   * reuses the linked result instead of re-reading every source file through
   * both linkers. Omit → always relink.
   */
  specLinkCache?: CacheStore<SpecLinkResult>;
  /**
   * Optional capability providers. When present, Phase 5 additionally runs
   * the semantic (embedding-similarity) linker with `providers.embed`,
   * per-text cached under `providers.embedModelId` (spec/embed-cache.ts).
   * Absent → semantic linking is skipped: a missing embedder is an absent
   * CAPABILITY (like the hash-embedder tier), not a config deficiency, so no
   * error — but the skip is observable via AnalysisContext.semanticLinked.
   */
  providers?: Providers;
  /**
   * Cache transcript + session for observability. When present, the per-file
   * reuse loop records one `get` event (ns "perfile", hit = reused) per file, so
   * cache-stats reports the per-file hit-rate alongside the other caches. The
   * graph/detection caches passed above are expected to be instrumentStore-wrapped
   * by the caller, so they record themselves. Omit → no measurement.
   */
  transcript?: CacheTranscript;
  session?: string;
  /**
   * Partial / staged execution: restrict the source-file set to path prefixes
   * and/or skip the domain-detection or spec-linking phase. The returned
   * context then carries a `partial` marker so callers cannot mistake it for a
   * canonical full analysis (ProjectManager refuses to snapshot such results).
   * Phase 1-3 (parse → graph) always run — they are the foundation every
   * later phase and every consumer requires.
   */
  scope?: AnalysisScope;
  /**
   * Keep every function's detached bodyAst mirror alive on the returned
   * context (the pre-low-memory behavior). Default FALSE: analyze() extracts
   * edge info + records template matches per file in phase 1 and then RELEASES
   * the mirrors — on a large C++ repo they dominate peak heap (the 4-10GB OOMs
   * this replaced). Set true only for consumers that walk bodyAst after
   * analyze() (e.g. the dynamic-instrumentation CLI path).
   */
  retainAst?: boolean;
  /**
   * Per-file analysis disk cache (project/file-cache.ts): the cross-RESTART
   * analogue of `priorFiles`. Keyed by absolute path + source SHA-256; stores
   * the AST-less FileNode (functions with edgeInfo + templateMatches). On a
   * phase-1 miss of `priorFiles`, a disk hit skips parse/extract entirely.
   * Ignored while `retainAst` is set (stored nodes carry no AST). Failures
   * inside the store must be swallowed by the implementation (cache, not
   * correctness).
   */
  fileCache?: FileAnalysisCache;
}

/** Minimal surface analyze() needs from the per-file disk cache. */
export interface FileAnalysisCache {
  /** Stored FileNode for (absolute path, content SHA-256), or null. */
  get(filePath: string, contentHash: string): Promise<FileNode | null>;
  /** Persist an AST-less FileNode under (absolute path, content SHA-256). */
  set(filePath: string, contentHash: string, file: FileNode): Promise<void>;
}

// ---------------------------------------------------------------------------
// Source file discovery
// ---------------------------------------------------------------------------

export { ANALYZED_SOURCE_EXTS } from "./fs/source-extensions.js";
const SPEC_EXTS = new Set([".md"]);

// Source-file discovery uses the directory-pruning walk in fs/walk.ts so huge
// node_modules/dist trees are never enumerated (see that file for the why).

async function collectSourceFiles(dir: string): Promise<string[]> {
  return collectProjectFiles(dir, PROFILE_SOURCE_EXTS);
}

async function collectSpecFiles(dir: string): Promise<string[]> {
  return collectProjectFiles(dir, SPEC_EXTS);
}

/** Detect language from file extension. The default is the C++ grammar. */
export function langFor(filePath: string): Lang {
  const ext = extname(filePath).toLowerCase();
  if (ext === ".cs") return "c_sharp";
  if (ext === ".tsx" || ext === ".jsx") return "tsx";
  if (TS_FAMILY_EXTS.has(ext)) return "typescript";
  return "cpp";
}

/**
 * Detect the language of a diff for the verify path.
 *
 * Priority: explicit `targetPath` → the unified-diff `+++ b/<path>` header →
 * default C++ (so raw, path-less snippets behave as before). Reuses `langFor`
 * (the same extension→Lang map `analyze()` uses) so the verify path and the
 * analysis path agree on grammar selection.
 */
function langForDiff(diff: string, targetPath?: string): Lang {
  if (targetPath) return langFor(targetPath);
  const headerPath = diffTargetPath(diff);
  if (headerPath) return langFor(headerPath);
  return "cpp";
}

/**
 * Extract a unified diff's changed path. The post-image path wins, while a
 * deletion (`+++ /dev/null`) falls back to its `--- a/<path>` pre-image.
 */
function diffTargetPath(diff: string): string | null {
  let oldPath: string | null = null;
  let awaitingNewPath = false;
  for (const line of diff.split(/\r?\n/)) {
    if (line.startsWith("--- ")) {
      oldPath = normalizeDiffHeaderPath(line.slice(4));
      awaitingNewPath = true;
      continue;
    }
    if (!awaitingNewPath || !line.startsWith("+++ ")) continue;
    return normalizeDiffHeaderPath(line.slice(4)) ?? oldPath;
  }
  return null;
}

function diffTargetPaths(diff: string): string[] {
  const out: string[] = [];
  let oldPath: string | null = null;
  let awaitingNewPath = false;
  for (const line of diff.split(/\r?\n/)) {
    if (line.startsWith("--- ")) {
      oldPath = normalizeDiffHeaderPath(line.slice(4));
      awaitingNewPath = true;
      continue;
    }
    if (!awaitingNewPath || !line.startsWith("+++ ")) continue;
    const path = normalizeDiffHeaderPath(line.slice(4)) ?? oldPath;
    if (path && !out.includes(path)) out.push(path);
    awaitingNewPath = false;
    oldPath = null;
  }
  return out;
}

function normalizeDiffHeaderPath(raw: string): string | null {
  const path = raw.trim().replace(/\t.*$/, "");
  if (path === "/dev/null" || path === "") return null;
  return path.replace(/^[ab]\//, "");
}

/** Path segments that should be excluded from TypeScript source collection. */
const TS_EXCLUDE_SEGMENTS = new Set(["node_modules", "dist", ".git"]);

/** Declaration files, which carry no implementation to analyze. */
const DECLARATION_FILE = /\.d\.(?:ts|mts|cts)$/i;

/**
 * Return true if the path should be skipped for the JS/TS family:
 *   - declaration files (*.d.ts / *.d.mts / *.d.cts)
 *   - files under node_modules / dist / .git
 */
function shouldSkipTsPath(filePath: string): boolean {
  const normalized = filePath.replace(/\\/g, "/");
  if (DECLARATION_FILE.test(normalized)) return true;
  const segments = normalized.split("/");
  return segments.some((s) => TS_EXCLUDE_SEGMENTS.has(s));
}

/**
 * Detect a tree-sitter WASM `Abort`. Once emscripten aborts the shared module
 * (typically heap exhaustion at the 2GB ceiling), it stays dead for the life of
 * the process, so this signals "stop parsing — only a restart recovers".
 */
function isWasmAbort(err: unknown): boolean {
  return /Aborted\(\)/.test(String(err));
}

// ---------------------------------------------------------------------------
// analyze — main entry point
// ---------------------------------------------------------------------------

/**
 * Run the whole G1→G5 chain on a real repo:
 *   discover ANALYZED_SOURCE_EXTS → parse → extract → normalize → hash → Merkle DAG →
 *   code graph → domain detection → spec linking → (supply/verify ready).
 *
 * Un-parseable / unreadable files are skipped with a warning (the analysis does
 * not crash); they are recorded in `skipped`. The parser WASM is cached globally.
 */
export async function analyze(
  repoPath: string,
  options: AnalyzeOptions = {},
): Promise<AnalysisContext> {
  const started = Date.now();
  const repoName = basename(repoPath);
  vgWrite("info", "anatomia analyze start", {
    repo: repoName,
    quiet: options.quiet ?? false,
    prior_files: options.priorFiles?.size ?? 0,
  });
  const discoveredFilePaths = await collectSourceFiles(repoPath);
  const projectProfile = await buildProjectProfile(repoPath, discoveredFilePaths);
  const rawFilePaths = discoveredFilePaths.filter((path) => ANALYZED_SOURCE_EXTS.has(extname(path).toLowerCase()));
  // For the whole JS/TS family, skip declaration files and node_modules/dist.
  const unscopedFilePaths = rawFilePaths.filter((fp) => {
    const ext = extname(fp).toLowerCase();
    if (TS_FAMILY_EXTS.has(ext)) return !shouldSkipTsPath(fp);
    return true;
  });
  // Partial scope: keep only sources under one of the requested repo-relative
  // prefixes. Applied after the standard skips so a scoped run sees exactly
  // the subset a full run would have seen for those paths.
  const scopePaths = options.scope?.paths ?? [];
  const filePaths = scopePaths.length === 0
    ? unscopedFilePaths
    : unscopedFilePaths.filter((fp) => {
        const rel = relative(repoPath, fp).replace(/\\/g, "/");
        return scopePaths.some((p) => {
          const prefix = p.replace(/\\/g, "/").replace(/\/+$/, "");
          return rel === prefix || rel.startsWith(prefix + "/");
        });
      });
  vgWrite("info", "anatomia analyze files discovered", {
    repo: repoName,
    raw_files: rawFilePaths.length,
    files: filePaths.length,
  });

  // Ontology is resolved BEFORE phase 1 (it does not depend on the parsed
  // files) so the active template rules are known while the ASTs are live:
  // phase 1 records their matches per file, which is what lets the detached
  // bodyAst mirrors — the dominant heap term on large repos — be released
  // immediately instead of surviving until domain detection in phase 4.
  // Load errors are kept and surfaced by phase 4 exactly as before.
  const runDomains = options.scope?.domains !== false;
  let ontology: DomainOntology | null = null;
  let ontologyError: unknown = null;
  if (runDomains) {
    try {
      // Ontology precedence: explicit pluginDir > ANATOMIA_PLUGIN_DIR (inside
      // loadOntology) > the repo's committed `spec/domains` (plus the legacy
      // locations resolveCommittedOntologyDir still accepts). The committed
      // fallback is what lets ephemeral checkouts (Revisor PR review worktrees)
      // see the project's semantic domains.
      const committedOntologyDir =
        options.pluginDir === undefined && !process.env["ANATOMIA_PLUGIN_DIR"]
          ? resolveCommittedOntologyDir(repoPath)
          : null;

      // The committed dir is content of the repo under analysis, which for a
      // pr-review worktree is unreviewed author-controlled input — load it as
      // DATA ONLY so a checked-in `.mjs` def cannot execute in this process.
      // It is also AUTO-DISCOVERED rather than operator-chosen, so a stray or
      // malformed `.json` there must cost only that file: without skipInvalid a
      // single bad file throws, the domain phase is skipped, and the repo
      // silently loses every domain — the failure the fallback exists to fix.
      ontology = committedOntologyDir !== null
        ? await loadOntology(committedOntologyDir, {
            dataOnly: true,
            skipInvalid: true,
            builtins: options.builtins,
          })
        : await loadOntology(options.pluginDir, { builtins: options.builtins });
    } catch (err) {
      ontologyError = err;
    }
  }
  // Active template rules, deduplicated by content key (language + pattern):
  // rules sharing a pattern share recorded match results.
  const activeTemplates: TemplateRule[] = [];
  if (ontology) {
    const seenTemplateKeys = new Set<string>();
    for (const def of ontology.domains.values()) {
      for (const tpl of def.templateRules) {
        const key = templateMatchKey(tpl);
        if (seenTemplateKeys.has(key)) continue;
        seenTemplateKeys.add(key);
        activeTemplates.push(tpl);
      }
    }
  }
  const templateKeys = activeTemplates.map(templateMatchKey);
  const releaseAst = options.retainAst !== true;
  let templateRecordingFailed = false;
  let preparedTemplates: PreparedTemplateMatcher[] | null = null;
  /**
   * An AST-less FileNode (prior in-memory or disk-cached) is reusable only
   * when its recorded template matches cover the active ontology's templates —
   * otherwise the file is re-parsed so no template silently stops matching.
   * A node whose functions still carry live ASTs is always coverable (the
   * missing keys are recordable right now).
   */
  const coversTemplates = (file: FileNode): boolean => {
    if (templateRecordingFailed) return true;
    if (templateKeys.length === 0) return true;
    const recorded = file.templateKeys;
    if (
      recorded
      && templateKeys.every((key) => recorded.includes(key))
      && file.functions.every((fn) =>
        fn.bodyAst !== undefined
        || (fn.templateMatches !== undefined && templateKeys.every((key) =>
          Object.prototype.hasOwnProperty.call(fn.templateMatches, key))))
    ) return true;
    return file.functions.every((fn) => fn.bodyAst !== undefined);
  };
  /** Reuse requires either retained ASTs or the derived edge summary. */
  const coversEdgeInfo = (file: FileNode): boolean =>
    file.functions.every((fn) => fn.edgeInfo !== undefined || fn.bodyAst !== undefined);
  /**
   * Releasing a reused live AST must not mutate the caller's retained context.
   * The derived fields are the only mutable per-function data in phase 1, so a
   * shallow file/function copy is sufficient; the AST mirrors stay shared only
   * until their property is deleted from the copied function.
   */
  const copyForAstRelease = (file: FileNode): FileNode => ({
    ...file,
    ...(file.templateKeys ? { templateKeys: [...file.templateKeys] } : {}),
    functions: file.functions.map((fn) => ({
      ...fn,
      ...(fn.templateMatches ? { templateMatches: { ...fn.templateMatches } } : {}),
    })),
  });
  /**
   * Phase-1 per-file post-processing for the low-memory path: extract edge
   * info + record template matches while the detached AST mirrors are live,
   * then release the mirrors. Idempotent (reused nodes skip recorded work).
   */
  const consumeAndReleaseAsts = async (fileNode: FileNode): Promise<void> => {
    for (const fn of fileNode.functions) {
      if (fn.edgeInfo === undefined) fn.edgeInfo = extractFunctionEdgeInfo(fn);
    }
    if (
      activeTemplates.length > 0
      && fileNode.functions.length > 0
      && !templateRecordingFailed
    ) {
      try {
        preparedTemplates ??= await prepareTemplateMatchers(activeTemplates);
        recordTemplateMatches(preparedTemplates, fileNode.functions);
        const merged = new Set([...(fileNode.templateKeys ?? []), ...templateKeys]);
        fileNode.templateKeys = [...merged];
      } catch (err) {
        // Before AST release, template compilation happened inside phase 4's
        // guarded domain detection. Preserve that failure boundary: the base
        // analysis succeeds, while phase 4 reports and skips invalid domains.
        templateRecordingFailed = true;
        ontologyError ??= err;
      }
    }
    for (const fn of fileNode.functions) {
      if (fn.bodyAst !== undefined) delete fn.bodyAst;
    }
  };

  const files: FileNode[] = [];
  const allFunctions: FunctionNode[] = [];
  const skipped: { filePath: string; reason: string }[] = [];
  // web-tree-sitter trees own emscripten heap that GC does NOT reclaim; the heap
  // is capped at 2GB (`maximum: 32768` 64KB pages). extractFunctions detaches
  // each body into a plain-JS AstNode mirror (dag/freeze.ts), so a file's Tree
  // can be delete()d the instant its functions/types are extracted — bounding
  // the live native heap to ONE file at a time rather than the whole repo (which
  // exhausted the heap on large repos and poisoned the shared WASM module with a
  // cascading `Aborted()` flood — task #335). Every consumer past phase 1
  // (edge extraction, template matching) reads the detached mirror, not the tree.

  const warn = (filePath: string, reason: string): void => {
    skipped.push({ filePath, reason });
    vgWrite("warn", "anatomia analyze skipped file", {
      repo: repoName,
      file: fileLabel(repoPath, filePath),
      reason: truncateForLog(reason),
    });
    if (!options.quiet) {
      console.warn(`[anatomia/analyze] skipping ${filePath}: ${reason}`);
    }
  };

  // Phase 1 — parse + extract + hash. Each file's tree is freed as soon as its
  // functions (with detached bodyAst) and type decls are extracted; on the
  // low-memory path (releaseAst) the detached mirrors are also consumed
  // (edge info + template matches) and released per file, so peak heap is
  // bounded by ONE file's mirrors instead of the whole repo's.
  for (let index = 0; index < filePaths.length; index++) {
    const filePath = filePaths[index]!;
    if (index > 0 && index % 100 === 0) {
      vgWrite("debug", "anatomia analyze parse progress", {
        repo: repoName,
        index,
        files: filePaths.length,
        parsed: files.length,
        skipped: skipped.length,
      });
    }
    // Long analyses run inside the warm web server's event loop; yielding
    // between files keeps its HTTP routes (project list, queue status)
    // responsive instead of timing out for the whole analysis.
    if (index > 0 && index % 20 === 0) {
      await new Promise<void>((resolve) => setImmediate(resolve));
    }
    let src: string;
    try {
      src = await readFile(filePath, "utf8");
    } catch (err) {
      warn(filePath, `read failed (${String(err)})`);
      continue;
    }
    const contentHash = createHash("sha256").update(src, "utf8").digest("hex");
    // Per-file reuse: an unchanged file's prior FileNode skips parse/extract —
    // so a partial edit only re-parses files that actually changed. On the
    // low-memory path it must cover all derived data; a live-AST prior is
    // copied before release so the retained source context stays intact. The
    // retained-AST path cannot reuse an already released prior.
    const prior = options.priorFiles?.get(filePath);
    const priorReusable =
      prior != null && prior.contentHash === contentHash
      && prior.referenceSyntax?.version === 2
      && (releaseAst
        ? coversTemplates(prior) && coversEdgeInfo(prior)
        : prior.functions.every((fn) => fn.bodyAst !== undefined));
    // Cross-restart reuse: the per-file disk cache stores AST-less FileNodes,
    // so it is consulted only on the low-memory path (retained-AST consumers
    // could not be served from it).
    let diskFile: FileNode | null = null;
    if (!priorReusable && releaseAst && options.fileCache) {
      diskFile = await options.fileCache.get(filePath, contentHash);
      if (
        diskFile
        && (
          diskFile.contentHash !== contentHash
          || diskFile.referenceSyntax?.version !== 2
          || !coversTemplates(diskFile)
          || !coversEdgeInfo(diskFile)
        )
      ) {
        diskFile = null;
      }
    }
    options.transcript?.record({
      kind: "get", ts: Date.now(), session: options.session ?? "",
      ns: "perfile", hit: priorReusable || diskFile !== null, key: contentHash,
    });
    if (priorReusable) {
      const reusedFile = releaseAst && prior.functions.some((fn) => fn.bodyAst !== undefined)
        ? copyForAstRelease(prior)
        : prior;
      if (releaseAst) await consumeAndReleaseAsts(reusedFile);
      files.push(reusedFile);
      allFunctions.push(...reusedFile.functions);
      continue;
    }
    if (diskFile) {
      files.push(diskFile);
      allFunctions.push(...diskFile.functions);
      continue;
    }
    const lang = langFor(filePath);
    let fns: FunctionNode[];
    let typeDecls: TypeDecl[] = [];
    let referenceSyntax: FileNode["referenceSyntax"];
    let tree: Tree | null = null;
    try {
      tree = await parse(src, lang);
      // extractFunctions detaches each body (freezeBody) → the tree is no longer
      // needed once extraction + anchor hashing (both read the detached mirror)
      // complete.
      fns = extractFunctions(tree, src, filePath);
      typeDecls = extractTypeDecls(tree, filePath);
      // Anchors fold the REPO-RELATIVE path, so the same commit yields the same
      // anchor in the repo and in any worktree of it.
      for (const fn of fns) assignAnchorId(fn, normalize(fn.bodyAst!), toRepoRelative(filePath, repoPath));
      referenceSyntax = lang === "typescript" || lang === "tsx"
        ? extractReferenceSyntax(tree, fns)
        : { version: 2, scopes: [], bindings: [], exports: [], references: [] };
    } catch (err) {
      // Parse / extract / normalize failure on one file must not abort the run.
      warn(filePath, `parse/extract failed (${String(err)})`);
      // A tree-sitter WASM `Abort` is unrecoverable: emscripten marks the shared
      // module instance dead, so EVERY subsequent parse in this process aborts
      // too. Continuing would flood the log with tens of thousands of identical
      // `Aborted()` lines and stall for minutes before returning a near-empty
      // result. Stop the scan now; the warm server's next restart gets a fresh
      // module. (Per-file freeing above is what keeps us from reaching this.)
      if (isWasmAbort(err)) {
        vgCrash("wasm-abort", err, {
          repo: repoName,
          file: fileLabel(repoPath, filePath),
          parsed: files.length,
          skipped: skipped.length,
        });
        if (!options.quiet) {
          console.warn(
            "[anatomia/analyze] tree-sitter WASM aborted (heap exhausted); " +
              "stopping scan — restart clears the poisoned module",
          );
        }
        break;
      }
      continue;
    } finally {
      // Bodies are detached; release this file's native memory now.
      if (tree) {
        try {
          tree.delete();
        } catch {
          // A tree from an aborted parse may already be unusable; ignore.
        }
      }
    }
    const fileNode = buildFileNode(filePath, fns, typeDecls);
    fileNode.referenceSyntax = referenceSyntax;
    fileNode.contentHash = contentHash;
    if (releaseAst) {
      await consumeAndReleaseAsts(fileNode);
      // Persist the now AST-less node so the NEXT process (warm-server
      // restart, CLI rerun) skips parse/extract for this content entirely.
      if (options.fileCache) {
        await options.fileCache.set(filePath, contentHash, fileNode);
      }
    }
    files.push(fileNode);
    allFunctions.push(...fns);
  }

  // Phase 2/3 — edge extraction + graph build. Reused when the code identity is
  // unchanged (e.g. a spec/config-only edit that busts the fingerprint but not
  // the code): the largest uncached slice of a re-analysis. No cache → build.
  let codeGraph: CodeGraph;
  const graphCache = options.graphCache;
  if (graphCache) {
    const key = graphCacheKey(files, repoPath);
    const hit = await graphCache.get(key);
    if (hit) {
      vgWrite("debug", "anatomia graph cache hit", { repo: repoName, files: files.length });
      codeGraph = localizeCachedGraph(hit, files);
    } else {
      vgWrite("debug", "anatomia graph cache miss", { repo: repoName, files: files.length });
      codeGraph = buildGraph(files, extractEdgeInfo(files));
      await graphCache.set(key, codeGraph);
    }
  } else {
    vgWrite("debug", "anatomia graph build", { repo: repoName, files: files.length });
    codeGraph = buildGraph(files, extractEdgeInfo(files));
  }
  const graph = new InMemoryCodeGraph(codeGraph);

  // Phase 4 — domain detection (G3). Builtin ontology + optional plugins.
  // Staged execution: scope.domains === false skips the whole phase (the
  // context then carries the `partial` marker). The ontology itself was
  // resolved before phase 1 (template rules must be known while ASTs are
  // live); a load failure there surfaces here, matching the old behavior.
  let domains: DetectionResult[] = [];
  let policyResults: DetectionResult[] = [];
  let rules: Rule[] = [];
  if (runDomains) try {
    if (ontologyError) throw ontologyError;
    if (!ontology) throw new Error("ontology unavailable");
    // Detection is O(domains × functions). Reuse the prior result when the code
    // identity (file paths + source content hashes) and ontology are unchanged — the
    // spec/config-only-edit case, where the fingerprint busts but the DAG does
    // not. No cache configured → always recompute (the hermetic default).
    const detectionCache = options.detectionCache;
    let detected: DetectionResult[] = [];
    if (detectionCache) {
      const key = detectionCacheKey(files, ontology, repoPath);
      const hit = await detectionCache.get(key);
      if (hit) {
        vgWrite("debug", "anatomia domain detection cache hit", { repo: repoName, files: files.length });
        detected = hit;
      } else {
        vgWrite("debug", "anatomia domain detection cache miss", { repo: repoName, files: files.length });
        detected = await detectDomains(ontology, graph, allFunctions, { repoRoot: repoPath });
        await detectionCache.set(key, detected);
      }
    } else {
      vgWrite("debug", "anatomia domain detection start", { repo: repoName, files: files.length });
      detected = await detectDomains(ontology, graph, allFunctions, { repoRoot: repoPath });
    }
    ({ domains, policyResults } = partitionDetectionResults(detected));
    // Surface the ontology's preset rules so supply can list them and verify
    // can evaluate them (detection only reports violations on existing code).
    rules = compileDomainRules(ontology);
  } catch (err) {
    vgWrite("error", "anatomia domain detection failed", {
      repo: repoName,
      files: files.length,
      error: truncateForLog(String(err)),
    });
    if (!options.quiet) {
      console.warn(`[anatomia/analyze] domain detection failed: ${String(err)}`);
    }
  }

  // (Trees were freed per-file in phase 1; the detached bodyAst mirrors retained
  // on the returned context are plain JS and pin no native memory.)

  // Phase 5 — spec linking (G4). Parse markdown, then explicit + structural
  // (+ semantic when an embedder capability is present) links.
  // Staged execution: scope.spec === false skips the whole phase.
  const runSpec = options.scope?.spec !== false;
  let specClauses: SpecClause[] = [];
  let links: Link[] = [];
  let semanticLinked = false;
  if (runSpec) try {
    // Scan the code root plus any extra spec dirs (e.g. a sibling spec/ when the
    // code root is <repo>/src). De-dupe so an overlapping dir is not parsed twice.
    const specRoots = [repoPath, ...(options.specDirs ?? [])];
    const collected = await Promise.all(specRoots.map((d) => collectSpecFiles(d)));
    const specPaths = [...new Set(collected.flat())];
    vgWrite("debug", "anatomia spec files discovered", {
      repo: repoName,
      spec_roots: specRoots.length,
      spec_files: specPaths.length,
    });
    if (specPaths.length > 0) {
      const sourcePaths = files.map((f) => f.path);
      // Semantic linking is capability-gated: it runs only when an embedder
      // was injected. The embedder is wrapped in the per-text content-key
      // cache so re-analysis embeds only changed texts (deterministic either
      // way). The skip without a provider is recorded on the context.
      const embedProviders = options.providers;
      const embedClient = embedProviders
        ? cachedEmbeddingClient(embedProviders.embed, sharedEmbeddingCache(), embedProviders.embedModelId)
        : undefined;
      semanticLinked = embedClient !== undefined;
      const runLinkers = async (): Promise<SpecLinkResult> => {
        const knowledgeRoot = options.knowledgeWriteRoot;
        const clauses = await parseSpecFiles(specPaths, knowledgeRoot ? {
          generatedRoot: join(knowledgeRoot, "data", "generated", "anatomia"),
          domainRoot: join(knowledgeRoot, "data", "domains"),
          annotationRoot: join(knowledgeRoot, "data", "scene-annotations"),
          projectId: repoName,
        } : { projectId: repoName });
        const [explicit, structural, semantic] = await Promise.all([
          findExplicitLinks(clauses, sourcePaths),
          findStructuralLinks(clauses, sourcePaths),
          embedClient
            ? findSemanticLinks(clauses, sourcePaths, embedClient)
            : Promise.resolve([] as Link[]),
        ]);
        return { specClauses: clauses, links: [...explicit, ...structural, ...semantic] };
      };
      // Reuse the linked result when spec contents + source contents are
      // unchanged (the code-only / config-only edit cases). No cache
      // configured → always relink (the hermetic default). The embedder id is
      // folded into the key: results with/without semantic evidence (or from
      // a different embedding model) never cross-serve.
      const specLinkCache = options.specLinkCache;
      let result: SpecLinkResult;
      if (specLinkCache) {
        const specContents = await Promise.all(
          specPaths.map(async (p) => ({ path: p, content: await readFile(p, "utf8") })),
        );
        const key = specLinkCacheKey(
          specContents,
          files,
          embedProviders?.embedModelId,
          options.knowledgeWriteRoot,
        );
        const hit = await specLinkCache.get(key);
        if (hit) {
          vgWrite("debug", "anatomia spec link cache hit", { repo: repoName, spec_files: specPaths.length });
          result = hit;
        } else {
          vgWrite("debug", "anatomia spec link cache miss", { repo: repoName, spec_files: specPaths.length });
          result = await runLinkers();
          await specLinkCache.set(key, result);
        }
      } else {
        result = await runLinkers();
      }
      specClauses = result.specClauses;
      // Merge the committed ratified links (spec/data/spec-links.json) over the
      // heuristic proposals. Loaded OUTSIDE the spec-link cache: ratification
      // changes the artifact but not the .md/source inputs the key folds, so
      // merging after the cache keeps a fresh ratify visible on the next
      // analyze without a key bust. Ratified links are explicit/1.0, so they
      // win the (from,to) dedup against structural/semantic proposals; pairs
      // with independent structural + semantic evidence get noisy-OR combined.
      const ratified = await loadRatifiedLinks(repoPath);
      links = combineEvidence([...ratified, ...result.links]);
    }
  } catch (err) {
    vgWrite("error", "anatomia spec linking failed", {
      repo: repoName,
      error: truncateForLog(String(err)),
    });
    if (!options.quiet) {
      console.warn(`[anatomia/analyze] spec linking failed: ${String(err)}`);
    }
  }

  vgWrite("info", "anatomia analyze done", {
    repo: repoName,
    files: files.length,
    functions: allFunctions.length,
    skipped: skipped.length,
    domains: domains.length,
    policies: policyResults.length,
    links: links.length,
    duration_ms: Date.now() - started,
  });

  return {
    repoPath,
    projectProfile,
    graph,
    files,
    functions: allFunctions,
    specClauses,
    links,
    domains,
    policyResults,
    rules,
    skipped,
    semanticLinked,
    // Mark scoped/staged results so no consumer mistakes them for canonical.
    ...(isPartialScope(options.scope)
      ? {
          partial: {
            ...(scopePaths.length > 0 ? { paths: [...scopePaths] } : {}),
            ...(runDomains ? {} : { domains: false }),
            ...(runSpec ? {} : { spec: false }),
          },
        }
      : {}),
  };
}
// @ts-expect-error augur-inject
analyze = contract(analyze, { ...augurContract_836d3589, contractId: 'C-4', mode: 'observe', sample: 1, where: 'src/core.ts:396', rule: 'contract-wrap', id: '836d3589' }); /* augur-inject:contract-wrap:836d3589 */

// ---------------------------------------------------------------------------
// buildContextBundle
// ---------------------------------------------------------------------------

/**
 * Assemble a minimal but real-shaped ContextBundle for the given task.
 * Full G3-G5 domain resolution is not wired here; adapters use what is
 * available in the AnalysisContext.
 */
export async function buildContextBundle(
  ctx: AnalysisContext,
  req: BundleRequest,
  bundleCache: CacheStore<ContextBundle> = sharedBundleCache(),
): Promise<ContextBundle> {
  const key = bundleCacheKey(ctx, req, await computeEntryPointConfigRevision(ctx.repoPath));
  const cached = await bundleCache.get(key);
  if (cached) return cached;

  const topClauses = req.topClauses ?? 12;
  const topExemplars = req.topExemplars ?? 5;
  const maxBundleBytes = req.maxBundleBytes ?? 32768;
  const specClauses = rankSpecClauses(req.task, ctx.specClauses ?? [], { topClauses });
  const exemplars = rankExemplars(req.task, ctx.functions, { topExemplars });
  const injections = landingInjections(ctx);

  const landings = await resolveLanding(
    { description: req.task, domainHints: req.domainHints },
    injections.detector,
    injections.layerRules,
    injections.siblings,
  );

  const landingAnchors = landings
    .map((l) => l.anchor)
    .filter((a): a is AnchorId => a !== null);
  const impactRadius = await impactRadiusForLandings(ctx, landingAnchors);

  // Existing domains that actually have implementors in this repo feed the
  // duplication-avoidance segment of the bundle (DESIGN §9.1 ①).
  const activeDomains = (ctx.domains ?? []).filter((m) => m.implementors.length > 0);
  const existingDomains = activeDomains.map((m) => m.domain);

  // Policies can contribute applicable rules without becoming semantic domains.
  // A policy is active when it matched code or emitted a violation.
  const activePolicies = (ctx.policyResults ?? [])
    .filter((result) => result.implementors.length > 0 || result.violations.length > 0)
    .map((result) => result.domain);
  const activeNames = new Set([...existingDomains, ...activePolicies]);
  const applicable = (ctx.rules ?? []).filter((r) => activeNames.has(r.id.split("/")[0]!));

  // "Which way in exercises this change" — derived from the entry graph, which
  // is memoised per context so repeated bundles pay for it once.
  const nearestEntries = await nearestEntriesFor(ctx, landingAnchors[0] ?? null);

  const bundle = assembleFittingBundle(
    {
      landingAnchors,
      rules: applicable,
      specClauses,
      exemplars,
      impactRadius,
      existingDomains,
      nearestEntries,
    },
    maxBundleBytes,
  );

  await bundleCache.set(key, bundle);
  return bundle;
}

function assembleFittingBundle(
  inputs: {
    landingAnchors: AnchorId[];
    rules: Rule[];
    specClauses: SpecClause[];
    exemplars: FunctionNode[];
    impactRadius: AnchorId[];
    existingDomains: string[];
    nearestEntries: NearestEntry[];
  },
  maxBytes: number,
): ContextBundle {
  let specClauses = inputs.specClauses;
  let exemplars = inputs.exemplars;
  let bundle = assembleBundle({
    landingAnchors: inputs.landingAnchors,
    rules: inputs.rules,
    specClauses,
    exemplars,
    impactRadius: inputs.impactRadius,
    existingDomains: inputs.existingDomains,
    nearestEntries: inputs.nearestEntries,
  }).bundle;

  if (!Number.isFinite(maxBytes) || maxBytes <= 0) return bundle;

  while (bundleBytes(bundle) > maxBytes && specClauses.length > 0) {
    specClauses = specClauses.slice(0, -1);
    bundle = assembleBundle({
      landingAnchors: inputs.landingAnchors,
      rules: inputs.rules,
      specClauses,
      exemplars,
      impactRadius: inputs.impactRadius,
      existingDomains: inputs.existingDomains,
      nearestEntries: inputs.nearestEntries,
    }).bundle;
  }
  while (bundleBytes(bundle) > maxBytes && exemplars.length > 0) {
    exemplars = exemplars.slice(0, -1);
    bundle = assembleBundle({
      landingAnchors: inputs.landingAnchors,
      rules: inputs.rules,
      specClauses,
      exemplars,
      impactRadius: inputs.impactRadius,
      existingDomains: inputs.existingDomains,
      nearestEntries: inputs.nearestEntries,
    }).bundle;
  }
  return bundle;
}

function bundleBytes(bundle: ContextBundle): number {
  return Buffer.byteLength(JSON.stringify(bundle), "utf8");
}

async function impactRadiusForLandings(
  ctx: AnalysisContext,
  landingAnchors: AnchorId[],
): Promise<AnchorId[]> {
  const out: AnchorId[] = [];
  const seen = new Set<AnchorId>();
  for (const anchor of landingAnchors.sort()) {
    const nodes = await ctx.graph.reachable(anchor, {
      maxDepth: 2,
      direction: "both",
      kinds: ["calls"],
    });
    for (const node of nodes) {
      if (seen.has(node.id)) continue;
      seen.add(node.id);
      out.push(node.id);
      if (out.length >= 50) return out;
    }
  }
  return out;
}

/**
 * Cache key for a context bundle. Folds the request (task + domain hints) with a
 * digest of EVERY ctx field the bundle reads — files (path + structural hash),
 * spec clauses (which can live outside ctx.files), domains, policies, rules, and
 * entry-point config — so a change to any of them busts the cache and no stale
 * bundle is served.
 */
function bundleCacheKey(ctx: AnalysisContext, req: BundleRequest, entryPointConfigRevision: string): string {
  const h = createHash("sha256");
  h.update(req.task);
  h.update("\0");
  h.update([...(req.domainHints ?? [])].sort().join(","));
  h.update("\0");
  h.update(`${RELEVANCE_VERSION}|${req.topClauses ?? 12}|${req.topExemplars ?? 5}|${req.maxBundleBytes ?? 32768}`);
  h.update("\0");
  h.update(filesContentKey(ctx.files));
  h.update("\0");
  h.update(entryPointConfigRevision);
  h.update("\0");
  for (const c of ctx.specClauses ?? []) {
    h.update(`${c.id}|${c.heading ?? ""}|${c.text ?? ""}\0`);
  }
  h.update("\0");
  for (const d of ctx.domains ?? []) {
    h.update(`domain|${d.domain}|${[...d.implementors].sort().join(",")}\0`);
  }
  h.update("\0");
  for (const p of ctx.policyResults ?? []) {
    const isActive = p.implementors.length > 0 || p.violations.length > 0;
    h.update(`policy|${p.domain}|${isActive ? "active" : "inactive"}\0`);
  }
  h.update("\0");
  for (const r of ctx.rules ?? []) h.update(`${JSON.stringify(r)}\0`);
  return versionedKey(h.digest("hex"), "bundle", BUNDLE_CACHE_VERSION);
}

// ---------------------------------------------------------------------------
// buildVerdict
// ---------------------------------------------------------------------------

/**
 * Parse `diff` with the correct grammar for its language, then run the 5-gate
 * verify pipeline. Uses a zero-vector mock embed client (no real LLM calls).
 *
 * Language is detected (in priority order):
 *   1. an explicit `targetPath` (the file the diff applies to), via `langFor`;
 *   2. the unified-diff `+++ b/<path>.<ext>` header, via `langFor`;
 *   3. defaulting to C++ (preserves prior behaviour for raw, path-less snippets).
 *
 * This makes the verify path language-aware: a TypeScript diff is parsed with
 * the TS grammar (so TS-only syntax is handled, not mis-parsed as C++), a C++
 * diff with the cpp grammar, and a C# diff with the c_sharp grammar.
 */
export interface VerifyOptions {
  /**
   * Production providers (real embedder + LLM). When present, the duplication
   * gate runs against the real embedder and the existing domains are distilled
   * into cards (via providers.llm) to compare against — so duplication is a
   * meaningful flag rather than a always-pass mock.
   */
  providers?: Providers;
  /** Reused card cache (content-keyed) so repeated verify calls skip the LLM. */
  cardCache?: CardCache;
  /**
   * Reused embedding cache (content-keyed per text) so repeated verify calls
   * skip re-embedding unchanged domain-card texts. Defaults to a process-shared
   * store (sharedEmbeddingCache) when providers are present and this is omitted.
   */
  embeddingCache?: CacheStore<CachedVector>;
  /**
   * Domain plan to check the diff against (`verify --plan`). Present → the
   * advisory plan_conformance gate runs once over the diff's changed paths.
   */
  plan?: Plan;
  /** Project id whose plan items apply, when the plan spans several repos. */
  planRepo?: string;
}

export async function buildVerdict(
  ctx: AnalysisContext,
  diff: string,
  targetPath?: string,
  opts?: VerifyOptions,
): Promise<Verdict> {
  const verdict = await runGateVerdict(ctx, diff, targetPath, opts);
  if (!opts?.plan) return verdict;
  // plan_conformance is a property of the WHOLE diff (a file is off-plan only
  // after every plan item was considered), so it runs once here rather than
  // inside the per-file gate set that runGateVerdict splits a diff into.
  const gate = planConformanceGate(opts.plan, diffTargetPaths(diff), {
    ...(opts.planRepo ? { repo: opts.planRepo } : {}),
  });
  return {
    ...verdict,
    gates: [...verdict.gates, gate],
    // Advisory: the verdict's pass/fail is unchanged, only the suggestion grows.
    suggestion: gate.suggestion
      ? [verdict.suggestion, `[warn ${gate.gate}] ${gate.suggestion}`].filter(Boolean).join("\n\n")
      : verdict.suggestion,
  };
}

/**
 * Files of one diff verified at the same time. Each file keeps its tree-sitter
 * Tree in the shared, fixed-size WASM memory until its gates finish, so running
 * every file of a large diff at once exhausts it and crashes the process.
 */
const VERIFY_FILE_CONCURRENCY = 8;

/** Promise.all over `items` with at most `limit` running; results keep item order. */
async function mapWithLimit<T, R>(
  items: readonly T[],
  limit: number,
  run: (item: T) => Promise<R>,
): Promise<R[]> {
  const results = new Array<R>(items.length);
  let next = 0;
  const worker = async (): Promise<void> => {
    while (next < items.length) {
      const index = next++;
      results[index] = await run(items[index]!);
    }
  };
  await Promise.all(Array.from({ length: Math.min(limit, items.length) }, worker));
  return results;
}

async function runGateVerdict(
  ctx: AnalysisContext,
  diff: string,
  targetPath?: string,
  opts?: VerifyOptions,
): Promise<Verdict> {
  if (!targetPath) {
    const sections = splitUnifiedDiffByFile(diff);
    if (sections.length > 1) {
      const verdicts = await mapWithLimit(sections, VERIFY_FILE_CONCURRENCY, (section) =>
        runGateVerdict(ctx, section.diff, section.path, opts),
      );
      return mergeVerdicts(verdicts);
    }
  }

  // Fall back to the diff's own `+++ b/<path>` header when the caller gave no
  // path (the CLI's documented `--file` default, and the only case reachable
  // for a SINGLE-file diff — the multi-file branch above always supplies one).
  // Without it every changed function was attributed to the literal "<diff>",
  // which no link, rule or sibling sample can ever match: spec_linkage reported
  // each fully-added function as an orphan even when its file carried an
  // `@spec` annotation, and `by:path` rules silently never applied.
  const resolvedPath = targetPath ?? diffTargetPath(diff) ?? undefined;

  const source = sourceFromDiffInput(diff);
  const lang = langForDiff(diff, resolvedPath);
  let tree: Tree;
  try {
    tree = await parse(source, lang);
  } catch (err) {
    if (err instanceof SyntaxTooDeepError) return tooDeepVerdict(err, resolvedPath);
    throw err;
  }
  // tree-sitter Tree は WASM メモリを所有する。diff の fns/bodyAst は buildVerdict 内で
  // しか使われない (verdict は anchor 文字列のみ保持) ので、verify 完了後に必ず解放する。
  // これをしないと warm サーバの per-verify で Tree がリークし WASM 枯渇 (Aborted) する。
  try {
  const fns = extractFunctions(tree, source, resolvedPath ?? "<diff>");
  const diffTypes = extractTypeDecls(tree, resolvedPath ?? "<diff>");
  for (const fn of fns) assignAnchorId(fn, normalize(fn.bodyAst!));

  // Diff-augmented graph: overlay the new functions + their outgoing edges onto
  // the analyzed graph so rule_conformance sees brand-new violating calls (a
  // call into a forbidden layer is invisible against the unmodified graph). Must
  // run while the tree is alive (extractEdgeInfo walks bodyAst), before delete().
  const diffFile = buildFileNode(resolvedPath ?? "<diff>", fns, diffTypes);
  const diffEdgeInfo = extractEdgeInfo([diffFile]);
  const verifyGraph = new InMemoryCodeGraph(
    augmentGraph(ctx.graph.raw, [diffFile], diffEdgeInfo),
  );

  // Embedder + domain cards.
  //   With providers: real embedder + LLM-distilled domain-card texts, so the
  //     duplication gate actually flags reinvented domains (DESIGN §9.1 ③).
  //   Without: zero-vector mock embed + no cards → duplication gate passes
  //     (preserves the hermetic, API-free default used by tests/adapters).
  let embed = opts?.providers?.embed;
  let domainCards: { domain: string; text: string }[] | undefined;
  if (opts?.providers) {
    // Cache embeddings per text: the stable card texts are reused across verifies
    // and only the changed code is re-embedded (matters for a networked embedder).
    embed = createCachedEmbedder(
      opts.providers.embed,
      opts.embeddingCache ?? sharedEmbeddingCache(),
      opts.providers.embedModelId,
    );
    domainCards = await buildDomainCardTexts(
      ctx,
      opts.providers.llm,
      opts.cardCache,
      opts.providers.llmModelId,
    );
  } else {
    embed = async (texts: string[]): Promise<number[][]> => texts.map(() => [0]);
  }

  const diffInput: DiffInput = {
    changed: fns,
    graph: verifyGraph,
    // Pre-change graph for delta gates (coupling_delta compares against this).
    baseGraph: ctx.graph,
    domainCards,
    // Domain + global rules so the rule_conformance gate can evaluate them.
    rules: ctx.rules ?? [],
    // Real spec clauses + links so the spec_linkage gate has context to judge
    // whether the changed functions tie into any spec clause (orphan warning).
    specClauses: ctx.specClauses ?? [],
    links: ctx.links ?? [],
    // Repo-relative thresholds + sibling conventions: without these the
    // coupling_delta and convention_drift gates pass unconditionally (they
    // treat absence as "nothing to compare against"), leaving only 3 of the
    // 5 gates live on this path. Memoized per ctx (verify-inputs.ts).
    thresholds: await verifyThresholds(ctx),
    siblings: selectSiblings(ctx, resolvedPath, fns),
  };

  const gates = buildDefaultGates({ embed: embed! });
    return await verify(diffInput, gates);
  } finally {
    tree.delete();
  }
}

/**
 * Verdict for a file whose functions could not be read. Source code fails, because
 * no gate looked at it; a data file (JSON, text) holds no functions to look at.
 */
function tooDeepVerdict(err: SyntaxTooDeepError, path: string | undefined): Verdict {
  const isData = path !== undefined && !ANALYZED_SOURCE_EXTS.has(extname(path).toLowerCase());
  const suggestion = isData ? null : `${path ?? "<diff>"}: not checked, ${err.message}. Reduce the nesting.`;
  return {
    pass: isData,
    gates: [
      { gate: "rule_conformance", pass: isData, anchors: [], suggestion },
      { gate: "duplication", pass: true, anchors: [], suggestion: null },
      { gate: "spec_linkage", pass: true, anchors: [], suggestion: null },
      { gate: "coupling_delta", pass: true, anchors: [], suggestion: null },
      { gate: "convention_drift", pass: true, anchors: [], suggestion: null },
    ],
    anchors: [],
    suggestion: suggestion && `[BLOCK rule_conformance] ${suggestion}`,
  };
}

function splitUnifiedDiffByFile(diff: string): Array<{ path: string; diff: string }> {
  const paths = diffTargetPaths(diff);
  if (paths.length <= 1) return [];

  const lines = diff.split(/\r?\n/);
  const sections: string[][] = [];
  let current: string[] = [];
  for (const line of lines) {
    if (line.startsWith("diff --git ") && current.length > 0) {
      sections.push(current);
      current = [];
    }
    current.push(line);
  }
  if (current.length > 0) sections.push(current);

  const out: Array<{ path: string; diff: string }> = [];
  for (const section of sections) {
    const text = section.join("\n");
    const path = diffTargetPath(text);
    if (!path) continue;
    out.push({ path, diff: text });
  }
  return out.length > 1 ? out : [];
}

function mergeVerdicts(verdicts: Verdict[]): Verdict {
  const gateNames: GateResult["gate"][] = [
    "rule_conformance",
    "duplication",
    "spec_linkage",
    "coupling_delta",
    "convention_drift",
  ];
  const gates = gateNames.map((gate) => {
    const parts = verdicts.flatMap((v) => v.gates.filter((g) => g.gate === gate));
    const anchors = uniqueAnchors(parts.flatMap((g) => g.anchors));
    const suggestions = uniqueStrings(
      parts.map((g) => g.suggestion).filter((s): s is string => s !== null),
    );
    return {
      gate,
      pass: parts.every((g) => g.pass),
      anchors,
      suggestion: suggestions.length ? suggestions.join("\n") : null,
    };
  });
  const anchors = uniqueAnchors(verdicts.flatMap((v) => v.anchors));
  const suggestions = uniqueStrings(
    verdicts.map((v) => v.suggestion).filter((s): s is string => s !== null),
  );
  return {
    pass: verdicts.every((v) => v.pass),
    gates,
    anchors,
    suggestion: suggestions.length ? suggestions.join("\n") : null,
  };
}

function uniqueAnchors(values: AnchorId[]): AnchorId[] {
  return [...new Set(values)].sort();
}

function uniqueStrings(values: string[]): string[] {
  return [...new Set(values)].sort();
}

/**
 * Distil each non-empty detected domain into a card and return its compare
 * text (summary + rules) for the duplication gate. Content-keyed via the
 * card cache, so unchanged domains do not re-invoke the LLM.
 */
async function buildDomainCardTexts(
  ctx: AnalysisContext,
  llm: LLMClient,
  cache: CardCache = createCardCache(),
  modelId?: string,
): Promise<{ domain: string; text: string }[]> {
  const out: { domain: string; text: string }[] = [];
  for (const d of ctx.domains ?? []) {
    if (d.implementors.length === 0) continue;
    const card = await generateCard(d.domain, d, ctx.graph, llm, cache, { modelId });
    out.push({ domain: card.domain, text: [card.summary, ...card.rules].join("\n") });
  }
  return out;
}

function sourceFromDiffInput(input: string): string {
  if (!looksLikeUnifiedDiff(input)) return input;

  const postImageLines: string[] = [];
  let inHunk = false;

  for (const line of input.split(/\r?\n/)) {
    if (line.startsWith("@@")) {
      inHunk = true;
      continue;
    }
    if (!inHunk) continue;
    if (line.startsWith("diff --git ") || line.startsWith("index ")) {
      inHunk = false;
      continue;
    }
    if (line.startsWith("+++") || line.startsWith("---")) continue;
    if (line.startsWith("\\ No newline")) continue;

    if (line.startsWith("+") || line.startsWith(" ")) {
      postImageLines.push(line.slice(1));
    }
  }

  return postImageLines.length > 0 ? postImageLines.join("\n") : input;
}

function looksLikeUnifiedDiff(input: string): boolean {
  return /^diff --git /m.test(input) || /^@@ .* @@/m.test(input);
}

function fileLabel(repoPath: string, filePath: string): string {
  const rel = relative(repoPath, filePath);
  return rel && !rel.startsWith("..") ? rel : basename(filePath);
}

function truncateForLog(value: string, max = 500): string {
  return value.length <= max ? value : `${value.slice(0, max)}...(truncated)`;
}

// ---------------------------------------------------------------------------
// getImpactRadius
// ---------------------------------------------------------------------------

/**
 * BFS-reachable set from the given anchor (outgoing edges).
 */
export async function getImpactRadius(
  ctx: AnalysisContext,
  anchor: AnchorId,
): Promise<AnchorId[]> {
  const nodes = await ctx.graph.reachable(anchor);
  return nodes.map((n) => n.id);
}

// ---------------------------------------------------------------------------
// Re-export types adapters need
// ---------------------------------------------------------------------------

export type { Landing, LandingTask };
