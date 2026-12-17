import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {dirname, join, relative} from 'node:path';
import {fileURLToPath} from 'node:url';
import {TypeRegistry} from '../../../dist/graph/type-resolve.js';
import {analyze, langFor} from '../../../dist/core.js';
import {buildRepoNode} from '../../../dist/dag/merkle.js';
import {parse} from '../../../dist/dag/parser.js';
import {extractFunctions} from '../../../dist/dag/extract.js';
import {normalize} from '../../../dist/dag/normalize.js';
import {assignAnchorId} from '../../../dist/dag/hash.js';

const read = file => readFileSync(new URL(file, import.meta.url), 'utf8');
const nested = process.argv.includes('--nested');
const heritage = process.argv.includes('--heritage');
const tsx = process.argv.includes('--tsx');
const suite = tsx ? 'tsx' : heritage ? 'heritage' : nested ? 'nested' : 'methods';
const rows = read(suite + '.data').trimEnd().split('\n');
const moved = new Map();
if (nested) {
  const old = JSON.parse(read('methods.golden').split('[legacy]\n')[1]);
  for (const row of read('methods.data').trimEnd().split('\n')) {
    if (!row.startsWith('moved|')) continue;
    const path = row.split('|')[1];
    moved.set(path, old.rejected.find(entry => entry[0] === path)[2]);
    rows.push(row.replace('moved|','ok|'));
  }
}
const cli = fileURLToPath(new URL('../../../bin/anatomia.mjs', import.meta.url));
const root = mkdtempSync(join(tmpdir(), 'anatomia-methods-'));
try {
  const shapes = [], rejected = [], rawSignatures = [];
  for (const row of rows) {
    const [policy, path, raw] = row.split('|');
    const code = raw.replaceAll('\\r','\r').replaceAll('\\n','\n');
    const tree = await parse(code, langFor(path));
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
        if (moved.has(path)) assert.deepEqual(ids, moved.get(path));
        mkdirSync(dirname(join(root, path)), {recursive:true});
        writeFileSync(join(root, path), code);
      } else rejected.push([path, tree.rootNode.hasError, ids]);
    } finally { tree.delete(); }
  }
  const {files} = await analyze(root, {quiet:true, scope:{domains:false}});
  const walk = [...files];
  files.sort((a,b) => Buffer.compare(Buffer.from(a.path),Buffer.from(b.path)));
  let registryOutput = '';
  if (tsx) {
    assert.equal(files.length, 18);
    const byPath = path => files.find(file => relative(root,file.path) === path).functions;
    assert.equal(langFor('a.tsx'), 'tsx');
    assert.equal(langFor('b.jsx'), 'tsx');
    assert.equal(byPath('e.tsx').length, 0);
    assert.equal(byPath('a.tsx')[0].structuralHash, byPath('b.jsx')[0].structuralHash);
    assert.notEqual(byPath('a.tsx')[0].id, byPath('b.jsx')[0].id);
    assert.notEqual(byPath('a.tsx')[0].structuralHash, byPath('k.tsx')[0].structuralHash);
    rawSignatures.sort((a,b) => Buffer.compare(Buffer.from(a[0]), Buffer.from(b[0])));
  } else if (heritage) {
    assert.equal(files.length, 18);
    const registry = TypeRegistry.build(walk);
    rawSignatures.sort((a,b) => Buffer.compare(Buffer.from(a[0]), Buffer.from(b[0])));
    const lookup = (type, method) => registry.resolveMethod(type, method);
    const at = path => files.find(file => relative(root,file.path) === path);
    const first = path => at(path).functions[0];
    assert.deepEqual(at('c.ts').types[0].bases, ['Base','Face','Extra']);
    assert.deepEqual(lookup('Leaf','same'), [first('c.ts').id, at('b.ts').functions[1].id,
      first('b.ts').id, first('a.ts').id]);
    assert.equal(lookup('Diamond','same').length, 2);
    assert.equal(lookup('CycleA','same').length, 2);
    assert.equal(lookup('Repeat','same').length, 1);
    assert.deepEqual(lookup('Same','echo'), ['k.ts','l.ts','zulu/impl.ts','alpha/impl.ts']
      .map(path => first(path).id));
    assert.equal(first('k.ts').structuralHash,first('l.ts').structuralHash);
    assert.notEqual(first('n.ts').structuralHash,at('n.ts').functions[1].structuralHash);
    registryOutput += '[bases]\n';
    for (const file of walk) {
      for (const type of file.types ?? []) {
        registryOutput += [JSON.stringify(relative(root,file.path)),type.name,...type.bases].join(' ') + '\n';
      }
    }
    registryOutput += '[queries]\n';
    for (const key of ['Child same','Leaf same','Leaf only','Leaf read','Leaf missing','Diamond same',
        'CycleA same','CycleB same','X same','X map','Empty same','Same echo','Same same',
        '子 same','Derived same','Derived <anonymous>','Repeat same','Unknown same']) {
      const ids = lookup(...key.split(' '));
      registryOutput += [key,...ids].join(' ') + '\n';
    }
    registryOutput += '[accepted]\n';
    for (const prior of ['methods','nested']) {
      const old = JSON.parse(read(prior + '.golden').split('[legacy]\n')[1]);
      for (const row of read(prior + '.data').trimEnd().split('\n')) {
        const [policy,path] = row.split('|');
        if (policy !== 'heritage') continue;
        const ids = old.rejected.find(entry => entry[0] === path)[2];
        registryOutput += [prior,path,...ids].join(' ') + '\n';
      }
    }
  } else if (nested) {
    assert.equal(files.length, 18);
    const byPath = path => files.find(file => relative(root,file.path) === path).functions;
    const names = path => byPath(path).map(f => f.name);
    assert.deepEqual(names('a.ts'), ['outer','same']);
    assert.deepEqual(names('d.ts'), ['outer','handler','same']);
    assert.deepEqual(names('f.ts'), ['<anonymous>','<anonymous>']);
    assert.deepEqual(names('m.ts'), ['wrap']);
    assert.deepEqual(names('nested.ts'), ['<anonymous>']);
    assert.notEqual(byPath('b.ts')[1].id, byPath('b.ts')[3].id);
    assert.equal(byPath('f.ts')[0].id, byPath('f.ts')[1].id);
    assert.equal(byPath('k.ts')[1].id, byPath('k.ts')[2].id);
    assert.notEqual(byPath('k.ts')[0].structuralHash, byPath('l.ts')[0].structuralHash);
    assert.equal(byPath('k.ts')[1].structuralHash, byPath('l.ts')[1].structuralHash);
    rawSignatures.sort((a,b) => Buffer.compare(Buffer.from(a[0]), Buffer.from(b[0])));
  } else {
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
  }
  let report = '';
  for (const file of files) {
    report += 'file ' + JSON.stringify(relative(root,file.path)) + ' ' + file.hash + '\n';
    for (const fn of file.functions)
      report += 'anchor ' + fn.sourceRange.start.line + ' ' + JSON.stringify(fn.name) + ' ' + fn.id + '\n';
  }
  report += 'repo ' + buildRepoNode(files).hash + '\n';
  const finds = {};
  const queries = tsx ? ['Badge','Panel','Card','render','<anonymous>','Inline'] : heritage ? ['same','pick','map','echo'] : nested ? ['same','handler','<anonymous>','outer'] :
    ['same','value','alpha','<anonymous>','ignored'];
  for (const name of queries) {
    const hits = JSON.parse(execFileSync(process.execPath,
      [cli,'find',name,'--repo',root,'--json'],{cwd:root,encoding:'utf8'})).hits;
    finds[name] = hits.map(hit => [relative(root,hit.filePath),hit.startLine,hit.name,hit.signature,hit.anchor]);
    const expected = rawSignatures.filter(row => row[2] === name)
      .map(([path, point, symbol, signature, id]) => [path, point.line, symbol, signature, id]);
    assert.deepEqual(finds[name], expected);
    console.error('find',name,hits.length);
  }
  const golden = '[report]\n' + report + '[shapes]\n' + shapes.join('\n') +
    '\n[legacy]\n' + JSON.stringify({finds,rejected}, null, 2) + '\n' + registryOutput;
  console.error('shapes',shapes.length,'unsupported',rejected.length);
  if (process.argv.includes('--print')) process.stdout.write(golden);
  else assert.equal(golden, read(suite + '.golden'));
} finally { rmSync(root,{recursive:true,force:true}); }
