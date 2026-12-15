#!/usr/bin/env python3
"""End-to-end tests: compile Method Hell, execute native binaries, check outputs."""
import os
import pathlib
import random
import struct
import subprocess
import sys
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parents[1]
HELLC = pathlib.Path(sys.argv[1]).resolve()
WINDOWS = os.name == 'nt'
EXE = '.exe' if WINDOWS else ''
RNG = random.Random(478)


def call(args, data='', timeout=20):
    return subprocess.run([str(a) for a in args], input=data, text=True,
                          encoding='utf-8', errors='replace',
                          capture_output=True, timeout=timeout)


def ok(args, data='', timeout=20):
    p = call(args, data, timeout)
    assert p.returncode == 0, (args, p.returncode, p.stderr)
    return p.stdout


def native(source, target):
    ok([HELLC, 'build', source, '-o', target])
    with target.open('rb') as f:
        head = f.read(64)
        if WINDOWS:
            assert head[:2] == b'MZ'
            f.seek(struct.unpack_from('<I', head, 60)[0])
            assert f.read(6) == b'PE\x00\x00\x64\x86'
            f.seek(18, 1)
            assert f.read(2) == b'\x0b\x02'
        else:
            assert head[:5] == b'\x7fELF\x02' and head[18:20] == b'\x3e\x00'
    return target


