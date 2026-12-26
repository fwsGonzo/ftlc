#!/usr/bin/env python3
"""Interactive FTLC cells for trusted local C++ on Apple Silicon."""
from array import array as doubles
import copy
import csv
import ctypes as c
import functools
import os
from pathlib import Path
import platform
import re
import subprocess
import sys
import tempfile
import time

NAME = r'[A-Za-z_]\w*'
NUMBER = r'(?:bool|char|short|int|long|float|double|long long|unsigned(?: int| long)?)'
SLOT = 4096


class Compiler:
    def __init__(self, directory):
        self.src = directory / 'cell.cpp'
        self.out = directory / 'cell.bin'
        self.process = None
        self.requests = 0
        lib = directory / 'jit.dylib'
        subprocess.run(['clang', '-dynamiclib', Path(__file__).with_name('jit.c'), '-o', lib], check=True)
        self.evaluate = c.CDLL(str(lib)).evaluate
        self.evaluate.argtypes = [c.c_char_p, c.c_size_t, c.c_void_p, c.POINTER(c.c_double)]

    def close(self):
        if self.process:
            self.process.stdin.close()
            self.process.wait()
            self.process.stdout.close()
            self.process = None

    @functools.lru_cache(maxsize=128)
    def compile(self, source):
        # Bound the lifetime of interned names and per-compiler allocations.
        if self.requests == 64:
            self.close()
        if not self.process:
            self.process = subprocess.Popen(
                [os.getenv('FTLC', 'ftlc'), '--repl-worker', self.src, self.out],
                stdin=subprocess.PIPE, stdout=subprocess.PIPE)
            self.requests = 0
        self.requests += 1
        self.src.write_text(source)
        try:
            self.process.stdin.write(b'\n')
            self.process.stdin.flush()
            status = self.process.stdout.readline()
        except BrokenPipeError:
            status = b''
        if status == b'ok\n':
            return self.out.read_bytes()
        if status != b'error\n':
            self.close()
            raise ValueError('compiler worker stopped, check FTLC or retry')
        raise ValueError('compilation failed')

    def run(self, source, data):
        code = self.compile(source)
        result = c.c_double()
        buf = (c.c_char * len(data)).from_buffer(data)
        if self.evaluate(code, len(code), buf, c.byref(result)):
            raise ValueError('could not map JIT code')
        return result.value


def fields(body):
    # Exclude inline methods, including nested blocks, before reading the schema.
    while '{' in body:
        body, count = re.subn(r'\{[^{}]*\}', '@', body)
        if not count:
            raise ValueError('unbalanced class body')
    body = re.sub(rf'{NAME}\s+{NAME}\s*\([^;@]*\)\s*(?:const\s*)?@', '', body)
    schema = {}
    for item in body.split(';'):
        if item.strip():
            match = re.fullmatch(rf'\s*({NUMBER})\s+({NAME})(?:\s*=.*)?\s*', item, re.S)
            if not match:
                raise ValueError('expected one public numeric field per declaration')
            schema[match[2]] = match[1]
    return schema


