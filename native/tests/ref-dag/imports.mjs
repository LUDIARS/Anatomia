import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {analyze, langFor} from '../../../dist/core.js';
import {buildRepoNode} from '../../../dist/dag/merkle.js';
import {parse} from '../../../dist/dag/parser.js';
import {extractFunctions} from '../../../dist/dag/extract.js';
import {normalize} from '../../../dist/dag/normalize.js';
import {assignAnchorId} from '../../../dist/dag/hash.js';

const read = file => readFileSync(new URL(file, import.meta.url), 'utf8');
const cli = fileURLToPath(new URL('../../../bin/anatomia.mjs', import.meta.url));
const patterns = ['defaults','rests','compounds','constraints','branches','strings','throws','templates','members','regexes','records','values','literals','constructors','loops','flow'].find(name => process.argv.includes('--'+name));
const arrays = process.argv.includes('--arrays');
const objects = process.argv.includes('--objects');
const aliases = objects || process.argv.includes('--aliases');
const parameters = patterns || arrays || aliases || process.argv.includes('--parameters');
const attributes = process.argv.includes('--attributes');
const suite = patterns ?? (arrays ? 'arrays' : objects ? 'objects' : aliases ? 'aliases' : parameters ? 'parameters' : attributes ? 'attributes' : 'imports');
const queries = patterns || arrays || aliases ? {crlf:['pick'],comments:['pick'],callback:['bad','<anonymous>'],view:['View']} :
  parameters ? {lines:['pick'],crlf:['pick'],nested:['outer','<anonymous>'],tsx:['bad']} :
  attributes ? {attr:['bad','title'],callback:['View','<anonymous>']} :
  {alias:['run','use','original'],tsx:['bad','X']};
const promoted = arrays ? {previous:'parameters'} : objects ? {previous:'parameters',previousAlias:'aliases',callback:'aliases'} :
  aliases ? {previous:'parameters',callback:'parameters'} : {arrow:'methods',nested:'nested',tsx:'tsx'};
