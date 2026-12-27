"""Package a local town --transition-stage or --vehicle-stage capture."""
import csv
import hashlib
import json
from pathlib import Path
import sys
import zipfile


def transition():
    pairs = []
    for stem, title in [('range','Summit • far tiles'), ('approach','Slope • arriving cells'),
                        ('middle','Slope • medium detail'), ('close','Slope • near detail'),
                        ('fields','Fields • arriving cells'), ('rows','Fields • crop rows')]:
        frames = [f'{stem}-{i}' for i in range(9)]
        if stem in ['range', 'fields']:
            frames.insert(0, 'ridge-0' if stem == 'range' else 'farm-0')
        pairs.append(dict(title=title, duration=650 if stem == 'range' else 850,
                          views=[dict(label='Replay', shots=[[f'{d}/{f}' for f in frames]
                                      for d in ['before','after']])],
                          labels=['Previous','Updated']))
    return 'L1', 'Ground in motion', pairs


def write(folder, code, name, scenes):
    records = {}
    for file in sorted(folder.rglob('frames.csv')):
        with file.open() as stream:
            for row in csv.DictReader(stream):
                key = (file.parent / row['image']).relative_to(folder).as_posix()
                records[key] = int(row['triangles'])
    shots = sorted({f for scene in scenes for view in scene['views'] for seq in view['shots'] for f in seq})
    info = dict(scenes=scenes, tris={f:records[f] for f in shots}, name=name)
    info['id'] = code + '.' + hashlib.sha256(json.dumps(info).encode()).hexdigest()[:8]
    page = Path(__file__).with_suffix('.html').read_text().replace('/*DATA*/',json.dumps(info,ensure_ascii=False))
    (folder/'index.html').write_text(page, newline='\r\n')
    with zipfile.ZipFile(folder/'review.zip', 'w') as archive:
        for path in ['index.html'] + [s + '.png' for s in shots]:
            archive.write(folder/path, path)
    print(info['id'], len(shots), 'frames')


if __name__ == '__main__':
    write(Path(sys.argv[2]), *{'transition': transition}[sys.argv[1]]())
