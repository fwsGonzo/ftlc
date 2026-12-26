"""Run with FTLC pointing to the fork's a64-macos compiler."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

shell = Path(__file__).resolve().parents[1] / 'tools/repl/repl.py'


def run(cells, errors=0):
    result = subprocess.run([sys.executable, shell], input=cells, text=True,
                            capture_output=True, timeout=60)
    assert result.returncode == int(bool(errors)), result
    assert result.stderr.count('state unchanged') == errors, result
    return result.stdout.splitlines()


out = run('''
int x = 3;
int f(int a) { return x*a; }
int g() { return f(2); }
g()
.status
int f(int a) { return missing; }
g()
int f(int a) { return x+a; }
g()
int x = bad;
g()
x += 4
.undo
g()
.status
''', errors=2)
assert out[0] == '6' and out[2:-1] == ['6', '5', '5', '7', '5'], out
assert out[1].split()[:2] == out[-1].split()[:2], out

out = run('''
class Meter {
public:
    int n;
    int tick() { return ++n; }
};
Meter a{7};
Meter b{2};
a.tick()
class Meter { public: int n; int tick() { return n+=10; } };
a.tick()
class Meter { public: int step=4; int n; int tick() { return n+=step; } };
a.tick()
b.tick()
class Meter { public: int n; int step; int tick() { return n+=step; } };
a.tick()
class Meter { public: int n; int tick() { return missing; } };
a.tick()
.watch b.tick()
b.n
.watch off
b.n
''', errors=1)
assert out == ['8', '18', '22', '6', '26', '30', 'b.tick() = 10', '6', 'b.tick() = 10', '6'], out

out = run('''
double xs[4] = {1,2,3,4};
for (double &v : xs) v *= 3;
double mean() { double s=0; for(double v:xs) s+=v; return s/4; }
mean()
int oversized[2000];
mean()
''', errors=1)
assert out == ['7.5', '7.5'], out

with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp) / 'data file.csv'
    with path.open('w') as f:
        print('amount', file=f)
        for i in range(1000000):
            print(i, file=f)
    out = run(f'.csv xs amount {path}\n' + '''
double rate=0.5;
double transform(double x){return rate*x;}
double total(){double t=0; for(double x:xs) t+=transform(x); return t;}
.watch total()
rate=1
double transform(double x){return x>499999 ? 1 : 0;}
.undo
.watch off
total()
''')
    assert out == ['total() = 249999750000', '1', 'total() = 499999500000',
                   'total() = 500000', 'total() = 499999500000', '499999500000'], out

out = run('int n=0\n.status\n' + ''.join(f'n+={i}\n' for i in range(1, 151)) + '.status\n')
assert out[1:-1] == [str(i*(i+1)//2) for i in range(1, 151)], out
first, last = [re.findall(r'\d+', line) for line in (out[0], out[-1])]
assert first[0] == last[0] and first[1] != last[1], out
print('PASS: rollback, method replacement, migration, watches, undo, arrays, million-row CSV, worker recycling')
