from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
SUFFIXES = {'.c', '.cc', '.cpp', '.cxx', '.h', '.hh', '.hpp', '.hxx', '.inl',
            '.glsl', '.vert', '.frag', '.comp', '.geom', '.tesc', '.tese'}
TOKEN = re.compile(r'''(?P<raw>R"(?P<tag>[^\s()\\]{0,16})\((?P<body>.*?)\)(?P=tag)")'''
                   r'''|"(?:(?:\\\r?\n|\\.)|[^"\\\n])*"'''
                   r"""|(?<!\w)'(?:\\.|[^'\\\n])+'"""
                   r'''|(?P<comment>//(?:\\\r?\n|[^\n])*?(?<!\\)(?=\r?\n|\Z)|/\*.*?\*/)''', re.S)


def strip(source):
    def replace(match):
        if match['comment']:
            return ' ' + ''.join(re.findall(r'\r?\n', match[0]))
        if match['raw'] and (match['tag'] == 'glsl' or '#version ' in match['body']):
            return match[0].replace(match['body'], strip(match['body']), 1)
        return match[0]

    result = TOKEN.sub(replace, source)
    if result == source:
        return source
    before, after = source.split('\n'), result.split('\n')
    assert len(before) == len(after)
    return '\n'.join(re.sub(r'[ \t]+(?=\r?$)', '', b) if a != b else b
                     for a, b in zip(before, after))


if __name__ == '__main__':
    count = 0
    for folder in ('src', 'tests', 'shaders'):
        for path in (ROOT / folder).rglob('*'):
            if path.suffix.lower() not in SUFFIXES or not path.is_file() or path.is_symlink():
                continue
            original = path.read_bytes().decode()
            result = strip(original)
            if result != original:
                assert strip(result) == result, path
                path.write_bytes(result.encode())
                count += 1
    print(f'Updated {count} files')