POSITIVES = [
    ('hello', '"Hello World".print()', 'Hello World\n'),
    ('ints', 'Hell.stdin().ints().join(",").print()', '-12,0,23\n', ' -012\n0 +23 '),
    ('wrap', '9223372036854775807.add(1).print()', '-9223372036854775808\n'),
    ('wide', ' "170141183460469231731687303715884105727".parse("Int128").unwrap().add(1).print()', '-170141183460469231731687303715884105728\n'),
    ('uint', 'Hell.import("math").powMod(18446744073709551614,2,18446744073709551615).print()', '1\n'),
    ('divide', 'Hell.values(-7.div(3),-7.mod(3),-8.shr(2)).print()', '(-2, -1, -2)\n'),
    ('float', 'Hell.values(-1.5.add(2.5), 0.0.div(0.0), 1.0.div(0.0), -0.0).print()', '(1, NaN, Infinity, -0)\n'),
    ('bool', 'false.andThen(()=>Hell.panic("bad")).print()', 'false\n'),
    ('branches', 'true.ifElse(()=>3,()=>Hell.panic("bad")).print()', '3\n'),
    ('select', 'Hell.cell(0).let(c=>true.select(c.set(1).get(),c.set(2).get()).let(a=>Hell.values(a,c.get()).print()))', '(1, 2)\n'),
    ('nested', 'Hell.values(10,[20,30]).let((x,[y,z])=>x.add(y).add(z).print())', '60\n'),
    ('root-let', 'Hell.let((x,y)=>x.add(y).print(),3,4)', '7\n'),
    ('tuples', 'Hell.values(Hell.values(),Hell.values(1),Hell.values(1,"x")).print()', '((), (1,), (1, x))\n'),
    ('bytes', '"あ".bytes().print()', '[227, 129, 130]\n'),
    ('strings', 'Hell.values("".split(","),"a,,b,".split(","),"abc".slice(1,3).concat("d")," +001 ".int()).print()', '([], [a, , b, ], bcd, 1)\n'),
    ('parse', 'Hell.values(" -2 ".parse("Int"),"-1".parse("UInt"),"1e-2".parse("Float"),".5".parse("Float")).print()', '(Some(-2), None, Some(0.01), None)\n'),
    ('option', 'Hell.some(2).map(x=>x.mul(3)).match(x=>x.toString(),()=>"none").print()', '6\n'),
    ('result', 'Hell.err("Int","error").map(x=>x.add(3)).match(x=>x.toString(),e=>e).print()', 'error\n'),
    ('array', 'Hell.empty("Int").let(a=>a.reserve(8).push(3).push(4).swap(0,1).set(1,8).pop().let(p=>Hell.values(p,a.get(0),a.get(2),a.len()).print()))', '(Some(8), Some(4), None, 1)\n'),
    ('alias', 'Hell.empty("Int").let(a=>Hell.array(2,a).let(b=>Hell.range(0,128).forEach(i=>a.push(i)).let(_=>b.at(1).at(127).print())))', '127\n'),
    ('copy', 'Hell.empty("Array<Int>").let(parent=>Hell.value([1,2]).let(child=>parent.push(child.copy()).len()).let(_=>parent.print()))', '[[1, 2]]\n'),
    ('cell', 'Hell.cell(Hell.empty("Int")).let(c=>Hell.let(()=>c.set([1,2]).get().len()).let(_=>c.get().print()))', '[1, 2]\n'),
    ('array-callback', 'Hell.range(1,5).map(x=>x.mul(2)).filter(x=>x.gt(4)).fold(0,(s,x)=>s.add(x)).print()', '14\n'),
    ('find', 'Hell.values([1,2,3].any(x=>x.eq(2)),[1,2,3].all(x=>x.gt(0)),[1,2,3].find(x=>x.gt(1))).print()', '(true, true, Some(2))\n'),
    ('compare', 'Hell.value([1]).let(a=>Hell.values(a.eq(a),a.eq(a.copy()),a.equalsContent(a.copy())).print())', '(true, false, true)\n'),
    ('sort', 'Hell.import("collections").sortedBy([5,2,8,1],(a,b)=>a.gt(b)).print()', '[8, 5, 2, 1]\n'),
    ('bounds', 'Hell.value([1,2,2,4]).let(a=>Hell.values(Hell.import("collections").lowerBound(a,2),Hell.import("collections").upperBound(a,2)).print())', '(1, 3)\n'),
    ('math', 'Hell.values(Hell.import("math").gcd(0,0),Hell.import("math").lcm(12,18),Hell.import("math").sqrt(4.0)).print()', '(0, 36, 2)\n'),
    ('generate', 'Hell.generate(4,i=>i.mul(i)).print()', '[0, 1, 4, 9]\n'),
    ('while', 'Hell.value(1).while(x=>x.lt(10),x=>x.mul(2)).print()', '16\n'),
    ('factorial', 'Hell.value((self,n)=>n.le(1).ifElse(()=>1,()=>n.mul(self.call(n.sub(1))))).recursive(["Int"],"Int").let(f=>f.call(10).print())', '3628800\n'),
    ('named', 'Hell.module().function("square",["Int"],"Int",x=>x.mul(x)).run(()=>Hell.local().square(12).print())', '144\n'),
    ('generic', 'Hell.module().record("Pair<$X,$Y>",[["first","$X"],["second","$Y"]]).method("Pair<$X,$Y>","swap",[],"Pair<$Y,$X>",self=>Hell.new("Pair<$Y,$X>",self.second(),self.first())).run(()=>Hell.new("Pair<Int,String>",10,"x").swap().print())', 'Pair<String,Int>{first: x, second: 10}\n'),
    ('record-with', 'Hell.module().record("Point",[["x","Int"],["y","Int"]]).run(()=>Hell.new("Point",1,2).with("y",3).print())', 'Point{x: 1, y: 3}\n'),
    ('hof', 'Hell.module().function("twice",["Fn(Int)->Int","Int"],"Int",(f,x)=>f.call(f.call(x))).run(()=>Hell.value(7).let(k=>Hell.local().twice(x=>x.add(k),10).print()))', '24\n'),
    ('hof-rec', 'Hell.module().recursiveFunction("repeat",["Fn(Int)->Int","Int","Int"],"Int",(f,n,x)=>n.eq(0).ifElse(()=>x,()=>Hell.local().repeat(f,n.sub(1),f.call(x)))).run(()=>Hell.value(7).let(k=>Hell.local().repeat(x=>x.add(k),5,10).print()))', '45\n'),
    ('generic-hof', 'Hell.module().function("apply",["$T","Fn($T)->$U"],"$U",(x,f)=>f.call(x)).run(()=>Hell.local().apply(3,x=>x.toString()).print())', '3\n'),
    ('mutual', 'Hell.module().recursiveFunction("even",["Int"],"Bool",n=>n.eq(0).ifElse(()=>true,()=>Hell.local().odd(n.sub(1)))).recursiveFunction("odd",["Int"],"Bool",n=>n.eq(0).ifElse(()=>false,()=>Hell.local().even(n.sub(1)))).run(()=>Hell.local().even(10).print())', 'true\n'),
    ('recursive-method', 'Hell.module().record("Number",[["n","Int"]]).recursiveMethod("Number","fact",[],"Int",self=>self.n().le(1).ifElse(()=>1,()=>self.n().mul(self.with("n",self.n().sub(1)).fact()))).run(()=>Hell.new("Number",5).fact().print())', '120\n'),
    ('destination', 'Hell.value([1,2,3]).let(a=>a.map(x=>x.mul(2))).join(" ").print()', '2 4 6\n'),
    ('dp-knapsack', 'Hell.values([2,3,4],[3,4,5],Hell.array(6,0)).let((w,v,dp)=>Hell.range(0,3).forEach(i=>Hell.range(w.at(i),6).forEach(j=>5.sub(j).add(w.at(i)).let(k=>dp.set(k,dp.at(k).max(dp.at(k.sub(w.at(i))).add(v.at(i))))))).let(_=>dp.at(5).print()))', '7\n'),
    ('fenwick', 'Hell.module().function("add",["Array<Int>","Int","Int"],"Unit",(a,i,x)=>i.while(j=>j.lt(a.len()),j=>a.set(j,a.at(j).add(x)).let(_=>j.add(j.bitAnd(j.neg())))).let(_=>Hell.unit())).function("sum",["Array<Int>","Int"],"Int",(a,i)=>Hell.values(i,0).while(s=>s.at(0).gt(0),s=>s.at(0).let(j=>Hell.values(j.sub(j.bitAnd(j.neg())),s.at(1).add(a.at(j))))).at(1)).run(()=>Hell.array(6,0).let(a=>Hell.range(1,6).forEach(i=>Hell.local().add(a,i,i)).let(_=>Hell.local().sum(a,4).sub(Hell.local().sum(a,1)).print())))', '9\n'),
    ('string-search', 'Hell.value("ababa").let(s=>Hell.range(0,s.len().sub(2).add(1)).filter(i=>s.slice(i,i.add(2)).eq("ab")).len().print())', '2\n'),
    ('never-unused-callback', 'Hell.empty("Int").any(x=>Hell.panic("not executed")).print()', 'false\n'),
    ('typed-never-map', 'Hell.module().function("f",[],"Array<Int>",()=>Hell.empty("Int").map(x=>Hell.panic("bad"))).run(()=>Hell.local().f().print())', '[]\n'),
    ('evaluation-order', 'Hell.let(()=>1.print().let(_=>2.print()))', '1\n2\n'),
]
STATIC_ERRORS = [
    '1.add(true)', '[1,"a"]', 'Hell.value(x=>y=>x.add(y)).let(f=>f.call(1).call(2))',
    'Hell.value([1,2,3]).let(a=>a).print()',
    'Hell.empty("Array<Int>").let(parent=>Hell.value([1,2]).let(child=>parent.push(child).len()))',
    'Hell.import("math").let(m=>m.gcd(1,2))', 'Hell.panic("x").let(_=>1)',
    'Hell.values(1,2).let((x,x)=>x)', 'Hell.values(1).let(([])=>1)',
    'Hell.values(1).at(1)', 'Hell.values(1).at(0.add(0))', '[]',
    'Hell.module().function("bad",["Int"],"Int",x=>x.add(true)).run(()=>0)',
    'Hell.module().record("Bad<$T>",[["self","Array<Bad<$T>>"]]).run(()=>0)',
    'Hell.module().function("f",["Int"],"Int",x=>Hell.local().f(x)).run(()=>Hell.local().f(1))',
    'Hell.module().recursiveFunction("f",["Array<Int>"],"Array<Int>",a=>a).run(()=>0)',
    'Hell.module().record("Secret",[["x","Int"]]).function("f",["Secret"],"Int",s=>s.x()).export("f").run(()=>0)',
    'Hell.module().record("Array",[]).run(()=>0)',
    'Hell.module().record("X",[["with","Int"]]).run(()=>0)',
]
RUNTIME_ERRORS = [
    '[1].get(-1)', '[1].any(x=>Hell.panic("bad"))', '[1].filter(x=>Hell.panic("bad"))', 'Hell.while(()=>Hell.panic("bad"),()=>Hell.unit())', '[1].at(-1)', '[1].at(1)', 'Hell.none("Int").unwrap()', '1.div(0)',
    '-9223372036854775808.div(-1)', '-9223372036854775808.abs()', '1.shl(64)',
    '(-1).as("UInt")', 'Hell.array(-1,0)', 'Hell.empty("Int").reserve(-1)',
    '"a".split("")', '"x".int()', '"x".at(1)', '[1].slice(1,0)',
    'Hell.value([1]).let(a=>a.forEach(x=>a.push(x)))',
    'Hell.value([1]).let(a=>a.forEach(x=>a.reserve(5)))',
    'Hell.value([1]).let(a=>a.forEach(x=>a.pop()))',
    '[1].let(([x,y])=>x.add(y))', 'Hell.panic("expected")',
]


