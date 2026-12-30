#!/usr/bin/env python3
"""The songs of every Guitar Hero and Rock Band game: game_songs.tsv, rockband_songs.tsv (rockband_table.py) and the game's table of it (src/game_songs_table.inc).

  make_table.py wiki <list.wikitext>   game_songs.tsv again from the wiki's page, then the table
  make_table.py                        the table from game_songs.tsv (after a change in other_names.tsv or corrections.tsv)

The list is https://guitarhero.fandom.com/wiki/Songs_in_the_Guitar_Hero_series (text under CC BY-SA 3.0). Only its facts
are kept: year, title, artist, whether it is the master recording, and the game."""
import csv, pathlib, sys
here = pathlib.Path(__file__).resolve().parent; root = here.parents[2]
# The wiki's name of the game: our key, our name, the version of a handheld game.
GAMES = {
    'Guitar Hero': ('gh1', ''), 'Guitar Hero II': ('gh2', ''), 'Guitar Hero II DLC': ('gh2_dlc', ''),
    'Guitar Hero Encore: Rocks The 80s': ('gh80s', ''),
    'Guitar Hero III: Legends Of Rock': ('gh3', ''), 'Guitar Hero III: Legends Of Rock DLC': ('gh3_dlc', ''),
    'Guitar Hero: Aerosmith': ('gha', ''), 'Guitar Hero World Tour': ('ghwt', ''), 'Guitar Hero World Tour DLC': ('ghwt_dlc', ''),
    'Guitar Hero: Metallica': ('ghm', ''), 'Guitar Hero Smash Hits': ('ghsh', ''), 'Guitar Hero: Van Halen': ('ghvh', ''),
    'Guitar Hero 5': ('gh5', ''), 'Guitar Hero 5 DLC': ('gh5_dlc', ''), 'Band Hero': ('bh', ''),
    'Guitar Hero: Warriors Of Rock': ('ghwor', ''), 'Guitar Hero: Warriors Of Rock DLC': ('ghwor_dlc', ''),
    'Guitar Hero Live': ('ghl', ''), 'Guitar Hero Live (GHTV)': ('ghtv', ''),
    'Guitar Hero: On Tour (NA/UK/AUS/JPN/NL Version)': ('ghot', 'On Tour'), 'Guitar Hero: On Tour (EU Version)': ('ghot', 'EU'),
    'Guitar Hero: On Tour (NA Version)': ('ghot', 'NA'), 'Guitar Hero: On Tour (UK/NL/AUS Version)': ('ghot', 'UK, NL, AUS'),
    'Guitar Hero On Tour: Modern Hits (NA version)': ('ghot', 'Modern Hits NA'),
    'Guitar Hero On Tour: Modern Hits (EU version)': ('ghot', 'Modern Hits EU'),
    'Guitar Hero On Tour: Modern Hits (UK version)': ('ghot', 'Modern Hits UK'),
    'Band Hero On Tour (DS) North American version': ('bhot', 'NA'), 'Band Hero On Tour (DS) European version': ('bhot', 'EU'),
}
NAMES = [('gh1', 'Guitar Hero'), ('gh2', 'Guitar Hero II'), ('gh2_dlc', 'Guitar Hero II DLC'), ('gh80s', 'Guitar Hero: Rocks the 80s'),
         ('gh3', 'Guitar Hero III'), ('gh3_dlc', 'Guitar Hero III DLC'), ('gha', 'Guitar Hero: Aerosmith'),
         ('ghot', 'Guitar Hero: On Tour'), ('ghwt', 'Guitar Hero World Tour'), ('ghwt_dlc', 'Guitar Hero World Tour DLC'),
         ('ghm', 'Guitar Hero: Metallica'), ('ghsh', 'Guitar Hero: Smash Hits'), ('ghvh', 'Guitar Hero: Van Halen'),
         ('gh5', 'Guitar Hero 5'), ('gh5_dlc', 'Guitar Hero 5 DLC'), ('bh', 'Band Hero'), ('bhot', 'Band Hero: On Tour'),
         ('ghwor', 'Guitar Hero: Warriors of Rock'), ('ghwor_dlc', 'Guitar Hero: Warriors of Rock DLC'),
         ('ghl', 'Guitar Hero Live'), ('ghtv', 'Guitar Hero Live (GHTV)'),
         # rockband_songs.tsv; the keys and names of kSources (src/clonehero_songs.cpp) where it has them.
         ('rb1', 'Rock Band 1'), ('rb2', 'Rock Band 2'), ('rb3', 'Rock Band 3'), ('rb4', 'Rock Band 4'),
         ('tbrb', 'The Beatles: Rock Band'), ('tbrb_dlc', 'The Beatles: Rock Band DLC'), ('gdrb', 'Green Day: Rock Band'),
         ('lrb', 'Lego Rock Band'), ('rbb', 'Rock Band Blitz'), ('rbacdc', 'AC/DC Live: Rock Band'),
         ('rbtp1', 'Rock Band Track Pack 1'), ('rbtp2', 'Rock Band Track Pack 2'), ('rbtp_classic', 'Rock Band Track Pack: Classic Rock'),
         ('rbtp_country', 'Rock Band Country Track Pack'), ('rbtp_metal', 'Rock Band Metal Track Pack'),
         ('rbtp_country2', 'Rock Band Country Track Pack 2')]
