import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {run} from '../site/engine.mjs';

const {sections, examples, libraries} = JSON.parse(readFileSync(new URL('../build/site/content.json', import.meta.url), 'utf8'));
assert.equal(sections.length, 15);
assert.equal(Object.keys(libraries).length, 2);
const normal = examples.filter(x => x.kind === 'example');
assert.equal(normal.length, 24);
for (const e of normal) {
    const result = run(e.source, e.input, libraries);
    assert.equal(result.ok, true, e.path + ': ' + result.error);
    assert.equal(result.output, e.output, e.path);
}
const runtimeErrors = examples.filter(x => x.kind === 'runtime');
assert.equal(runtimeErrors.length, 5);
for (const e of runtimeErrors) assert.equal(run(e.source, e.input, libraries).ok, false, e.path);
assert.equal(examples.filter(x => x.kind === 'compile').length, 12);
const c = examples.find(x => x.id === 'abc478_c');
assert.equal(run(c.source, c.input, libraries).output, 'Yes\n');
assert.equal(run(c.source, '3 1\n3 2 1\n', libraries).output, 'No\n');
assert.equal(run(c.source, '30 25\n1 2 2 22 14 10 14 10 18 5 15 8 17 22 10 17 11 25 13 16 9 19 26 7 11 12 23 3 30 30\n', libraries).output, 'Yes\n');
const e = examples.find(x => x.id === 'abc478_e');
for (const input of [e.input, '15 20\n0 9 8\n1 6 1\n0 6 8\n0 11 1\n0 4 2\n1 11 12\n0 4 14\n1 10 1\n0 12 12\n1 7 12\n1 13 1\n1 5 9\n1 10 14\n1 14 1\n1 8 12\n0 10 12\n1 4 15\n1 3 9\n0 5 14\n0 10 2\n']) {
    const result = run(e.source, input, libraries);
    assert.equal(result.ok, true, result.error);
    const [yes, ...values] = result.output.trim().split(/\s+/);
    const [n, q, ...edges] = input.trim().split(/\s+/).map(Number);
    const a = values.map(Number);
    assert.equal(yes, 'Yes');
    assert.equal(a.length, n);
    assert(a.every(x => Number.isInteger(x) && x >= 1 && x <= n));
    for (let i = 0; i < q; i++) {
        const [t,u,v] = edges.slice(3*i, 3*i+3);
        assert(a[u-1] + t <= a[v-1]);
    }
}
assert.equal(run(e.source, '1 1\n1 1 1\n', libraries).output, 'No\n');
assert.equal(run('globalThis.alert("x")', '', libraries).ok, false);
assert.equal(run('Hell.value(1).notAMethod()', '', libraries).ok, false);
console.log('Site: 15 chapters, 24 reference programs, 5 runtime errors, 6 contest samples, 2 invalid programs passed.');

const {complete} = await import('../site/completion.mjs');
const suggest = (source, expected, back=0, cursor=source.length) => {
    const result = complete(source, cursor, libraries)[0];
    assert.equal(result?.suffix, expected, source);
    assert.equal(result?.back, back, source);
};
suggest('He', 'll');
suggest('Hell.st', 'din()');
suggest('Hell.stdin().ints().let(input => input.ma', 'p()', 1);
suggest('Hell.range(0,10).pr', 'int()');
suggest('Hell.value(1).ad', 'd()', 1);
suggest('Hell.import("math").gc', 'd()', 1);
suggest('Hell.import("collections").lowerB', 'ound()', 1);
suggest('Hell.module().recursiveF', 'unction()', 1);
suggest('Hell.module().function("square", ["Int"], "Int", n => n).run(() => Hell.local().sq', 'uare()', 1);
suggest('Hell.module().record("Point", [["x", "Int"], ["y", "Int"]]).run(() => Hell.new("Point", 1, 2).y', '()');
suggest('Hell.module().record("Point", [["x", "Int"]]).method("Point", "size", [], "Int", self => self.x()).run(() => Hell.new("Point", 1).si', 'ze()');
suggest('Hell.value(1).pr()', 'int', 0, 'Hell.value(1).pr'.length);
suggest('Hell.values(1, 2).let((alpha, beta) => al', 'pha');
for (const source of ['// Hell.st', '/* Hell.st', '"Hell.st', 'Hell.stdin().bogus', 'Hell.import("constructor").bogus']) assert.equal(complete(source, source.length, libraries).length, 0, source);
assert.equal(complete('Hell.stdin().in', 'Hell.stdin().in'.length, libraries).length, 2);
assert.equal(complete('Hell.stdin', 'Hell.st'.length, libraries).length, 0);
console.log('Completion: 20 namespace, type, binding, declaration, partial-token and suppression checks passed.');

