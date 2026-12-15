#!/usr/bin/env python3
"""Linux benchmark: identical algorithms, inputs and optimization level."""
import pathlib, random, os, statistics, subprocess, tempfile, time, sys
root=pathlib.Path(__file__).resolve().parents[1]
hellc=pathlib.Path(sys.argv[1]).resolve()
n=200000
rng=random.Random(478)
inputs={'c':f'{n} {n-1}\n'+' '.join(str(rng.randrange(1,n+1)) for _ in range(n))+'\n',
        'e':f'{n} {n}\n'+''.join(f'1 {i} {i+1}\n' for i in range(1,n))+f'0 {n} {n}\n'}
with tempfile.TemporaryDirectory() as temp:
    d=pathlib.Path(temp)
    measure=d/'measure'
    subprocess.run([os.environ.get('CXX','g++'),'-std=c++20','-O2',root/'tests/reference/measure.cpp','-o',measure],check=True)
    print('problem implementation compile_s median_run_s max_rss_KiB binary_bytes')
    for problem, data in inputs.items():
        outputs=[]
        for impl in ('hell','cpp'):
            exe=d/(problem+impl)
            args=[hellc,'build',root/f'examples/abc478_{problem}.hell','-o',exe] if impl=='hell' else [os.environ.get('CXX','g++'),'-std=c++20','-O2','-m64',root/f'tests/reference/{problem}.cpp','-o',exe]
            start=time.perf_counter();subprocess.run(args,check=True);compile_s=time.perf_counter()-start
            elapsed=[];rss=[]
            for _ in range(5):
                infile=d/'input';outfile=d/'output';infile.write_text(data)
                with infile.open('rb') as stdin, outfile.open('wb') as stdout:
                    p=subprocess.run([measure,exe],stdin=stdin,stdout=stdout,stderr=subprocess.PIPE,check=True)
                    secs,peak=p.stderr.decode().split()
                    elapsed.append(float(secs));rss.append(int(peak))
            outputs.append(outfile.read_text())
            print(problem,impl,f'{compile_s:.3f}',f'{statistics.median(elapsed):.3f}',max(rss),exe.stat().st_size,flush=True)
        assert outputs[0]==outputs[1],problem
