import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { chmodSync, mkdtempSync, mkdirSync, writeFileSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { dirname, join, relative } from 'node:path';
import { fileURLToPath } from 'node:url';
import { analyze } from '../../../dist/core.js';
import { buildRepoNode } from '../../../dist/dag/merkle.js';

const data = name => readFileSync(new URL(name, import.meta.url), 'utf8');
const root = mkdtempSync(join(tmpdir(), 'anatomia-repo-'));
try {
  for (const row of data('repo.data').trimEnd().split('\n')) {
    const [path, source] = row.split('|');
    mkdirSync(dirname(join(root, path)), { recursive: true });
    writeFileSync(join(root, path), source + '\n');
  }
  const cli = fileURLToPath(new URL('../../../bin/anatomia.mjs', import.meta.url));
  const find = () => JSON.parse(execFileSync(process.execPath,
    [cli, 'find', 'same', '--repo', root, '--json'], { cwd: root, encoding: 'utf8' })).hits
    .map(h => [relative(root, h.filePath), h.startLine, h.name, h.anchor]);
  const report = async paths => {
    const { files } = await analyze(root, { quiet: true, scope: { paths, domains: false } });
    const hits = [];
    let out = '';
    for (const file of files.sort((a,b) => Buffer.compare(Buffer.from(a.path), Buffer.from(b.path)))) {
      const path = relative(root, file.path);
      out += 'file ' + JSON.stringify(path) + ' ' + file.hash + '\n';
      for (const fn of file.functions) {
        const line = fn.sourceRange.start.line;
        out += 'anchor ' + line + ' ' + JSON.stringify(fn.name) + ' ' + fn.id + '\n';
        if (fn.name === 'same') hits.push([path, line, fn.name, fn.id]);
      }
    }
    if (!paths) {
      assert.equal(hits.length, 8);
      assert.deepEqual(find(), hits);
      console.error('CLI find same:', JSON.stringify(hits));
    }
    return out + 'repo ' + buildRepoNode(files).hash + '\n';
  };
  const full = await report();
  const subset = await report(['z\\same.CPP', 'a', 'a/same.cpp', 'a']);
  writeFileSync(join(root, 'd.c'), 'int same(){return 8;}\n');
  const changed = await report();
  assert.notEqual(changed.split('repo ').pop(), full.split('repo ').pop());
  if (process.getuid() !== 0) {
    chmodSync(join(root, 'z/same.CPP'), 0);
    const remaining = find();
    assert.equal(remaining.length, 7);
    assert.ok(remaining.every(hit => hit[0] !== 'z/same.CPP'));
    console.error('CLI unreadable file skipped, 7 hits');
  }
  if (process.argv[2] === '--emit') process.stdout.write(JSON.stringify({repo:full,subset,changed}));
  else if (process.argv[2] === '--print') process.stdout.write(full + subset + changed);
  else {
    assert.equal(full, data('repo.golden'));
    assert.equal(changed, data('changed.golden'));
    assert.equal(subset, data('subset.golden'));
  }
} finally {
  rmSync(root, { recursive: true, force: true });
}