const buildFile = name => readFileSync(new URL('../build/site/'+name, import.meta.url), 'utf8');
const version = buildFile('index.html').match(/app\.mjs\?v=([a-f0-9]{16})/)?.[1];
assert(version);
assert(buildFile('index.html').includes('style.css?v='+version));
assert(buildFile('index.html').includes('href="./icon.svg?v='+version+'"'));
assert(buildFile('index.html').includes('src="./icon.svg?v='+version+'"'));
assert.equal(buildFile('icon.svg'),readFileSync(new URL('../site/icon.svg',import.meta.url),'utf8'));
for (const name of ['completion.mjs','playground-tabs.mjs','worker.mjs','content.json']) assert(buildFile('app.mjs').includes(name+'?v='+version));
assert(buildFile('worker.mjs').includes('engine.mjs?v='+version));
console.log('Pages: all entrypoints and dependencies receive one deterministic cache key.');

const menuChoices = complete('Hell.stdin().in', 'Hell.stdin().in'.length, libraries);
assert.deepEqual(menuChoices.map(c=>[c.name,c.kind,c.arity]), [['int','method',0],['ints','method',0]]);
assert.equal(complete('He',2,libraries)[0].kind,'symbol');
assert.equal(complete('Hell.range(0,2).ma','Hell.range(0,2).ma'.length,libraries)[0].arity,1);
console.log('Completion menu: labels, method signatures and symbol metadata passed.');


const {ProgramTabs} = await import('../site/playground-tabs.mjs');
const programs = new ProgramTabs();
const first = programs.openExample(examples.find(x=>x.id==='12_io'));
first.source='my edited program';first.input='42';first.view={start:5,end:9};first.result={kind:'success',value:'42'};
const second = programs.newProgram();
assert.equal(second.source,'');assert.equal(second.input,'');assert.equal(second.name,'untitled-1.hell');
second.source='other edits';second.input='other input';
const sample = programs.openExample(c);
assert.equal(sample.name,'abc478_c.hell');
assert.deepEqual(programs.tabs,[first,second,sample]);
assert.equal(programs.openExample(examples.find(x=>x.id==='12_io')),first);
assert.equal(first.source,'my edited program');assert.equal(first.input,'42');assert.equal(first.result.value,'42');assert.deepEqual(first.view,{start:5,end:9});
const snippet = programs.openCode('snippet','stdin');
assert.deepEqual(programs.tabs,[first,snippet,second,sample]);
assert.equal(programs.active,snippet);
programs.close(second);assert.equal(programs.active,snippet);
programs.close(snippet);assert.equal(programs.active,sample);
programs.reset();assert.equal(sample.source,c.source);assert.equal(sample.input,c.input);
programs.close(sample);assert.equal(programs.active,first);
programs.close(first);assert.equal(programs.tabs.length,1);assert.equal(programs.active.name,'untitled-2.hell');assert.equal(programs.active.source,'');
console.log('Playground tabs: adjacent insertion, duplicate sample activation, independent draft/input/result/view, reset and close passed.');
