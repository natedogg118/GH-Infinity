"""Reads the song table of the wiki's page (wiki/list.wikitext) as rows: year, title, artist, master, game."""
import html, re
def clean(s):
    s = re.sub(r'<!--.*?-->', '', s, flags=re.S)
    s = re.sub(r'<span style="display:\s*none;?">.*?</span>', '', s, flags=re.S | re.I)   # sort keys
    s = re.sub(r'<ref[^>]*/>|<ref.*?</ref>', '', s, flags=re.S)
    s = re.sub(r'\{\{(?:ref|r|ref label|efn|note)\|[^}]*\}\}', '', s, flags=re.I)
    s = re.sub(r'\{\{(?:sort|sortname)\|[^|}]*\|([^}]*)\}\}', r'\1', s, flags=re.I)
    s = re.sub(r'\[\[[^\]|]*\|([^\]]*)\]\]', r'\1', s); s = re.sub(r'\[\[([^\]]*)\]\]', r'\1', s)
    s = re.sub(r"'''?", '', s); s = re.sub(r'<br\s*/?>', ' ', s); s = re.sub(r'<[^>]+>', '', s)
    return re.sub(r'\s+', ' ', html.unescape(s)).strip()
def title(s):   # "Name" or "Name" (Live): the quotes around the name go, quotes inside it stay
    s = s.replace('“', '"').replace('”', '"')
    s = s.rstrip(' ,')
    m = re.fullmatch(r'"(.*)"\s*(\(.*\)|\[.*\])?', s)
    s = (m.group(1) + (' ' + m.group(2) if m.group(2) else '')) if m else s
    return (s.replace('"', '') if s.count('"') % 2 else s).strip()
def rows(path='wiki/list.wikitext'):
    w = open(path).read(); w = re.sub(r'<!--.*?-->', '', w, flags=re.S)
    good, odd = [], []
    for table in re.findall(r'\{\|.*?\n\|\}|\{\|.*\Z', w, flags=re.S):
        for part in re.split(r'\n\|-[^\n]*', table)[1:]:
            part = re.sub(r'\n\|\}\s*\Z', '', part)
            cells = [c for c in re.split(r'\n\s*[|!]|\|\|', '\n' + part.strip('\n'))[1:]]
            cells = [re.sub(r'^\s*(?:scope|style|rowspan|colspan|align|class)\s*=[^|\[{]*\|', '', c) for c in cells]
            if not cells: 
                if part.strip(): odd.append(part.strip()[:160])
                continue
            c = [clean(x) for x in cells]
            m = re.search(r'\{\{\s*(yes|no)', cells[3], re.I) if len(c) == 5 else None
            (good.append((c[0], title(c[1]), c[2], m.group(1).lower() == 'yes', c[4])) if m else odd.append(' ## '.join(x.strip() for x in cells)[:200]))
    return good, odd
if __name__ == '__main__':
    import collections
    g, o = rows(); print(len(g), 'rows', len(o), 'odd')
    for x in o[:14]: print('  ?', x)
    for k, v in collections.Counter(r[4] for r in g).most_common(): print(v, k)
