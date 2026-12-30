import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {dirname, join, relative} from 'node:path';
import {fileURLToPath} from 'node:url';
import {analyze, langFor} from '../../../dist/core.js';
import {buildRepoNode} from '../../../dist/dag/merkle.js';
import {parse} from '../../../dist/dag/parser.js';
import {extractFunctions} from '../../../dist/dag/extract.js';
import {normalize} from '../../../dist/dag/normalize.js';
import {assignAnchorId} from '../../../dist/dag/hash.js';
import {ANALYZED_SOURCE_EXTS} from '../../../dist/fs/source-extensions.js';

const mapping = {
  cpp: 'c cc cpp cxx h hh hpp hxx',
  c_sharp: 'cs',
  typescript: 'ts js mjs cjs mts cts',
  tsx: 'tsx jsx',
};
const actual = new Set();
for (const [lang, names] of Object.entries(mapping)) {
  for (const ext of names.split(' ')) {
    assert.equal(langFor('file.' + ext), lang);
    actual.add('.' + ext);
  }
}
assert.deepEqual(actual, ANALYZED_SOURCE_EXTS);
console.error('Node analyze extensions', JSON.stringify(mapping));

const read = file => readFileSync(new URL(file, import.meta.url), 'utf8');
const cli = fileURLToPath(new URL('../../../bin/anatomia.mjs', import.meta.url));
const root = mkdtempSync(join(tmpdir(), 'anatomia-ts-'));
try {
  let rejected = '';
  const cases = new Map();
  for (const row of read('typescript.data').trimEnd().split('\n')) {
    const [key, path, raw] = row.split('|');
    const code = raw.replaceAll('\\r\\n','\r\n');
    if (key === 'reject') {
      const tree = await parse(code, 'typescript');
      try {
        const ids = extractFunctions(tree, code, path)
          .map(f => assignAnchorId(f, normalize(f.bodyAst), path));
        rejected += JSON.stringify([path, tree.rootNode.hasError, ids]) + '\n';
      } finally { tree.delete(); }
      continue;
    }
    if (!cases.has(key)) cases.set(key, new Map());
    cases.get(key).set(path, code);
  }
  let output = '';
  let baseline;
  for (const [key, edits] of cases) {
    for (const [path, code] of edits) {
      mkdirSync(dirname(join(root, path)), {recursive:true});
      writeFileSync(join(root, path), code);
    }
    const {files} = await analyze(root, {quiet:true, scope:{domains:false}});
    assert.equal(files.length, 4);
    let report = '';
    const hits = [];
    for (const file of files.sort((a,b) => Buffer.compare(Buffer.from(a.path), Buffer.from(b.path)))) {
      const path = relative(root, file.path);
      report += 'file ' + JSON.stringify(path) + ' ' + file.hash + '\n';
      for (const f of file.functions) {
        const line = f.sourceRange.start.line;
        report += 'anchor ' + line + ' ' + JSON.stringify(f.name) + ' ' + f.id + '\n';
        if (f.name === 'same') hits.push([path, line, f.name, f.id]);
      }
    }
    report += 'repo ' + buildRepoNode(files).hash + '\n';
    if (key === 'base') {
      baseline = report;
      const cliHits = JSON.parse(execFileSync(process.execPath,
        [cli,'find','same','--repo',root,'--json'], {cwd:root, encoding:'utf8'})).hits
        .map(h => [relative(root,h.filePath),h.startLine,h.name,h.anchor]);
      assert.equal(cliHits.length, 3);
      assert.deepEqual(cliHits, hits);
      console.error('find same', JSON.stringify(hits));
    }
    assert.equal(report === baseline, ['base','rename','numeric'].includes(key), key);
    output += '[' + key + ']\n' + report;
  }
  output += '[reject]\n' + rejected;
  if (process.argv[2] === '--print') process.stdout.write(output);
  else assert.equal(output, read('typescript.golden'));
} finally {
  rmSync(root, {recursive:true, force:true});
}
