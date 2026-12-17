import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join, relative} from 'node:path';
import {fileURLToPath} from 'node:url';
import {analyze} from '../../../dist/core.js';
import {buildRepoNode} from '../../../dist/dag/merkle.js';
import {parse} from '../../../dist/dag/parser.js';
import {extractFunctions} from '../../../dist/dag/extract.js';
import {normalize} from '../../../dist/dag/normalize.js';
import {assignAnchorId} from '../../../dist/dag/hash.js';

const read = file => readFileSync(new URL(file, import.meta.url), 'utf8');
const cli = fileURLToPath(new URL('../../../bin/anatomia.mjs', import.meta.url));
const root = mkdtempSync(join(tmpdir(), 'anatomia-methods-'));
try {
  const shapes = [], rejected = [], rawSignatures = [];
  for (const row of read('methods.data').trimEnd().split('\n')) {
    const [policy, path, raw] = row.split('|');
    const code = raw.replaceAll('\\r','\r').replaceAll('\\n','\n');
    const tree = await parse(code, 'typescript');
    try {
      const functions = extractFunctions(tree, code, path);
      const ids = functions.map(f => {
        const body = normalize(f.bodyAst);
        const id = assignAnchorId(f, body, path);
        if (policy === 'ok') {
          shapes.push([path, f.sourceRange.start.line, f.name, f.sourceRange.start.column, f.signature, f.signatureShape,
            body, f.structuralHash, id].join('\t'));
          rawSignatures.push([path, f.sourceRange.start, f.name, f.signature, id]);
        }
        return id;
      });
      if (policy === 'ok') {
        assert.equal(tree.rootNode.hasError, false);
        writeFileSync(join(root, path), code);
      } else rejected.push([path, tree.rootNode.hasError, ids]);
    } finally { tree.delete(); }
  }
  const {files} = await analyze(root, {quiet:true, scope:{domains:false}});
  files.sort((a,b) => Buffer.compare(Buffer.from(a.path),Buffer.from(b.path)));
  assert.equal(files.length, 8);
  const [a,b,c,d,e,f,g,h] = files.map(file => file.functions);
  assert.equal(new Set(a.map(fn => fn.id)).size, 3);
  assert.notEqual(b[1].id,b[2].id);
  assert.equal(c[0].id,c[1].id);
  assert.deepEqual(d.map(fn => fn.name), ['<anonymous>', '<anonymous>']);
  assert.equal(d[0].id,d[1].id);
  assert.equal(e.length,0);
  assert.equal(f[0].sourceRange.start.line,1);
  assert.equal(g[0].id,g[1].id);
  assert.deepEqual(g.map(fn => fn.structuralHash).reverse(),h.map(fn => fn.structuralHash));
  let report = '';
  for (const file of files) {
    report += 'file ' + JSON.stringify(relative(root,file.path)) + ' ' + file.hash + '\n';
    for (const fn of file.functions)
      report += 'anchor ' + fn.sourceRange.start.line + ' ' + JSON.stringify(fn.name) + ' ' + fn.id + '\n';
  }
  report += 'repo ' + buildRepoNode(files).hash + '\n';
  const finds = {};
  for (const name of ['same','value','alpha','<anonymous>','ignored']) {
    const hits = JSON.parse(execFileSync(process.execPath,
      [cli,'find',name,'--repo',root,'--json'],{cwd:root,encoding:'utf8'})).hits;
    finds[name] = hits.map(hit => [relative(root,hit.filePath),hit.startLine,hit.name,hit.signature,hit.anchor]);
    const expected = rawSignatures.filter(row => row[2] === name)
      .map(([path, point, symbol, signature, id]) => [path, point.line, symbol, signature, id]);
    assert.deepEqual(finds[name], expected);
    console.error('find',name,hits.length);
  }
  const golden = '[report]\n' + report + '[shapes]\n' + shapes.join('\n') +
    '\n[legacy]\n' + JSON.stringify({finds,rejected}, null, 2) + '\n';
  console.error('shapes',shapes.length,'unsupported',rejected.length);
  if (process.argv[2] === '--print') process.stdout.write(golden);
  else assert.equal(golden, read('methods.golden'));
} finally { rmSync(root,{recursive:true,force:true}); }