def check_e(program, n, edges, possible=None):
    if possible is None:
        reachable = [[False]*n for _ in range(n)]
        for i in range(n):
            reachable[i][i] = True
        for t,u,v in edges:
            reachable[u-1][v-1] = True
        for k in range(n):
            for i in range(n):
                if reachable[i][k]:
                    for j in range(n):
                        reachable[i][j] |= reachable[k][j]
        possible = not any(t and reachable[v-1][u-1] for t,u,v in edges)
    inp = f'{n} {len(edges)}\n' + ''.join(f'{t} {u} {v}\n' for t,u,v in edges)
    output = ok([program], inp).split()
    assert output and output[0] == ('Yes' if possible else 'No'), (n, edges[:30], output[:30])
    if possible:
        a = list(map(int, output[1:]))
        assert len(a) == n and all(1 <= x <= n for x in a)
        assert all(a[u-1]+t <= a[v-1] for t,u,v in edges), (n, edges[:30], a[:30])
    else:
        assert len(output) == 1


def main():
    started = time.monotonic()
    with tempfile.TemporaryDirectory() as tmp:
        d = pathlib.Path(tmp)
        for name, source, expected, *inp in POSITIVES:
            path = d / (name+'.hell')
            path.write_text(source, encoding='utf-8')
            exe = native(path, d / (name+EXE))
            assert (got := ok([exe], *inp)) == expected, (name, got, expected)
        for i, source in enumerate(STATIC_ERRORS):
            path = d / f'bad-{i}.hell'
            path.write_text(source, encoding='utf-8')
            p = call([HELLC, 'check', path])
            assert p.returncode != 0, ('unexpected static acceptance', source)
        for i, source in enumerate(RUNTIME_ERRORS):
            path = d / f'panic-{i}.hell'
            path.write_text(source, encoding='utf-8')
            exe = native(path, d / (f'panic-{i}'+EXE))
            assert call([exe]).returncode != 0, ('missing runtime error', source)
        # A type-only dependency plus a separate imported function.
        (d/'lib.hell').write_text('Hell.module().record("R",[["v","Int"]]).export("R").function("get",["R"],"Int",r=>r.v()).export("get")', encoding='utf-8')
        path = d/'modules.hell'
        path.write_text('Hell.module().function("read",["lib.R"],"Int",r=>Hell.import("lib").get(r)).run(()=>Hell.local().read(Hell.new("lib.R",9)).print())', encoding='utf-8')
        assert ok([native(path,d/('modules'+EXE))]) == '9\n'
        path.write_text('Hell.module().function("read",["lib.R"],"Int",r=>r.v()).run(()=>Hell.local().read(Hell.new("lib.R",9)).print())', encoding='utf-8')
        assert ok([native(path,d/('type-only'+EXE))]) == '9\n'
        # Self-contained C, independent of hellc after translation.
        c = d/'sum.c'
        ok([HELLC,'build',ROOT/'examples/sum.hell','--emit-c','-o',c])
        exe = d/('generated'+EXE)
        ok([os.environ.get('CC','gcc'),'-std=c11','-O2','-m64',c,'-lm','-o',exe])
        assert ok([exe],'123 456\n') == '579\n'
        assert ok([HELLC,'run',ROOT/'examples/hello.hell']) == 'Hello World\n'
        print(f'Language: {len(POSITIVES)} positive, {len(STATIC_ERRORS)} static errors, {len(RUNTIME_ERRORS)} runtime errors; modules and CLI passed.', flush=True)
        cprog = native(ROOT/'examples/abc478_c.hell', d/('c'+EXE))
        eprog = native(ROOT/'examples/abc478_e.hell', d/('e'+EXE))
        csamples = [(9,6,[1,4,1,4,2,1,3,5,6]),(3,1,[3,2,1]),(30,25,[1,2,2,22,14,10,14,10,18,5,15,8,17,22,10,17,11,25,13,16,9,19,26,7,11,12,23,3,30,30])]
        for n,k,a in csamples+[(n:=RNG.randint(2,12),RNG.randrange(1,n),[RNG.randint(1,n) for _ in range(n)]) for _ in range(300)]:
            expected = any(a[:i]+sorted(a[i:i+k])+a[i+k:]==sorted(a) for i in range(n-k+1))
            assert ok([cprog],f'{n} {k}\n'+' '.join(map(str,a))+'\n').strip()==('Yes' if expected else 'No'), (n,k,a)
        check_e(eprog,7,[(0,1,4),(0,2,6),(0,3,2),(1,3,5),(0,4,1),(0,4,3),(1,5,7),(0,6,7)],True)
        check_e(eprog,1,[(1,1,1)],False)
        check_e(eprog,15,[(0,9,8),(1,6,1),(0,6,8),(0,11,1),(0,4,2),(1,11,12),(0,4,14),(1,10,1),(0,12,12),(1,7,12),(1,13,1),(1,5,9),(1,10,14),(1,14,1),(1,8,12),(0,10,12),(1,4,15),(1,3,9),(0,5,14),(0,10,2)],True)
        for _ in range(300):
            n = RNG.randint(1,12)
            check_e(eprog,n,[(RNG.randrange(2),RNG.randint(1,n),RNG.randint(1,n)) for _ in range(RNG.randint(1,30))])
        n=200_000
        assert ok([cprog],f'{n} {n-1}\n'+' '.join(map(str,range(n,0,-1)))+'\n')=='No\n'
        assert ok([cprog],f'{n} 1\n'+' '.join(map(str,range(1,n+1)))+'\n')=='Yes\n'
        chain=[(1,i,i+1) for i in range(1,n)]
        check_e(eprog,n,chain+[(0,n,n)],True)
        check_e(eprog,n,chain+[(0,n,1)],False)
        print(f'ABC478 C/E: 6 samples, 600 randomized cases, four N=200000 cases passed. Total {time.monotonic()-started:.2f}s.',flush=True)


if __name__ == '__main__':
    main()
