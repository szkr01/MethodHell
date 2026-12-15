#!/usr/bin/env python3
"""Check generated C with GCC AddressSanitizer and UndefinedBehaviorSanitizer."""
import os, pathlib, subprocess, sys, tempfile
root=pathlib.Path(__file__).resolve().parents[1]
hellc=pathlib.Path(sys.argv[1]).resolve()
env=dict(os.environ)
env.setdefault('ASAN_OPTIONS','detect_leaks=0')
with tempfile.TemporaryDirectory() as tmp:
    d=pathlib.Path(tmp)
    for name,sample in [('c','9 6\n1 4 1 4 2 1 3 5 6\n'),('e','7 8\n0 1 4\n0 2 6\n0 3 2\n1 3 5\n0 4 1\n0 4 3\n1 5 7\n0 6 7\n')]:
        src=d/(name+'.c');exe=d/name
        subprocess.run([hellc,'build',root/f'examples/abc478_{name}.hell','--emit-c','-o',src],check=True)
        subprocess.run([os.environ.get('CC','gcc'),'-std=c11','-O1','-g','-ffp-contract=off','-fsanitize=address,undefined','-fno-sanitize-recover=all','-fno-omit-frame-pointer',src,'-lm','-o',exe],check=True)
        out=subprocess.run([exe],input=sample,text=True,capture_output=True,env=env,check=True)
        assert out.stdout.startswith('Yes\n'),out.stdout
        if name=='e':
            n=200000
            data=f'{n} {n}\n'+''.join(f'1 {i} {i+1}\n' for i in range(1,n))+f'0 {n} {n}\n'
            out=subprocess.run([exe],input=data,text=True,capture_output=True,env=env,check=True)
            assert out.stdout.split()==['Yes']+[str(i) for i in range(1,n+1)]
    print('Generated C: ASan/UBSan C/E samples and E N=Q=200000 passed.')