HEAD = ['game', 'version', 'title', 'artist', 'year', 'master']
def read(path):
    if not path.exists(): return []
    lines = [l for l in path.read_text().split('\n') if l and not l.startswith('#')]
    return list(csv.DictReader(lines, delimiter='\t', quoting=csv.QUOTE_NONE))
if len(sys.argv) == 3 and sys.argv[1] == 'wiki':
    sys.path.insert(0, str(here)); import wiki_table
    good, odd = wiki_table.rows(sys.argv[2]); place = {k: i for i, (k, _) in enumerate(NAMES)}
    unknown = {r[4] for r in good} - set(GAMES)
    if unknown or len(odd) > 1: sys.exit(f'not understood: {unknown} {odd[1:]}')
    out = sorted({(*GAMES[g], t, a, y, 'yes' if m else 'no') for y, t, a, m, g in good}, key=lambda r: (place[r[0]], r[1], r[2].lower(), r[3]))
    with (here / 'game_songs.tsv').open('w') as f:
        f.write('# From https://guitarhero.fandom.com/wiki/Songs_in_the_Guitar_Hero_series (CC BY-SA 3.0), made by make_table.py.\n'
                '# Do not change by hand: other_names.tsv has the spellings of the games, corrections.tsv (same columns, optional) songs that are missing there.\n' + '\t'.join(HEAD) + '\n')
        for r in out: f.write('\t'.join(c.replace('\t', ' ') for c in r) + '\n')
    print(len(good), 'rows of the wiki,', len(out), 'different')
songs = read(here / 'game_songs.tsv') + read(here / 'rockband_songs.tsv') + read(here / 'corrections.tsv')
order = {k: i for i, (k, _) in enumerate(NAMES)}; seen = {}
for s in songs: seen.setdefault((s['title'], s['artist']), set()).add(order[s['game']])
for o in read(here / 'other_names.tsv'):
    found = [k for k in seen if k[1] == o['list_artist'] and o['list_title'] in ('*', k[0])]
    if not found: sys.exit(f'other_names.tsv: not in the list: {o}')
    for t, _ in found: seen.setdefault((t if o['title'] == '*' else o['title'], o['artist']), set()).update(seen[t, o['list_artist']])
q = lambda t: '"' + t.replace('\\', '\\\\').replace('"', '\\"') + '"'
with (root / 'src' / 'game_songs_table.inc').open('w') as f:
    f.write('// Made by ps5/import/songs/make_table.py: do not change by hand. The bits are places in kGames.\nconstexpr Game kGames[] = {\n')
    for k, n in NAMES: f.write(f'    {{{q(k)}, {q(n)}}},\n')
    f.write('};\nconstexpr Row kRows[] = {\n')
    for (t, a), g in sorted(seen.items(), key=lambda x: (x[0][0].lower(), x[0][1])): f.write(f'    {{{q(t)}, {q(a)}, {sum(1 << i for i in g):#x}}},\n')
    f.write('};\n')
print(len(songs), 'songs of games,', len(seen), 'titles with their artist')
