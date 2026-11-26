/**
 * src/fs/walk.ts — directory-pruning source-file walk.
 *
 * The analysis + fingerprint passes only ever care about a project's own source
 * (.cpp/.h/.cs/.js/.jsx/.mjs/.cjs/.ts/.tsx/.mts/.cts/.md), never its vendored
 * deps or build output. A naive
 * `readdir(root, { recursive: true })` still *enumerates* node_modules/dist in
 * full before any filter runs — on a real repo that is tens of thousands of
 * entries and turns a sub-second scan into minutes. This walk prunes excluded
 * directories at the directory level (it never descends into them) so the cost
 * is proportional to the source tree, not the vendored tree.
 *
 * Symlinks are not followed (a symlinked dir reports isDirectory() === false),
 * which also avoids cycles via junctions (e.g. a node_modules junction).
 *
 * Nested working trees are not part of the project either: a subdirectory that
 * is its own clone (`.git` directory) or a `git worktree` checkout (`.git`
 * file pointing into `.../worktrees/...`) is a full second copy of some
 * repository. Teams keep task worktrees inside the main checkout, and git does
 * not ignore them, so walking them multiplies the analysed source by the
 * number of worktrees until the heap runs out (Revisor, 2026-10-01: seven
 * Concordia worktrees). Submodules (`.git` file pointing into
 * `.../modules/...`) are still walked — they are part of the checkout.
 *
 * SRP: traversal plus the one exclusion policy every analysis walk shares —
 * the built-in prune list above and whatever git ignores (./git-ignore.ts).
 * Extension sets stay with the callers (core.ts analyze, project/fingerprint.ts,
 * project/spec-detect.ts), and they go through `collectProjectFiles` rather
 * than assembling exclusion sets around raw `collectFilesByExt`.
 */
import { readdir, readFile } from "node:fs/promises";
import { join, extname, relative, basename } from "node:path";
import { queryGitIgnoredPaths, type GitIgnoreFailure } from "./git-ignore.js";

/** Directory names never descended into (vendored deps, build output, VCS). */
export const EXCLUDE_DIRS = new Set(["node_modules", "dist", ".git", ".anatomia"]);

/** What the crude reader could and could not take from a root .gitignore. */
export interface GitignoreDirScan {
  /** Bare directory names the reader understood. */
  dirs: Set<string>;
  /**
   * Rules it had to drop — root-anchored, globbed, or containing a path
   * separator. These are silently NOT excluded, which is exactly how a
   * .gitignore made entirely of root-anchored directory rules (a C++ repo
   * hiding its build output and its vendored dependency tree) ends up
   * excluding nothing at all.
   */
  skipped: string[];
}

/**
 * Read `root/.gitignore`, retaining bare directory names and reporting how
 * many rules it could not express. Returns empty collections when the file is
 * absent or unreadable.
 */
export async function scanGitignoreDirs(root: string): Promise<GitignoreDirScan> {
  const dirs = new Set<string>();
  const skipped: string[] = [];
  let text: string;
  try {
    text = await readFile(join(root, ".gitignore"), "utf8");
  } catch {
    return { dirs, skipped };
  }
  for (const raw of text.split(/\r?\n/)) {
    const line = raw.trim();
    if (!line || line.startsWith("#") || line.startsWith("!")) continue;
    if (line.includes("*") || line.includes("?") || line.includes("[")) {
      skipped.push(line);
      continue;
    }
    if (line.startsWith("/")) {
      skipped.push(line); // root-anchored — the reader cannot anchor
      continue;
    }
    const name = line.endsWith("/") ? line.slice(0, -1) : line;
    if (name && !name.includes("/")) dirs.add(name);
    else skipped.push(line);
  }
  return { dirs, skipped };
}

/**
 * Recursively collect files under `dir` whose extension is in `exts`, pruning
 * any directory whose name is in `excludeDirs` (default EXCLUDE_DIRS). Unreadable
 * directories are skipped, never fatal.
 */
export async function collectFilesByExt(
  dir: string,
  exts: ReadonlySet<string>,
  excludeDirs: Set<string> = EXCLUDE_DIRS,
  isIgnored: IgnorePredicate = () => false,
): Promise<string[]> {
  const result: string[] = [];
  const stack: string[] = [dir];
  while (stack.length > 0) {
    const current = stack.pop() as string;
    let entries: import("node:fs").Dirent[];
    try {
      entries = await readdir(current, { withFileTypes: true });
    } catch {
      continue; // unreadable dir — skip, do not crash the whole walk
    }
    if (current !== dir && (await isNestedWorkingTree(current, entries))) continue;
    for (const entry of entries) {
      const full = join(current, entry.name);
      if (entry.isDirectory()) {
        if (excludeDirs.has(entry.name)) continue;
        if (isIgnored(relPath(dir, full), true)) continue;
        stack.push(full);
      } else if (entry.isFile() && exts.has(extname(entry.name).toLowerCase())) {
        if (isIgnored(relPath(dir, full), false)) continue;
        result.push(full);
      }
    }
  }
  return result;
}

