#!/usr/bin/env python3
"""rockband_songs.tsv: the songs of the Rock Band discs and track packs.

  rockband_table.py <folder with the pages' wikitext>

The list is https://videogames-fanon.fandom.com/wiki/List_of_Songs_in_Rock_Band_(series). That wiki also holds invented
lists, so it was compared with Wikipedia's (30 Dec 2026): 15 lists compared, 12 of them alike song for song.
The songs come from Wikipedia's pages, without what fans added to Rock Band 3 (20 songs and a "Deluxe Version"), Rock Band 4 (2)
and Lego (3). Its punk pack (17 songs) and alternative pack (2) are in no other list: left out."""
import re, sys, pathlib
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent)); sys.dont_write_bytecode = True
import wiki_table as W
NAMES={'song title':'t','song':'t','title':'t','artist':'a','year':'y','decade':'y','release year':'y'}
def tables(path):
    """[(heading path, [(title, artist, year)], odd)] of every table with a song title column."""
    w=open(path).read(); w=re.sub(r'<!--.*?-->','',w,flags=re.S); w=re.sub(r'<ref[^>]*/>|<ref.*?</ref>','',w,flags=re.S)
    out=[]; h=[]
    for m in re.finditer(r'^(=+)\s*(.*?)\s*=+\s*$|^(\{\|.*?^\|\})',w,flags=re.S|re.M):
        if m.group(1): n=len(m.group(1)); h=[x for x in h if x[0]<n]+[(n,m.group(2))]; continue
        parts=re.split(r'\n\|-[^\n]*',re.sub(r'\n\|\}\s*\Z','',m.group(3))); cols=None; rows=[]; odd=[]
        for p in parts:
            c=[re.sub(r'^\s*(?:(?:scope|style|rowspan|colspan|align|class|width|data-[a-z-]+)\s*=[^|\[{]*)+\|','',x) for x in re.split(r'\n\s*[|!]|\|\||!!','\n'+p.strip('\n'))[1:]]
            if cols is None:
                k=[NAMES.get(re.sub(r'[^a-z ]','',W.clean(x).lower()).strip()) for x in c]
                if 't' in k: cols=k
                continue
            if len(c)<2: 
                if c: odd.append(W.clean(c[0])[:60])
                continue
            r=dict(zip([x or i for i,x in enumerate(cols)],[W.clean(x) for x in c]))
            rows.append((W.title(re.sub(r'\{\{[^}]*\}\}|[†‡*]+$','',r.get('t',''))),re.sub(r'\{\{[^}]*\}\}','',r.get('a','')).strip(),(re.search(r'\d{4}',r.get('y','')) or [''])[0]))
        if cols: out.append((' / '.join(x[1] for x in h),rows,odd))
    return out
LISTS = [  # the page, its table's place, our key, the version, the artist where the table has none
    ('wp_List_of_songs_in_Rock_Band', 0, 'rb1', '', ''), ('wp_List_of_songs_in_Rock_Band', 1, 'rb1', 'Bonus', ''),
    ('wp_List_of_songs_in_Rock_Band', 2, 'rb1', 'Wii', ''), ('wp_List_of_songs_in_Rock_Band', 3, 'rb1', 'Europe', ''),
    ('wp_List_of_songs_in_Rock_Band_2', 0, 'rb2', '', ''), ('wp_List_of_songs_in_Rock_Band_3', 0, 'rb3', '', ''),
    ('wp_List_of_songs_in_Rock_Band_4', 0, 'rb4', '', ''), ('wp_List_of_songs_in_The_Beatles_Rock_Band', 0, 'tbrb', '', 'The Beatles'),
    ('wp_List_of_songs_in_The_Beatles_Rock_Band', 1, 'tbrb_dlc', '', 'The Beatles'), ('rbf_gd', 0, 'gdrb', '', 'Green Day'),
    ('wp_List_of_songs_in_Lego_Rock_Band', 0, 'lrb', '', ''), ('wp_Rock_Band_Blitz', 0, 'rbb', '', ''),
] + [('wp_List_of_Rock_Band_track_packs', i, k, '', a) for i, (k, a) in enumerate(
    [('rbtp1', ''), ('rbacdc', 'AC/DC'), ('rbtp2', ''), ('rbtp_classic', ''), ('rbtp_country', ''), ('rbtp_metal', ''), ('rbtp_country2', '')])]
if __name__ == '__main__':
    folder, here, out = pathlib.Path(sys.argv[1]), pathlib.Path(__file__).resolve().parent, []
    for page, place, key, version, artist in LISTS:
        _, rows, odd = tables(folder / (page + '.wikitext'))[place]
        for t, a, y in rows:
            t = re.sub(r'\s*/\s*', ' / ', t.replace('"', '')) if artist and '/' in t else t
            if not t or not (a or artist): sys.exit(f'{page} {place}: not understood: {t!r} {a!r}')
            out.append((key, version, t, artist or a, y))
        print(len(rows), key, version, odd[:2])
    with (here / 'rockband_songs.tsv').open('w') as f:
        f.write('# From Wikipedia (CC BY-SA 4.0), Green Day from rockband.fandom.com (CC BY-SA 3.0), made by rockband_table.py.\ngame\tversion\ttitle\tartist\tyear\n')
        for r in out: f.write('\t'.join(r) + '\n')
