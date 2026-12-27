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
        notes = {
            'range':'The first two frames bracket the arrival of the finer tile. Watch the skyline and rock faces.',
            'approach':'Starts on the first frame after upload. The previous renderer had already switched at this point.',
            'middle':'Watch for temporary shadows or a jump in the rock face during the middle step.',
            'close':'Watch the foreground outcrop as the finest grid arrives.',
            'fields':'The first two frames bracket field upload. Compare brightness and the edges of planted plots.',
            'rows':'This isolates the field surface at a fixed distance. It excludes individual stalks.'}
        pairs.append(dict(title=title, duration=650 if stem == 'range' else 850,
                          note=notes[stem]+' Replay runs at half speed. Click to enlarge.',
                          views=[dict(label='Replay', shots=[[f'{d}/{f}' for f in frames]
                                      for d in ['before','after']])],
                          labels=['Previous','Updated']))
    return 'L1', 'Ground in motion', pairs


def surface():
    pairs=[]
    for stem,title,note in [
            ('middle','Approach • medium','Follow the sunlit face at left. Watch for flecks of dark shadow and changing rock contours.'),
            ('close','Approach • near','Follow the foreground ridge as the finest grid arrives.'),
            ('depart','Departure','Check the same ridge while the renderer drops a level of detail.'),
            ('stalks','Wheat rows','Compare the colour change as individual wheat stalks come into view.')]:
        frames=[f'{stem}-{i}' for i in range(9)]
        labels=['Shadow adjustment','Moving surface']
        if stem=='stalks':
            frames.insert(0,'grain-0')
            labels=['Previous stalks','Updated stalks']
        pairs.append(dict(title=title,labels=labels,duration=850,
                          note=note+' Replay runs at half speed. Click to enlarge.',
                          views=[dict(label='Replay',shots=[[f'{d}/{f}' for f in frames] for d in ['bias','surface']])]))
    for style in ['medium','tall','park','dry','pitch']:
        pairs.append(dict(title=style.capitalize()+' grass',labels=['Fixed orientation'],square=True,
                          note='Optional inspection. Switch heights to compare the same planting.',
                          views=[dict(label=label,shots=[[f'rooted/{style}{suffix}']])
                                 for label,suffix in [('Standing',''),('Driving','-drive')]]))
    return 'L2','Slopes and planted fields',pairs


def vehicle():
    scenes = []
    groups = [
        ('Executive',['Current','Regent • formal saloon','Meridian • fastback']),
        ('Sport',['Current','Ember • long bonnet','Tide • short deck']),
        ('Utility',['Current','Grove • crossover','Summit • upright 4×4']),
        ('Retro saloon',['Current','Lagoon • two-tone','Garnet • hardtop']),
        ('Estate',['Current','Ochre • family wagon','Fjord • shooting brake']),
        ('Classic bikes',['Willow • café racer','Copper • cruiser']),
        ('Modern bikes',['Flare • sport','Dune • adventure'])]
    for i, (title, labels) in enumerate(groups):
        views = [dict(label=label,shots=[[f'final/{i}-{j}-{k}'] for j in range(len(labels))])
                 for k,label in enumerate(['Front quarter','Profile','Rear quarter'])]
        scenes.append(dict(title=title,labels=labels,views=views,study=True,
                           note=('A is the current car. Choose which look to keep. ' if i<5 else
                                 'Both motorcycles are new design studies. Choose which to develop. ')+
                           'Compare all three angles before voting. Click a frame to enlarge it.'))
    for stem,title,labels,note in [
            ('flight','Cockpits',['Propeller plane','Jet','Fighter','Helicopter'],
             'Check the view just beyond the instruments. The nose should hide the ground beneath it.'),
            ('glass','Windscreens',['Saloon glass','Executive glass','SUV glass'],
             'Check the upper edge, pillars, dash and forward visibility.'),
            ('river','River fleet',['Fishing boat','Cargo launch','Rowboat'],
             'The boats here show the moving traffic crew. Moored boats start empty.')]:
        for j,label in enumerate(labels):
            scenes.append(dict(title=label,labels=[title],views=[dict(label=label,shots=[[f'final/{stem}-{j}']])],
                               note=note+' This extra check is optional.'))
    return 'V1','Design garage',scenes