/**
 * True when `path` (a subdirectory of the walk root, with its listing
 * `entries`) is a separate clone or a `git worktree` checkout. A `.git` file
 * that cannot be read is treated as a submodule (kept) — skipping real source
 * because of an unreadable marker would silently shrink the analysis.
 */
export async function isNestedWorkingTree(path: string, entries: readonly import("node:fs").Dirent[]): Promise<boolean> {
  const marker = entries.find((entry) => entry.name === ".git");
  if (!marker) return false;
  if (marker.isDirectory()) return true;
  if (!marker.isFile()) return false;
  let text: string;
  try {
    text = await readFile(join(path, ".git"), "utf8");
  } catch {
    return false;
  }
  const match = /^gitdir:\s*(.+)$/m.exec(text);
  if (!match) return false;
  return /[\\/]worktrees[\\/]/.test(match[1]!.trim());
}

/**
 * Decides whether a path found by the walk should be dropped.
 * `path` is relative to the walk root, forward slashes, no trailing slash.
 */
export type IgnorePredicate = (path: string, isDirectory: boolean) => boolean;

/** Walk-root-relative path in git's shape (forward slashes). */
function relPath(root: string, full: string): string {
  return relative(root, full).replace(/\\/g, "/");
}

/**
 * The exclusion policy every analysis walk shares: built-in vendored/build
 * directories plus whatever git ignores.
 *
 * Falls back to the crude root-.gitignore reader when git cannot answer (no
 * git, not a work tree). That path is strictly worse but keeps non-git
 * directories analyzable, which the CLI relies on.
 *
 * The fallback is never silent when it actually costs coverage. Losing the
 * ignore rules does not fail loudly — it just pulls vendored dependency trees
 * and build output into the walk until the analysis dies of heap exhaustion,
 * with nothing in the log tying that back to a git that refused to answer.
 */
export async function buildIgnorePolicy(
  root: string,
): Promise<{ excludeDirs: Set<string>; isIgnored: IgnorePredicate }> {
  const result = await queryGitIgnoredPaths(root);
  if (!result.ok) {
    const { dirs, skipped } = await scanGitignoreDirs(root);
    warnAboutFallback(root, result.failure, skipped);
    return { excludeDirs: new Set([...EXCLUDE_DIRS, ...dirs]), isIgnored: () => false };
  }
  return {
    excludeDirs: EXCLUDE_DIRS,
    isIgnored: (path, isDirectory) =>
      isDirectory ? result.paths.dirs.has(path) : result.paths.files.has(path),
  };
}

/**
 * Warn when the fallback is either unexpected (git refused) or lossy (rules the
 * crude reader cannot express). A plain directory with a simple .gitignore stays
 * quiet — that is the case the fallback exists for.
 *
 * The walk root's directory name is named, not its full path. A single Anatomia
 * install analyzes dozens of registered projects, so a warning that does not say
 * which one is not actionable; the containing path adds nothing but disclosure.
 */
function warnAboutFallback(root: string, failure: GitIgnoreFailure, skipped: string[]): void {
  if (failure.kind !== "refused" && skipped.length === 0) return;
  const lost = skipped.length
    ? ` ${skipped.length} rule(s) cannot be expressed by the fallback and will NOT be excluded.`
    : "";
  const cause =
    failure.kind === "refused"
      ? "git refused to report ignored paths"
      : "git could not report ignored paths";
  // `root` comes from registered project configuration. Keep the useful final
  // path component, but never let control characters forge or alter log output.
  const projectName = basename(root).replace(/[\p{Cc}\p{Cf}\p{Zl}\p{Zp}]/gu, "?") || "<filesystem root>";
  console.warn(
    `[anatomia/fs] ${projectName}: ${cause}. Falling back to the root .gitignore reader.${lost}`,
  );
}

/**
 * Collect a project's own source files: the pruning walk with the shared
 * exclusion policy applied. The single entry point for analysis-facing
 * discovery — callers should not assemble exclusion sets themselves.
 */
export async function collectProjectFiles(root: string, exts: ReadonlySet<string>): Promise<string[]> {
  const { excludeDirs, isIgnored } = await buildIgnorePolicy(root);
  return collectFilesByExt(root, exts, excludeDirs, isIgnored);
}
