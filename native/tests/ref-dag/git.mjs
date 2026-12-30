import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { readFileSync, writeFileSync } from 'node:fs';
import { relative } from 'node:path';
import { fileURLToPath } from 'node:url';
import { analyze } from '../../../dist/core.js';
import { queryGitIgnoredPaths } from "../../../dist/fs/git-ignore.js";
import { buildRepoNode } from '../../../dist/dag/merkle.js';

const cli = fileURLToPath(new URL('../../../bin/anatomia.mjs', import.meta.url));
let expected;
for (const root of process.argv.slice(2, 4)) {
  const { files } = await analyze(root, { quiet: true, scope: { domains: false } });
  const hits = [];
  let out = '';
  for (const file of files.sort((a,b) => Buffer.compare(Buffer.from(a.path), Buffer.from(b.path)))) {
    const path = relative(root, file.path);
    out += 'file ' + JSON.stringify(path) + ' ' + file.hash + '\n';
    for (const fn of file.functions) {
      const line = fn.sourceRange.start.line;
      out += 'anchor ' + line + ' ' + JSON.stringify(fn.name) + ' ' + fn.id + '\n';
      hits.push([path, line, fn.name, fn.id]);
    }
  }
  out += 'repo ' + buildRepoNode(files).hash + '\n';
  const actual = JSON.parse(execFileSync(process.execPath,
    [cli, 'find', 'same', '--repo', root, '--json'], { cwd: root, encoding: 'utf8' })).hits
    .map(h => [relative(root, h.filePath), h.startLine, h.name, h.anchor]);
  console.error(JSON.stringify(actual));
  assert.deepEqual(actual, hits);
  assert.equal(hits.length, 6);
  expected ??= out;
  assert.equal(out, expected);
}
if (process.argv[4] === 'print') process.stdout.write(expected);
else assert.equal(expected, readFileSync(new URL('git.golden', import.meta.url), 'utf8'));

// Git refusal is distinct from a successful empty ignore set. The old walk
// warns and falls back. The native consumer requires a complete producer.
const root = process.argv[2];
writeFileSync(root + '/.git/index', 'invalid');
const result = await queryGitIgnoredPaths(root);
assert.equal(result.ok, false);
assert.equal(result.failure.kind, 'refused');
const fallback = JSON.parse(execFileSync(process.execPath,
  [cli, 'find', 'same', '--repo', root, '--json'], { cwd: root, encoding: 'utf8' })).hits;
assert.equal(fallback.length, 6);
console.error('corrupt index: refused, legacy fallback hits', fallback.length);