class Session:
    def __init__(self):
        self.types = {}
        self.funcs = {}
        self.vars = {}
        self.data = bytearray()

    def bind(self, name, typ, extent, data):
        offset = 0
        for var, (_, _, size) in self.vars.items():
            if var == name:
                self.data[offset:offset+size] = data
                break
            offset += size
        else:
            self.data.extend(data)
        self.vars[name] = (typ, extent, len(data))

    def edit(self, text):
        if text.startswith('.csv '):
            parts = text.split(maxsplit=3)
            if len(parts) != 4 or not re.fullmatch(NAME, parts[1]):
                raise ValueError('usage: .csv variable column file')
            _, name, column, path = parts
            with open(path, newline='') as file:
                rows = csv.DictReader(file)
                if column not in (rows.fieldnames or []):
                    raise ValueError(f'unknown column {column}')
                values = doubles('d', (float(row[column] or '') for row in rows))
            if not values:
                raise ValueError('empty column')
            self.bind(name, 'double', f'[{len(values)}]', values.tobytes())
            return '', '', False

        record = re.fullmatch(rf'(struct|class)\s+({NAME})\s*\{{(.*)\}}', text, re.S)
        if record:
            kind, name, body = record.groups()
            if kind == 'class' and not body.strip().startswith('public:'):
                raise ValueError('classes require public: first')
            schema = fields(re.sub(r'^\s*public:', '', body))
            old = self.types.get(name)
            self.types[name] = (text + ';', schema)
            prefix, steps = '', []
            if old and list(old[1].items()) != list(schema.items()):
                prefix = 'struct OldCell { ' + ''.join(f'{t} {n};' for n, t in old[1].items()) + ' };'
                for var, (typ, _, _) in self.vars.items():
                    if typ == name:
                        steps.append(f'{{ OldCell prev; __builtin_memcpy(&prev, &{var}, sizeof(prev)); {var} = {name}{{}};')
                        steps.extend(f'{var}.{n} = prev.{n};' for n in schema if n in old[1])
                        steps.append('}')
            return prefix, '\n'.join(steps), False

        if text.startswith(('{', 'for ', 'for(', 'if ', 'if(', 'while ', 'while(')):
            return '', text + ';', False

        func = re.fullmatch(rf'({NAME}(?:\s+{NAME})?)\s+({NAME})\s*\(.*?\)\s*\{{.*\}}', text, re.S)
        if func:
            self.funcs[func[2]] = text
            return '', '', False

        var = re.fullmatch(rf'({NUMBER}|{NAME})\s+({NAME})\s*(\[\d+\])?\s*(?:=\s*(.+)|(\{{.*\}}))?', text, re.S)
        if var and (var[1] in self.types or re.fullmatch(NUMBER, var[1])):
            typ, name, array, init, braces = var.groups()
            if array and typ in self.types:
                raise ValueError('only numeric arrays are supported')
            self.bind(name, typ, array or '', bytes(SLOT))
            if array:
                return '', f'{typ} tmp{array} = {init or braces or "{}"}; for (int i=0; i<{array[1:-1]}; ++i) {name}[i]=tmp[i];', False
            value = init or braces or '{}'
            if value.startswith('{'):
                value = f'CellType{list(self.vars).index(name)}' + value
            return '', f'{name} = {value};', False
        return '', f'return (double)({text});', True

    def source(self, text):
        prefix, statement, display = self.edit(text.rstrip(';').strip())
        lines = [prefix] + [src for src, _ in self.types.values()]
        bindings = []
        offset = 0
        for i, (name, (typ, array, size)) in enumerate(self.vars.items()):
            lines.append(f'using CellType{i} = {typ}{array};')
            lines.append(f'static_assert(sizeof(CellType{i}) <= {size});')
            bindings.append(f'*(CellType{i}*)(p + {offset})')
            offset += size
        lines.append('struct CellScope {')
        lines.extend(f'CellType{i}& {n};' for i, n in enumerate(self.vars))
        lines.extend(self.funcs.values())
        lines.extend(['double eval() {', statement, '' if display else 'return 0;', '}', '};',
                      'extern "C" double ftl_cell(char *p) {',
                      'CellScope scope{' + ', '.join(bindings) + '};', 'return scope.eval();', '}'])
        return '\n'.join(lines), display


def shell(compiler):
    interactive = sys.stdin.isatty()
    if interactive:
        import readline
        print('FTLC • trusted native cells • .help for commands')
    history = [Session()]
    source = ''
    timing = False
    watch = ''
    failures = 0
    while True:
        try:
            text = input('ftlc> ' if interactive else '').strip()
            while text.count('{') > text.count('}'):
                text += '\n' + input(' ...> ' if interactive else '')
        except EOFError:
            break
        state = history[-1]
        if not text or text.startswith('//'):
            continue
        if text == '.quit':
            break
        if text == '.help':
            print('int x = 3;  |  int twice(int n) { return n*2; }  |  twice(x)\n'
                  '.csv variable column file  .defs  .source  .watch EXPR  .watch off  .undo  .time  .status  .quit')
        elif text == '.defs':
            for src, _ in state.types.values():
                print(src)
            for name, (typ, array, _) in state.vars.items():
                print(f'{typ} {name}{array};')
            for src in state.funcs.values():
                print(src)
        elif text == '.source':
            print(source)
        elif text.startswith('.watch '):
            watch = text[7:].strip()
            if watch == 'off':
                watch = ''
        elif text == '.undo':
            if len(history) > 1:
                history.pop()
            else:
                print('no earlier snapshot')
        elif text == '.time':
            timing = not timing
        elif text == '.status':
            print(f'host={os.getpid()} worker={compiler.process.pid if compiler.process else "-"} '
                  f'builds={compiler.requests} hits={compiler.compile.cache_info().hits}')
        else:
            start = time.perf_counter()
            candidate = copy.deepcopy(state)
            try:
                source, display = candidate.source(text)
                result = compiler.run(source, candidate.data)
            except (ValueError, OSError, csv.Error) as error:
                print(f'{error}, state unchanged', file=sys.stderr)
                failures += 1
                continue
            if candidate.data == state.data:
                candidate.data = state.data
            history.append(candidate)
            history = history[-33:]
            if display:
                print(format(result, '.15g'))
            if timing:
                print(f'{(time.perf_counter()-start)*1000:.3f} ms', file=sys.stderr)
        if watch and (text == '.undo' or text.startswith(('.watch ', '.csv ')) or not text.startswith('.')):
            # A watch can call mutating methods without changing session state.
            snapshot = copy.deepcopy(history[-1])
            try:
                query, _ = snapshot.source(f'({watch})')
                print(f'{watch} = {compiler.run(query, snapshot.data):.15g}')
            except (ValueError, OSError, csv.Error) as error:
                print(f'watch disabled: {error}', file=sys.stderr)
                failures += 1
                watch = ''
    return int(bool(failures) and not interactive)


if __name__ == '__main__':
    if (sys.platform, platform.machine()) != ('darwin', 'arm64'):
        sys.exit('requires Apple Silicon and native arm64 Python')
    with tempfile.TemporaryDirectory() as tmp:
        compiler = Compiler(Path(tmp))
        try:
            sys.exit(shell(compiler))
        finally:
            compiler.close()