def garage():
    scenes=[]
    for i,(title,labels,note) in enumerate([
            ('Hatchback',['Original','Sloping hatch','Upright hatch'],
             'Compare the height of the doors and side glass. B is in traffic.'),
            ('Coupé',['Original','Ember with boot','Shorter rear glass'],
             'B pairs the lower roof with a separate boot. Check the rear quarter and side profile.'),
            ('Saetta V8',['500 hp • mid-engine'],'Check the front splitter, side intakes and vented engine cover.'),
            ('Meridian',['Executive fastback'],'Check the production version of your V1 fastback choice.'),
            ('Grove',['Crossover'],'Check the higher doors and shorter glass.'),
            ('Ochre',['Family estate'],'Check the light roof and round lamps on the production wagon.'),
            ('Modern bikes',['Full fairing','Street bike'],'Both are new styling studies. Pick one, both or neither.'),
            ('Copper',['Cruiser'],'This is your V1 cruiser choice. All bikes are still design studies.')]):
        angles=['Front quarter','Profile','Rear quarter']
        views=[dict(label=angles[k],shots=[[f'final/{i}-{j}-{k}'] for j in range(len(labels))])
               for k in ([1,2,0] if i<2 else [0,1,2])]
        scenes.append(dict(title=title,labels=labels,views=views,study=len(labels)>1,
                           note=note+' Switch angles above. Click any frame to enlarge it.'))
    for stem,names,group,note in [
            ('flight',['Propeller plane','Jet'],'Pilot view',
             'Check the nose and the sides of the console. The propeller is stationary for this shot.'),
            ('glass',['Hatchback glass','Coupé glass','Saetta glass'],'Driver view',
             'Check the seal along the windscreen, the dashboard and the pillars.'),
            ('river',['Fishing boat','Cargo launch','Rowboat'],'River traffic',
             'Switch between the whole boat and a close view of the crew. Check the hands and seating.')]:
        for i,title in enumerate(names):
            n=i+3 if stem=='glass' else i
            views=[dict(label=group,shots=[[f'final/{stem}-{n}']])]
            if stem=='river':
                views.append(dict(label='Crew',shots=[[f'final/crew-{n}']]))
            scenes.append(dict(title=title,labels=[title],views=views,note=note))
    return 'V2','Garage and cockpit review',scenes


def write(folder, code, name, scenes):
    records = {}
    for file in sorted(folder.rglob('frames.csv')):
        with file.open() as stream:
            for row in csv.DictReader(stream):
                key = (file.parent / row['image']).relative_to(folder).as_posix()
                records[key] = int(row['triangles'])
    if code=='L2':
        with (folder/'rooted'/'trial.csv').open() as stream:
            for row in csv.DictReader(stream):
                records['rooted/'+row['view']] = int(row['opaque_triangles'])
    shots = sorted({f for scene in scenes for view in scene['views'] for seq in view['shots'] for f in seq})
    info = dict(scenes=scenes, tris={f:records[f] for f in shots}, name=name)
    digest = hashlib.sha256(json.dumps(info).encode())
    for shot in shots:
        digest.update((folder/(shot+'.png')).read_bytes())
    info['id'] = code + '.' + digest.hexdigest()[:8]
    page = Path(__file__).with_suffix('.html').read_text().replace('/*DATA*/',json.dumps(info,ensure_ascii=False))
    (folder/'index.html').write_text(page, newline='\r\n')
    with zipfile.ZipFile(folder/'review.zip', 'w') as archive:
        for path in ['index.html'] + [s + '.png' for s in shots]:
            archive.write(folder/path, path)
    print(info['id'], len(shots), 'frames')
    if len(sys.argv)>3:
        key,answers = sys.argv[3].rsplit('.',1)
        if key != info['id'] or len(answers) != len(scenes):
            raise SystemExit('Key belongs to another review')
        special = dict(T='Tie',N='Neither',X='Issue',D='Both new designs')
        for s,a in zip(scenes,answers):
            if a=='-':
                continue
            allowed = 'ABC'[:len(s['labels'])] + 'X'
            if len(s['labels'])>1:
                allowed += 'DN' if s.get('study') else 'TN'
            if a not in allowed:
                raise SystemExit('Invalid choice for '+s['title'])
            if a in 'ABC':
                choice=s['labels']['ABC'.index(a)] if len(s['labels'])>1 else 'Looks good'
            else:
                choice=special[a]
            print(s['title'],choice)


if __name__ == '__main__':
    write(Path(sys.argv[2]), *{'transition':transition, 'surface':surface, 'vehicle':vehicle, 'garage':garage}[sys.argv[1]]())
