// Run after npm run build. All project state and generated input live in a fresh directory.
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { appendFileSync, copyFileSync, mkdirSync, mkdtempSync, readFileSync, readdirSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, extname, join, relative, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { gunzipSync } from 'node:zlib';
import { langFor } from '../../../dist/core.js';
import { parse } from '../../../dist/dag/parser.js';
import { extractFunctions, extractTypeDecls } from '../../../dist/dag/extract.js';
import { normalize } from '../../../dist/dag/normalize.js';
import { assignAnchorId } from '../../../dist/dag/hash.js';
import { buildFileNode } from '../../../dist/dag/merkle.js';
import { ANALYZED_SOURCE_EXTS } from '../../../dist/fs/source-extensions.js';

const repo = fileURLToPath(new URL('../../../', import.meta.url));
const probes = process.argv.slice(2).map(path => resolve(path));
assert(probes.length > 0, 'pass one or more anatomia_test_dag_context binaries');
const paths = execFileSync('git', ['ls-files', '-z', '--', 'src'], {cwd: repo, encoding: 'utf8'})
  .split('\0').filter(Boolean);
assert(paths.length > 0);
const sources = paths.filter(path => ANALYZED_SOURCE_EXTS.has(extname(path).toLowerCase()));
console.log('src', paths.length, 'tracked files,', sources.length, 'source files');
const tmp = mkdtempSync(join(tmpdir(), 'anatomia-dag-'));
const root = join(tmp, 'source');
const home = join(tmp, 'home');
const env = {
  HOME: home, ANATOMIA_HOME: home, ANATOMIA_VESTIGIUM: '0', PATH: process.env.PATH,
  TZ: 'UTC', LANG: 'en_US.UTF-8', GIT_CONFIG_NOSYSTEM: '1', GIT_CONFIG_GLOBAL: '/dev/null',
};
function project(...args) {
  return JSON.parse(execFileSync(process.execPath, [join(repo, 'bin/anatomia.mjs'), 'project', ...args, '--json'],
    {cwd: root, env, encoding: 'utf8'}));
}
try {
  mkdirSync(home);
  for (const path of paths) {
    mkdirSync(dirname(join(root, path)), {recursive: true});
    copyFileSync(join(repo, path), join(root, path));
  }
  project('add', 'self', root);
  const summary = project('analyze', 'self');
  assert.equal(summary.cacheHit, false);
  const cache = join(home, 'cache', 'self', 'files');
  const files = new Map();
  let count = 0;
  for (const name of readdirSync(cache, {recursive: true})) {
    if (!name.endsWith('.json.gz')) continue;
    const {file} = JSON.parse(gunzipSync(readFileSync(join(cache, name))));
    const path = relative(root, file.path).split(sep).join('/');
    assert(!files.has(path), path);
    files.set(path, file);
    count += file.functions.length;
  }
  assert.equal(files.size, summary.files);
  assert.equal(count, summary.functions);
  assert.deepEqual([...files.keys()].sort(), sources.filter(path => !path.endsWith('.d.ts')).sort());
  console.log('Node CLI', files.size, 'files,', count, 'functions');
  const input = join(tmp, 'expected.jsonl');
  for (const path of sources) {
    const full = join(root, path);
    const source = readFileSync(full, 'utf8');
    const tree = await parse(source, langFor(path));
    try {
      const functions = extractFunctions(tree, source, full);
      for (const fn of functions) {
        fn.normalized = normalize(fn.bodyAst);
        assignAnchorId(fn, fn.normalized, path);
      }
      const direct = buildFileNode(full, functions, extractTypeDecls(tree, full));
      // The CLI skips declaration files and releases its ASTs after analysis.
      const file = files.get(path) ?? direct;
      assert.deepEqual(file.functions.map(f => f.id), functions.map(f => f.id), path);
      assert.equal(file.hash, direct.hash, path);
      file.functions.forEach((fn, i) => { fn.normalized = functions[i].normalized; });
      appendFileSync(input, JSON.stringify({file, path, source}) + '\n');
    } finally {
      tree.delete();
    }
  }
  for (const probe of probes) {
    execFileSync(probe, [], {cwd: join(repo, 'native/tests'), stdio: 'inherit',
      env: {...env, ANATOMIA_DAG_TEST_INPUT: input}});
  }
} finally {
  rmSync(tmp, {recursive: true, force: true});
}
