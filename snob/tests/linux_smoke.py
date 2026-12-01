#!/usr/bin/env python3
"""Native Linux smoke and integration tests for the platform split.
No third-party Python modules; runs in disposable temporary directories.
"""
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile

EXE = Path(__file__).resolve().parents[1] / 'snob'
IDENTIFIERS = r'''name=\b[_A-Za-z][_0-9A-Za-z]*
keyword=\b(int|return|void|char)\b
'''

def run(src, dst, exe=EXE, timeout=10, expect_ok=True):
    result = subprocess.run([str(exe), str(src), str(dst)],
                            stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            encoding='utf-8', errors='replace', timeout=timeout)
    if (result.returncode == 0) != expect_ok:
        raise AssertionError(f'Unexpected exit {result.returncode}:\n{result.stdout}')
    return result.stdout

def write(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(data, encoding='utf-8')

def check(condition, message):
    if not condition: raise AssertionError(message)

def main():
    passed = []
    with tempfile.TemporaryDirectory(prefix='snob-linux-test-') as td:
        td = Path(td)
        # 1. Recursive traversal, inherited configuration, identifiers/map, no matches.
        src = td / 'one' / 'input'; dst = td / 'one' / 'output'
        write(src/'dotc.snob', IDENTIFIERS)
        write(src/'a.c', 'int alpha = 1;\nint beta = alpha;\n')
        write(src/'sub'/'b.c', 'int gamma = alpha;\n')
        write(src/'sub'/'nomatch.c', '12345\n')
        write(src/'sub'/'empty.c', '')
        run(src, dst)
        a = (dst/'a.c').read_text(); b = (dst/'sub'/'b.c').read_text()
        mapping = (dst/'projmap.snob').read_text()
        alpha = re.search(r'(C[0-9A-F]{8})\s*:\s*alpha\b', mapping)
        check(alpha is not None, 'Missing alpha map')
        check(alpha.group(1) in a and alpha.group(1) in b, 'Cross-file substitution inconsistent')
        check((dst/'sub'/'nomatch.c').read_text() == '12345\n', 'No-match EOF corrupted')
        check((dst/'sub'/'empty.c').read_text() == '\n', 'Empty source expected normalization newline')
        substitutions = dict(re.findall(r'(?m)^(C[0-9A-F]{8}) : ([A-Za-z_][A-Za-z_0-9]*)$', mapping))
        decoded = re.sub(r'\bC[0-9A-F]{8}\b', lambda m: substitutions.get(m.group(), m.group()), a)
        check(decoded == (src/'a.c').read_text(), 'Map failed source reconstruction')
        passed.append('recursive traversal, inherited config, map, EOF / empty source')

        # 2. API wildcard, header copy, preservation of symbol in source.
        src = td/'two'/'src'; dst = td/'two'/'dst'
        write(src/'dotc.snob', IDENTIFIERS)
        write(src/'doth.snob', IDENTIFIERS)
        write(src/'APIfiles.snob', 'api*.h\n')
        write(src/'api.h', 'int public_api(int param);\n')
        write(src/'apiMore.h', 'int external_api(int arg);\n')
        write(src/'impl.c', 'int private_name;\nint public_api(int param) { return private_name; }\n')
        run(src, dst)
        check('public_api' in (dst/'impl.c').read_text(), 'Public API was renamed')
        check('private_name' not in (dst/'impl.c').read_text(), 'Private name not renamed')
        check((dst/'api.h').read_text() == (src/'api.h').read_text(), 'API header content differs')
        passed.append('API wildcard preservation')

        # 3. include= and local rule overrides.
        src = td/'three'/'src'; dst = td/'three'/'dst'
        write(src/'dotc.snob', 'include=common.snob\n')
        write(src/'common.snob', IDENTIFIERS)
        write(src/'x.c', 'int local_name;\n')
        run(src, dst)
        check('local_name' not in (dst/'x.c').read_text(), 'Include rule did not apply')
        passed.append('include= configuration')

        # 4. String copy and selective obfuscation inside strings.
        src = td/'four'/'src'; dst = td/'four'/'dst'
        cfg = IDENTIFIERS + r'''string="(?:\\[\s\S]|[^"\\])*" name=(?<=\$)[_A-Za-z][_0-9A-Za-z]*
'''
        write(src/'dotc.snob', cfg)
        write(src/'x.c', 'char* s = "hello $alpha and $beta!";\n')
        run(src, dst)
        rendered = (dst/'x.c').read_text()
        check('hello $C' in rendered and 'and $C' in rendered, f'Embedded substitution failed: {rendered!r}')
        passed.append('embedded-name string replacement')

        # 5. Absent/invalid configuration must return error, not crash/hang.
        src = td/'five'/'src'; dst = td/'five'/'dst'
        write(src/'dotc.snob', 'include=missing.snob\n')
        write(src/'x.c', 'int test;\n')
        run(src, dst, expect_ok=False)
        src = td/'six'/'src'; dst = td/'six'/'dst'
        write(src/'dotc.snob', 'name=a*\n')
        write(src/'x.c', '12345\n')
        run(src, dst, expect_ok=False)
        passed.append('missing include and nonadvancing regex fail cleanly')

        # 6. A symlinked directory is not traversed (avoids cycles).
        src = td/'seven'/'src'; dst = td/'seven'/'dst'
        write(src/'dotc.snob', IDENTIFIERS)
        write(src/'main.c', 'int normal;\n')
        (src/'loop').symlink_to(src, target_is_directory=True)
        run(src, dst)
        check(not (dst/'loop').exists(), 'Followed directory symlink')
        passed.append('directory symlink skipped')

        # 7. API/header scavenging follows discovered regular-file symlinks,
        #    but project traversal skips them and neither traversal follows
        #    discovered directory links. Explicitly supplied linked directories
        #    (the parent component of a wildcard path) remain accessible.
        src = td/'links'/'src'; dst = td/'links'/'dst'; headers = td/'links'/'headers'
        write(src/'dotc.snob', IDENTIFIERS)
        write(src/'doth.snob', IDENTIFIERS)
        write(src/'actual.h', 'int unrelated_header;\n') # register .h configuration
        write(headers/'api_external.h', 'int external_api(int argument);\n')
        write(headers/'api_via_directory.h', 'int directory_api(int argument);\n')
        write(headers/'unwanted.c', 'int should_not_appear;\n')
        write(src/'APIfiles.snob', 'api*.h\nlinked_headers/api_via_directory.h\n')
        write(src/'main.c', 'int external_api(int arg) { return arg; }\n'
                            'int directory_api(int arg) { return arg; }\n'
                            'int private_name;\n')
        (src/'api_link.h').symlink_to(headers/'api_external.h')
        (src/'api_dangling.h').symlink_to(headers/'nonexistent.h')
        (src/'api_cycle.h').symlink_to('api_cycle.h')
        (src/'api_directory.h').symlink_to(headers, target_is_directory=True)
        (src/'linked_headers').symlink_to(headers, target_is_directory=True)
        (src/'linked_c.c').symlink_to(headers/'unwanted.c')
        run(src, dst)
        code = (dst/'main.c').read_text()
        check('external_api' in code and 'directory_api' in code,
              f'Symlinked API header name(s) were not protected: {code!r}')
        check('private_name' not in code, 'Non-API identifier unexpectedly preserved')
        check(not (dst/'api_link.h').exists() and not (dst/'linked_c.c').exists(),
              'Project traversal followed symlinked files')
        check(not (dst/'linked_headers').exists() and not (dst/'api_directory.h').exists(),
              'Project traversal followed directory symlink')
        passed.append('linked regular API files and explicit directory root; skipped project links')

        # 7. Default config located next to the executable, not beside the input.
        src = td/'eight'/'src'; dst = td/'eight'/'dst'
        tools = td/'eight'/'tools'; tools.mkdir(parents=True, exist_ok=True)
        os.link(EXE, tools/'snob')
        write(tools/'dotc.snob', IDENTIFIERS)
        write(src/'main.c', 'int alpha;\n')
        run(src, dst, exe=tools/'snob')
        check('alpha' not in (dst/'main.c').read_text(), 'Executable-relative config not found')
        passed.append('executable-relative default configuration')

        # 8. Filename/extensions are case-sensitive in Linux.
        src = td/'nine'/'src'; dst = td/'nine'/'dst'
        write(src/'dotc.snob', IDENTIFIERS)
        write(src/'lower.c', 'int lower_name;\n')
        write(src/'UPPER.C', 'int upper_name;\n')
        run(src, dst)
        check((dst/'lower.c').exists() and not (dst/'UPPER.C').exists(), 'Incorrect extension case behavior')
        passed.append('case-sensitive extension matching')

        # 9. Relative source/destination paths under a changed working directory.
        root = td/'ten'; src = root/'input'; dst = root/'output'
        write(src/'dotc.snob', IDENTIFIERS)
        write(src/'local.c', 'int relative_name;\n')
        result = subprocess.run([str(EXE), 'input', 'output'], cwd=root,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, timeout=10)
        check(result.returncode == 0 and (dst/'local.c').exists(),
              f'Relative directory traversal failed: {result.stdout}')
        passed.append('relative source and destination paths')

        # 10. Name-table stress and reversible substitution map.
        src = td/'eleven'/'src'; dst = td/'eleven'/'dst'
        write(src/'dotc.snob', IDENTIFIERS)
        names = [f'symbol_{i:04d}' for i in range(500)]
        original = ' '.join(names) + '\n' + ' '.join(reversed(names)) + '\n'
        write(src/'large.c', original)
        run(src, dst)
        mapping = (dst/'projmap.snob').read_text()
        decode = dict(re.findall(r'(?m)^(C[0-9A-F]{8}) : (symbol_\d+)$', mapping))
        output = (dst/'large.c').read_text()
        restored = re.sub(r'\bC[0-9A-F]{8}\b', lambda m: decode[m.group()], output)
        check(len(decode) == 500 and restored == original, 'Large name-map round-trip failed')
        passed.append('500-name reversible map / 1000 occurrences')

    for i, item in enumerate(passed, 1):
        print(f'PASS {i}: {item}')
    print(f'{len(passed)} integration groups passed')

if __name__ == '__main__':
    main()
