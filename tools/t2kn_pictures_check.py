"""t2kn_pictures_check.py - Frogacuda's native T2K pictures are unchanged by our edits to his game code.

Extracts his game sources as received (branch frog-t2k-v2, commit fd5085a: his version 2) into logs/frog_ref,
builds t2kn_pictures_ref against them and t2kn_pictures_test against ours, plays the same scripted game in both
(Original: his version 2 draws Enhanced on the GPU only) and requires every picture's hash to match.
Run after any change under src/t2k_runtime/game:   python -I tools/t2kn_pictures_check.py [seconds=300]
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REF_COMMIT = 'fd5085a'
REF = os.path.join(ROOT, 'logs', 'frog_ref')
GAME = 'src/t2k_runtime/game'
CART = os.path.join(ROOT, 'Tempest 2000 (1994).jag')


def main():
    seconds = sys.argv[1] if len(sys.argv) > 1 else '300'
    if not os.path.exists(CART):
        print('SKIP: no cartridge'); return 0
    os.makedirs(REF, exist_ok=True)
    archive = subprocess.run(['git', '-C', ROOT, 'archive', REF_COMMIT, GAME], capture_output=True, check=True).stdout
    subprocess.run(['tar', '-x', '-C', REF], input=archive, check=True)
    ref_dir = os.path.join(REF, GAME).replace('\\', '/')
    vs = os.path.join(os.environ['ProgramFiles'], 'Microsoft Visual Studio', '18', 'Community')
    llvm = os.path.join(vs, 'VC', 'Tools', 'Llvm', 'x64', 'bin')
    build = os.path.join(ROOT, 'build')
    bat = os.path.join(REF, 'build_ref.bat')
    with open(bat, 'w') as f:
        f.write('@echo off\r\ncall "%s" >nul 2>&1\r\nset "PATH=%s;%%PATH%%"\r\n' %
                (os.path.join(vs, 'VC', 'Auxiliary', 'Build', 'vcvars64.bat'), llvm))
        f.write('cmake -S "%s" -B "%s" -DT2KN_REFERENCE=%s >nul || exit /b 1\r\n' % (ROOT, build, ref_dir))
        f.write('cmake --build "%s" --target t2kn_pictures_test t2kn_pictures_ref\r\n' % build)
    r = subprocess.run(['cmd', '/c', bat], capture_output=True, text=True)
    if r.returncode:
        print(r.stdout[-3000:], r.stderr[-3000:]); return 1
    failed = 0
    for mode in ('original',):
        out = {}
        for which in ('test', 'ref'):
            exe = os.path.join(build, 't2kn_pictures_%s.exe' % which)
            out[which] = subprocess.run([exe, CART, mode, seconds], capture_output=True, text=True,
                                        check=True).stdout.splitlines()
        a, b = out['test'], out['ref']
        first = next((i for i, (x, y) in enumerate(zip(a, b)) if x != y), None)
        if first is None and len(a) == len(b):
            print('ok   %s: %d pictures identical (%s s of game)' % (mode, len(a), seconds))
        else:
            failed += 1
            print('FAIL %s: ours %d pictures, his %d; first difference at %s' %
                  (mode, len(a), len(b), first if first is not None else min(len(a), len(b))))
            if first is not None:
                print('  ours: %s\n  his:  %s' % (a[first], b[first]))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