const rawSignatures = new Map();
const previous = JSON.parse(read('tsx.golden').split('[legacy]\n')[1]).rejected;
const results = new Map(), rejected = [];
let golden = '';
for (const row of read(suite + '.data').trimEnd().split('\n')) {
  const [key,path,...source] = row.split('|');
  const raw = source.join('|');
  const code = JSON.parse('"' + raw.replaceAll('"','\\"') + '"');
  const tree = await parse(code, langFor(path));
  const shapes = [];
  try {
    const ids = extractFunctions(tree,code,path).map(f => {
      const body = normalize(f.bodyAst);
      const id = assignAnchorId(f,body,path);
      shapes.push([path,f.sourceRange.start.line,f.name,f.sourceRange.start.column,
        parameters ? Buffer.from(f.signature).toString('hex') : f.signature,
        f.signatureShape,body,f.structuralHash,id].join('\t'));
      return id;
    });
    if (['reject','aliases','objects'].includes(key)) {
      rejected.push([path,tree.rootNode.hasError,ids]);
      continue;
    }
    assert.equal(tree.rootNode.hasError,false,key);
    if (parameters) {
      rawSignatures.set(key,shapes.map(line => line.split('\t')[4]));
      const prior = patterns ? key.split('_')[0] : promoted[key];
      if (patterns ? key.includes('_') : prior) {
        const old = JSON.parse(read(prior+'.golden').split('[legacy]\n').at(-1).split('\n[bases]')[0]);
        assert.deepEqual(ids,(Array.isArray(old) ? old : old.rejected).find(r => r[0] === path)[2]);
      }
    } else if (key === 'tsx' || key === 'attr') assert.deepEqual(ids,previous.find(r => r[0] === path)[2]);
  } finally { tree.delete(); }

  // A fresh root per variant keeps paths identical without reusing cached analysis.
  const root = mkdtempSync(join(tmpdir(),'anatomia-' + suite + '-'));
  try {
    writeFileSync(join(root,path),code);
    const {files} = await analyze(root,{quiet:true,scope:{domains:false}});
    assert.equal(files.length,1);
    const [file] = files;
    const hash = buildRepoNode(files).hash;
    const ids = file.functions.map(f => f.id);
    assert.deepEqual(ids,shapes.map(line => line.split('\t').at(-1)));
    assert(!results.has(key));
    results.set(key,[ids,file.hash,hash]);
    golden += '[' + key + ']\n';
    for (const shape of shapes) golden += shape + '\n';
    golden += 'file ' + JSON.stringify(path) + ' ' + file.hash + '\n';
    for (const f of file.functions)
      golden += 'anchor ' + f.sourceRange.start.line + ' ' + JSON.stringify(f.name) + ' ' + f.id + '\n';
    golden += 'repo ' + hash + '\n';
    if (queries[key]) {
      for (const name of queries[key]) {
        const {hits} = JSON.parse(execFileSync(process.execPath,
          [cli,'find',name,'--repo',root,'--json'],{cwd:root,encoding:'utf8'}));
        assert.deepEqual(hits.map(h=>[h.name,h.startLine,h.signature,h.anchor]),
          file.functions.filter(f=>f.name===name).map(f=>[f.name,f.sourceRange.start.line,f.signature,f.id]));
        console.error('find',name,hits.length);
      }
    }
  } finally { rmSync(root,{recursive:true,force:true}); }
}
if (patterns === 'flow') {
  for (const key of ['comments','crlf','rename']) assert.deepEqual(results.get(key),results.get('base'),key);
  const variants = ['base','plain','edit','stmt','guard','argument','receiver','skip','block','both','order'];
  for (const i of [0,1,2])
    assert.equal(new Set(variants.map(key => JSON.stringify(results.get(key)[i]))).size,variants.length);
} else if (patterns === 'loops') {
  for (const key of ['comments','crlf','rename']) {
    assert.notDeepEqual(rawSignatures.get(key),rawSignatures.get('base'));
    assert.deepEqual(results.get(key),results.get('base'),key);
  }
  const variants = ['base','binding','number','plain','braces','identifier','other','empty','string','word'];
  for (const i of [0,1,2])
    assert.equal(new Set(variants.map(key => JSON.stringify(results.get(key)[i]))).size,variants.length);
} else if (patterns === 'constructors') {
  for (const key of ['comments','rename']) assert.deepEqual(results.get(key),results.get('base'),key);
  const variants = ['base','crlf','name','input','call','typed','order','prop'];
  for (const i of [0,1,2])
    assert.equal(new Set(variants.map(key => JSON.stringify(results.get(key)[i]))).size,variants.length);
} else if (patterns === 'literals') {
  for (const key of ['comments','crlf','rename']) {
    assert.notDeepEqual(rawSignatures.get(key),rawSignatures.get('base'));
    assert.deepEqual(results.get(key),results.get('base'),key);
  }
  const variants = ['base','missing','plain','type','builtin','return','both','changed','previous'];
  for (const i of [0,1,2])
    assert.equal(new Set(variants.map(key => JSON.stringify(results.get(key)[i]))).size,variants.length);
  assert.equal(new Set(results.get('two')[0]).size,2);
} else if (patterns === 'values') {
  for (const key of ['other','comments','crlf']) assert.deepEqual(results.get(key),results.get('base'));
  assert.deepEqual(results.get('index'),results.get('key'));
  assert.deepEqual(results.get('combined'),results.get('rename'));
  const variants = ['base','reverse','template','null','arrays','index','single','param',
                    'binary','number','equal','different','left','combined'];
  for (const i of [0,1,2])
    assert.equal(new Set(variants.map(key => JSON.stringify(results.get(key)[i]))).size,variants.length);
  assert.equal(results.get('callback')[0].length,2);
} else if (patterns === 'records') {
  for (const key of ['keys','comments','crlf']) assert.deepEqual(results.get(key),results.get('base'));
  for (const [a,b] of [['short','shortOther'],['string','stringOther'],['local','rename']])
    assert.deepEqual(results.get(a),results.get(b));
  const variants = ['base','order','comma','empty','short','explicit','mixed','string','single','truth','falsy'];
  for (const i of [0,1,2])
    assert.equal(new Set(variants.map(key => JSON.stringify(results.get(key)[i]))).size,variants.length);
  assert.equal(results.get('callback')[0].length,2);
} else if (patterns === 'regexes') {
  for (const key of ['other','comments','crlf','escaped','class'])
    assert.deepEqual(results.get(key),results.get('base'),key);
  assert.deepEqual(results.get('flag'),results.get('global'));
  const variants = ['base','flag','second','argument','reverse','division','pair'];
  for (const i of [0,1,2])
    assert.equal(new Set(variants.map(key => JSON.stringify(results.get(key)[i]))).size,variants.length);
  assert.equal(results.get('callback')[0].length,2);
} else if (patterns === 'members') {
  for (const key of ['other','comments','crlf']) assert.deepEqual(results.get(key),results.get('base'));
  assert.deepEqual(results.get('local'),results.get('rename'));
  const variants = ['base','identifier','second','free','two','three','four','pair','reverse'];
  for (const i of [0,1,2])
    assert.equal(new Set(variants.map(key => JSON.stringify(results.get(key)[i]))).size,variants.length);
  assert.equal(results.get('callback')[0].length,2);
} else if (patterns === 'templates') {
  for (const key of ['comments','crlf']) assert.deepEqual(results.get(key),results.get('base'));
  assert.deepEqual(results.get('local'),results.get('rename'));
  const variants = ['base','second','free','pair','reverse','adjacent','tail','plain','empty','quote'];
  for (const i of [0,1,2])
    assert.equal(new Set(variants.map(key => JSON.stringify(results.get(key)[i]))).size,variants.length);
  assert.equal(results.get('callback')[0].length,2);
} else if (patterns === 'throws') {
  for (const key of ['other','comments','crlf'])
    assert.deepEqual(results.get(key),results.get('base'),key);
  for (const [a,b] of [['comma','commaLines'],['join','joinComments'],['value','rename']])
    assert.deepEqual(results.get(a),results.get(b));
  const variants = ['base','comma','join','joinFour','single','empty','noSemi','value','free',
                    'literal','return','arm','block','alternative','local'];
  for (const i of [0,1,2])
    assert.equal(new Set(variants.map(key => JSON.stringify(results.get(key)[i]))).size,variants.length);
  assert.equal(results.get('callback')[0].length,2);
} else if (patterns === 'strings') {
  for (const key of ['other','unicode','space','punct','crlf'])
    assert.deepEqual(results.get(key),results.get('base'),key);
  for (const [a,b] of [['single','singleOther'],['compare','compareOther'],['local','localRename']])
    assert.deepEqual(results.get(a),results.get(b));
  const variants = ['base','single','empty','emptySingle','compare','operator','reverse',
                    'concat','first','call','swap','array','local'];
  for (const i of [0,1,2])
    assert.equal(new Set(variants.map(key => JSON.stringify(results.get(key)[i]))).size,variants.length);
  assert.equal(results.get('callback')[0].length,2);
  const old = read('typescript.golden').split('[reject]\n')[1].trim().split('\n').map(s => JSON.parse(s));
  assert.deepEqual(results.get('old')[0],old.find(([path]) => path === 'string.ts')[2]);
} else if (patterns === 'branches') {
  for (const key of ['crlf','comments','rename','number'])
    assert.deepEqual(results.get(key),results.get('base'),key);
  assert.deepEqual(results.get('locals'),results.get('localRename'));
  assert.notDeepEqual(rawSignatures.get('rename'),rawSignatures.get('base'));
  const variants = ['base','reverse','operator','braces','alternative','blocks','chain','nested',
                    'nearest','nearestBlock','double','true','false','empty','assign','logic'];
  for (const i of [0,1,2])
    assert.equal(new Set(variants.map(key => JSON.stringify(results.get(key)[i]))).size,variants.length);
  assert.equal(results.get('callback')[0].length,2);
  assert.equal(results.get('sameName')[0].length,3);
} else if (patterns === 'compounds' || patterns === 'constraints') {
  const variants = new Set(results.keys());
  if (patterns === 'constraints') {
    // Class constraints are not part of the extracted method signature.
    for (const key of ['classReverse','classSimple','classAnd']) {
      assert.deepEqual(rawSignatures.get(key),rawSignatures.get('compounds_class'));
      assert.deepEqual(results.get(key),results.get('compounds_class'));
      variants.delete(key);
    }
  }
  for (const key of ['crlf','comments','lines','andLines']) {
    const reference = key === 'andLines' ? 'intersection' : 'base';
    assert.notDeepEqual(rawSignatures.get(key),rawSignatures.get(reference));
    assert.deepEqual(results.get(key),results.get(reference));
    variants.delete(key);
  }
  for (const i of [0,1,2])
    assert.equal(new Set([...variants].map(key => JSON.stringify(results.get(key)[i]))).size,variants.size);
  assert.equal(results.get('callback')[0].length,2);
} else if (patterns) {
  assert.notDeepEqual(rawSignatures.get('crlf'),rawSignatures.get('base'));
  assert.deepEqual(results.get('crlf'),results.get('base'));
  const variants = [...results].filter(([key]) => /^(base|case[0-9]+|typed)$/.test(key));
  for (const i of [0,1,2])
    assert.equal(new Set(variants.map(([,value]) => JSON.stringify(value[i]))).size,variants.length);
  assert.equal(results.get('callback')[0].length,2);
} else if (arrays) {
  for (const key of ['lines','crlf','comments','plain']) {
    assert.notDeepEqual(rawSignatures.get(key),rawSignatures.get('base'),key);
    assert.deepEqual(results.get(key),results.get('base'),key);
  }
  for (const keys of [['base','full','leading','trailing','tailhole','twoholes','order',
                       'rename','body','type','object'],['empty','one','two']]) {
    for (const i of [0,1,2])
      assert.equal(new Set(keys.map(key => JSON.stringify(results.get(key)[i]))).size,keys.length);
  }
  assert.deepEqual(rawSignatures.get('body'),rawSignatures.get('base'));
  assert.equal(results.get('callback')[0].length,2);
} else if (aliases) {
  for (const key of ['lines','crlf','comments','plain']) {
    assert.notDeepEqual(rawSignatures.get(key),rawSignatures.get('base'),key);
    assert.deepEqual(results.get(key),results.get('base'),key);
  }
  const changes = objects ? ['order','outerorder','key','outer','rename','body','trailing','flat'] :
    ['order','key','rename','binding','body','trailing'];
  const comparisons = changes.map(key => ['base',key]);
  if (!objects) comparisons.push(['two','reverse'],['two','samekey'],['shorthand','explicit']);
  for (const [a,b] of comparisons)
    for (const i of [0,1,2]) assert.notDeepEqual(results.get(a)[i],results.get(b)[i],b);
  assert.deepEqual(rawSignatures.get('body'),rawSignatures.get('base'));
  assert.equal(results.get('callback')[0].length,2);
} else if (parameters) {
  for (const [a,b] of [['base','lines'],['lines','crlf'],['base','comments'],
      ['base','rename'],['plain','plainlines']]) {
    assert.notDeepEqual(rawSignatures.get(a),rawSignatures.get(b),b);
    assert.deepEqual(results.get(a),results.get(b),b);
  }
  for (const key of ['order','property','annotation','trailing','patterncomma','callcomma','callorder'])
    for (const i of [0,1,2]) assert.notDeepEqual(results.get(key)[i],results.get('base')[i],key);
  assert.equal(results.get('nested')[0].length,2);
  assert.equal(results.get('chain')[0].length,2);
} else if (attributes) {
  for (const key of ['value','name','unicode','spaces','line','slash'])
    assert.deepEqual(results.get(key),results.get('attr'),key);
  for (const [a,b] of [['single','attr'],['empty','attr'],['empty_single','empty'],
      ['absent','attr'],['boolean','attr'],['two','attr'],['reverse','two']])
    for (const i of [0,1,2]) assert.notDeepEqual(results.get(a)[i],results.get(b)[i],a);
  assert.equal(results.get('callback')[0].length,2);
  assert.deepEqual(results.get('inline')[0],[]);
} else {
  for (const key of ['side','default','named','alias','namespace','combined','combined_ns',
    'type','type_default','type_ns','comments','multiple','move'])
    assert.deepEqual(results.get(key),results.get('base'),key);
  for (const i of [0,1,2]) assert.notDeepEqual(results.get('change')[i],results.get('base')[i]);
  assert.deepEqual(results.get('only'),results.get('empty'));
  assert.deepEqual(results.get('only')[0],[]);
  assert.deepEqual(results.get('tsx'),results.get('tsx_base'));
  assert.equal(results.get('two')[0].length,2);
}
golden += '[legacy]\n' + JSON.stringify(rejected,null,2) + '\n';
console.error(results.size,'variants',rejected.length,'rejections');
if (process.argv.includes('--print')) process.stdout.write(golden);
else assert.equal(golden,read(suite + '.golden'));
