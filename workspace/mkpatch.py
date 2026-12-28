# Makes repo/patches/0005 = the difference between xnu/base4 and xnu/work, and tries it out on the files it changes.
import os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.abspath(__file__)); X = os.path.join(H, 'xnu'); P = os.path.join(H, 'repo/patches/0005-ram-disk-boot.patch')
def tree(d):
    out, todo = {}, [d]
    while todo:
        q = todo.pop()
        for e in os.scandir(q):
            if e.is_dir(follow_symlinks=False): todo.append(e.path)
            else: out[os.path.relpath(e.path, d).replace(os.sep, '/')] = e.stat(follow_symlinks=False).st_size
    return out
os.chdir(X); A, B = tree('base4'), tree('work')
read = lambda p: open(p, 'rb').read() if os.path.exists(p) else None
def differs(f): return A.get(f) != B.get(f) or read('base4/' + f) != read('work/' + f)
with ThreadPoolExecutor(16) as ex:
    names = sorted(set(A) | set(B)); F = [f for f, d in zip(names, ex.map(differs, names)) if d]
    def one(f):
        r = subprocess.run(['diff', '-uN', 'base4/' + f, 'work/' + f], capture_output=True); assert r.returncode == 1, (f, r.stderr)
        return re.sub(rb'^(---|\+\+\+) (base4|work)/([^\t\n]+)\t[^\n]*', rb'\1 \2/\3', r.stdout, count=0, flags=re.M)
    T = b''.join(ex.map(one, F))
shutil.rmtree('chk', ignore_errors=True)
for f in F:
    if f in A: os.makedirs(os.path.dirname('chk/' + f), exist_ok=True); shutil.copy2('base4/' + f, 'chk/' + f)
os.makedirs('chk', exist_ok=True); open('0005.new', 'wb').write(T)
r = subprocess.run(['patch', '-s', '-p1', '-i', '../0005.new'], cwd='chk'); bad = [f for f in F if read('chk/' + f) != read('work/' + f)]
shutil.rmtree('chk', ignore_errors=True)
if r.returncode or bad or not F: print('differs:', bad); sys.exit(1)
os.replace('0005.new', P); print(len(F), 'files'); print('patch ok')
