#!/usr/bin/env python3
"""make.py <out.bin> [sheet.png]: the Modern highway style's own pictures (src/highway_style.cpp), drawn here from nothing.
Each has the place and the size of the game's picture that it stands for, at twice its detail. Grey parts take the lane's
colour from the game's material. Needs numpy, pillow and etcpak.
Little endian: 'GHLANES1', u32 pictures; per picture: name (24 bytes), u16 width, u16 height, u32 levels, u32 packed size,
u32 size; then each one's deflated bytes: DXT5, linear, each level's rows 32 blocks or more apart, 4 KB aligned, 8 in 16."""
import math, os, struct, sys, zlib
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import etcpak
HERE = os.path.dirname(os.path.abspath(__file__)); FONT = HERE + '/../phone/bold.ttf'
W0, H0 = 1200, 760      # a button's top, seen from above
SS = 3                  # drawn larger, then made smaller
SHEAR = (.366, .183, 0, -.183, -.366)   # how far a lane leans: its x over its distance from the vanishing point

def rr(i, r=290):
    q = Image.new('L', (W0, H0), 0); ImageDraw.Draw(q).rounded_rectangle((i, i, W0 - i, H0 - i), max(r - i * .75, 20), fill=255); return q
def vg(a, c):
    t = np.linspace(0, 1, H0)[:, None, None]; a, c = (np.array(v, float) * np.ones(3) for v in (a, c))
    return Image.fromarray(np.broadcast_to((a * (1 - t) + c * t).clip(0, 255), (H0, W0, 3)).astype('uint8'))
def new(): return Image.new('RGBA', (W0, H0), (0, 0, 0, 0))
def slab(a, c, i=0, r=290):
    p = new(); p.paste(vg(a, c), (0, 0), rr(i, r)); return p
def hole(p, i, r=290):
    a = np.asarray(p).copy(); a[..., 3] = (a[..., 3].astype(int) * (255 - np.asarray(rr(i, r)).astype(int)) // 255); return Image.fromarray(a)

class Cell:
    """A picture of cw x ch units; lay() puts a flat drawing in it, tilted as the highway is."""
    def __init__(s, cw, ch, k=2): s.cw, s.ch, s.k = cw, ch, k; s.im = Image.new('RGBA', (cw * k * SS, ch * k * SS), (0, 0, 0, 0))
    def lay(s, im, x, y, w, h, shear=0, t=.965):
        u = s.k * SS; o = shear * h / 2
        q = [(x - w / 2 * t + o, y - h / 2), (x + w / 2 * t + o, y - h / 2), (x + w / 2 - o, y + h / 2), (x - w / 2 - o, y + h / 2)]; A, B = [], []
        for (X, Y), (p, v) in zip(q, [(0, 0), (W0, 0), (W0, H0), (0, H0)]):
            X *= u; Y *= u; A += [[X, Y, 1, 0, 0, 0, -p * X, -p * Y], [0, 0, 0, X, Y, 1, -v * X, -v * Y]]; B += [p, v]
        small = im.resize((W0 // 2, H0 // 2), Image.BOX); A = np.array(A, float); B = np.array(B, float) / 2; A[:, 6:] /= 2
        s.im.alpha_composite(small.transform(s.im.size, Image.PERSPECTIVE, np.linalg.solve(A, B), Image.BICUBIC))
    def done(s):
        a = np.asarray(s.im).astype(float); a[..., :3] *= a[..., 3:] / 255; h, w = a.shape[:2]
        return unmul(a.reshape(h // SS, SS, w // SS, SS, 4).mean((1, 3)))
def unmul(p):
    """Straight colours; an empty texel has its neighbours' colour, so that no dark edge comes in."""
    q = p.copy()
    for _ in range(6):
        e = q[..., 3] < 1; n = sum(np.roll(q, d, ax) for d, ax in ((1, 0), (-1, 0), (1, 1), (-1, 1))); q[e] = n[e] / 4 * .999
    out = q.copy(); a = np.maximum(q[..., 3:], 1e-3); out[..., :3] = (q[..., :3] / a * 255).clip(0, 255); out[..., 3] = p[..., 3]; return out
def mul(p): q = p.copy(); q[..., :3] *= q[..., 3:] / 255; return q

# --- the strike line's buttons: 128 x 64, the middle at (64, 40)
NBX, NBY, NBW, NBH = 64, 40, 116, 43
def nb(draw, sh):
    c = Cell(128, 64); draw(c, lambda p, dy=0, k=1: c.lay(p, NBX, NBY + dy, NBW * k, NBH * k, sh)); return c.done()
def frame(sh): return nb(lambda c, L: L(Image.alpha_composite(slab((225, 228, 232), (118, 122, 130), 6), slab((16, 16, 19), (30, 30, 34), 54))), sh)
def front(sh):
    """The metal's nearer half, over a raised button's wall."""
    p = hole(slab((225, 228, 232), (118, 122, 130), 6), 54); a = np.asarray(p).copy(); a[:H0 * 55 // 100, :, 3] = 0
    return nb(lambda c, L: L(Image.fromarray(a)), sh)
def ring(sh): return nb(lambda c, L: L(hole(slab(255, 175, 66), 158)), sh)
BUTTONS = dict(lt='L2', lb='L1', rb='R1', rt='R2', south='x', east='o', west='s', north='t', dpup='up', dpdown='down', dpleft='left', dpright='right', ls='L3', rs='R3')
def label(i, n, mirror):
    j = new(); d = ImageDraw.Draw(j); X, Y = W0 // 2, H0 // 2; w = (240, 241, 244, 255); k = (18, 18, 22, 255)
    if n in ('x', 'o', 's', 't'):
        d.ellipse((X - 185, Y - 172, X + 185, Y + 172), fill=w)
        if n == 'x':
            for a in (-1, 1): d.line((X - 82, Y - a * 82, X + 82, Y + a * 82), fill=k, width=42)
        if n == 'o': d.ellipse((X - 98, Y - 98, X + 98, Y + 98), outline=k, width=40)
        if n == 's': d.rectangle((X - 84, Y - 84, X + 84, Y + 84), outline=k, width=38)
        if n == 't': d.polygon((X, Y - 122, X + 118, Y + 78, X - 118, Y + 78), fill=k); d.polygon((X, Y - 46, X + 52, Y + 42, X - 52, Y + 42), fill=w)
    elif n in ('up', 'down', 'left', 'right'):      # the pad: an arrow
        d.rounded_rectangle((X - 250, Y - 165, X + 250, Y + 165), 70, fill=w); u, v = dict(up=(0, -1), down=(0, 1), left=(-1, 0), right=(1, 0))[n]
        at = lambda a, b: (X + u * a - v * b, Y + v * a + u * b)
        d.polygon([at(*p) for p in ((132, 0), (0, 118), (0, 46), (-128, 46), (-128, -46), (0, -46), (0, -118))], fill=k)
    else:
        d.rounded_rectangle((X - 250, Y - 165, X + 250, Y + 165), 70, fill=w); f = ImageFont.truetype(FONT, 300); q = f.getbbox(n)
        d.text((X - (q[0] + q[2]) / 2, Y - (q[1] + q[3]) / 2), n, font=f, fill=k)
    if mirror: j = j.transpose(Image.FLIP_LEFT_RIGHT)
    i.alpha_composite(j)
def centre(sh, n=None, mirror=False):
    def draw(c, L):
        p = Image.alpha_composite(slab(5, 9, 158), slab((40, 41, 46), (16, 16, 19), 170))
        if n: label(p, n, mirror)
        L(Image.alpha_composite(slab(60, 40, 66), p))
    return nb(draw, sh)
def full(sh, a): 
    def draw(c, L):
        p = slab(255, 235, 66); q = np.asarray(p).copy(); q[..., 3] = (q[..., 3] * a).astype('uint8'); L(Image.fromarray(q))
    return nb(draw, sh)
def lit(sh):
    """A hit: the whole top bright, its rim nearly white."""
    def draw(c, L): L(slab(255, 235, 66)); L(hole(slab(255, 255, 66), 104))
    return nb(draw, sh)

def neck():
    """The wall under a raised button, as wide as its coloured part: 128 x 16, its lower corners round."""
    y, x = np.mgrid[0:32, 0:256] + .5; w = 116 * .89; dx = np.maximum(np.abs(x / 2 - 64) - (w / 2 - 22), 0) / 22; low = np.sqrt(np.maximum(1 - dx ** 2, 0)) * 16
    p = np.full((32, 256, 4), 255.); p[..., :3] *= (1 - .3 * y / 32)[..., None]; p[..., 3] = np.clip((low - y / 2) * 2 + .5, 0, 1) * (dx < 1) * 255; return p

# --- the notes: 128 x 128, the foot's middle at (64, 100); a star phrase's are the same in 128 x 64
GX, GY, GW, GH = 64, 100, 96, 36
def star(col):
    i = new(); d = ImageDraw.Draw(i); X, Y = W0 // 2, H0 // 2
    d.polygon([(X + (330 if k % 2 == 0 else 140) * math.sin(k * math.pi / 5) * 1.05, Y - (330 if k % 2 == 0 else 140) * math.cos(k * math.pi / 5) * .98) for k in range(10)], fill=col); return i
def note(part, sh, kind='normal', flat=False):
    c = Cell(128, 64 if flat else 128); y = GY - (56 if flat else 0)
    L = lambda p, z, k: c.lay(p, GX, y - z * 1.03, GW * k, GH * k, sh)
    if part == 'base':
        for z in np.arange(0, 4.5, .5): L(slab(*(((176, 178, 184), (150, 152, 158)) if z < 4 else ((244, 245, 248), (222, 224, 228)))), z, 1)
        for z in np.arange(4.5, 13, .5): L(slab(12, 8), z, .965 - .075 * (z - 4.5) / 8)
    if part in ('body', 'tap'):
        for z in np.arange(4.5, 12.5, .5): f = .55 + .37 * (z - 4.5) / 8; L(slab(255 * f + 6, 245 * f), z, .965 - .075 * (z - 4.5) / 8)
        L(slab(255, 235), 12.5, .885)
        if part == 'tap':                            # added to what is there: dark where the cap is
            L(slab(140, 76), 12.6, .80)
            for z in np.arange(12.6, 17.5, .5): L(slab(0, 0), z, .50)
    if part == 'cap':
        if kind == 'normal': L(slab((24, 24, 28), (10, 10, 12)), 12.6, .80)
        if kind == 'hopo':
            p = np.asarray(slab(255, 255)).copy(); p[..., 3] = (p[..., 3] * .55).astype('uint8'); L(Image.fromarray(p), 12.6, .82)
        top, sd = ((255, (232, 234, 238)), ((170, 172, 178), (140, 142, 150))) if kind != 'tap' else (((44, 45, 52), (20, 20, 25)), ((14, 14, 17), (8, 8, 10)))
        if flat: L(star((250, 252, 255, 255) if kind != 'hopo' else (20, 20, 25, 255)), 13.4, .80)
        else:
            for z in np.arange(12.6, 17, .5): L(slab(*sd), z, .50)
            L(slab(*top), 17, .50)
    return c.done()
# --- the open note: 512 x 64, a bar from 18 to 494, its foot's middle at (256, 47)
def bar(part):
    c = Cell(512, 64, 1); s = c.im.size[0] / 512; d = ImageDraw.Draw(c.im)
    def b(y, w, h, col): d.rounded_rectangle(((256 - w / 2) * s, (y - h / 2) * s, (256 + w / 2) * s, (y + h / 2) * s), h * .42 * s, fill=col)
    g = lambda v: (int(v),) * 3 + (255,)
    if part == 'base':
        for z in np.arange(0, 4, .5): b(48 - z, 478, 22, g(165) if z < 3 else g(236))
        for z in np.arange(4, 10, .5): b(48 - z, 468, 20, g(10))
        b(38, 452, 13, (20, 20, 24, 255))
    if part == 'body':
        for z in np.arange(4, 10, .5): b(48 - z, 468 - (z - 4), 20, g(140 + 95 * (z - 4) / 6))
        b(38, 462, 20, g(255)); im = np.asarray(c.im).copy(); m = Image.new('L', c.im.size, 0)
        ImageDraw.Draw(m).rounded_rectangle(((256 - 226) * s, 31.5 * s, (256 + 226) * s, 44.5 * s), 5.5 * s, fill=255)
        im[..., 3] = im[..., 3].astype(int) * (255 - np.asarray(m).astype(int)) // 255; c.im = Image.fromarray(im)
    if part == 'hopo': b(38, 452, 13, g(150))
    return c.done()
# --- a long note's tail: across the lane, the far end at the top
def tail(v, w=64, h=32, k=2):
    p = np.zeros((h * k, w * k, 4)); x = np.abs((np.arange(w * k) + .5) / (w * k) * 2 - 1); soft = lambda a, b: np.clip((x - a) / (b - a), 0, 1)
    edge = soft(.56, .62) * (1 - soft(.84, .90)); mid = 1 - soft(.24, .32); g = .26 + .74 * np.maximum(edge, mid)
    p[..., :3] = (g * v * 255)[None, :, None]; p[..., 3] = (255 * (1 - soft(.86, .92)))[None, :]
    for y in range(6 * k):
        t = 1 - y / (6 * k); lim = .90 - .16 * t * t; p[y, :, 3] *= np.clip((lim - x) / .04, 0, 1); p[y, :, :3] = np.maximum(p[y, :, :3], v * 255 * np.clip(1.5 - y / (2 * k), 0, 1))
    return unmul(mul(p))

# --- a hit: white, added to what is behind in the lane's colour
def light(a): p = np.full(a.shape + (4,), 255.); p[..., 3] = (a * 255).clip(0, 255); return p
def glow():
    """A soft light around a button's top, and its bright outline: 256 x 128, the button 198 wide."""
    y, x = np.mgrid[0:128, 0:256]; qx = np.maximum(np.abs(x - 127.5) - 71, 0); qy = np.maximum(np.abs(y - 63.5) - 9, 0)
    d = np.hypot(qx, qy) - 28; edge = np.clip(np.minimum(np.minimum(x, 255 - x), np.minimum(y, 127 - y)) / 10, 0, 1)
    return light((np.exp(-(d / 2.6) ** 2) * .95 + np.exp(-np.maximum(d, 0) / 9) * .42) * edge)
def smoke(seed):
    """A column, dense at its foot (the picture's lower edge) and torn at its top: 256 x 256."""
    r = np.random.default_rng(seed); f = np.fft.fft2(r.random((256, 256))); fy, fx = np.meshgrid(np.fft.fftfreq(256), np.fft.fftfreq(256), indexing='ij')
    def noise(sx, sy): g = np.real(np.fft.ifft2(f * (np.hypot(fx, fy) > 0) * np.exp(-2 * np.pi ** 2 * ((fx * sx) ** 2 + (fy * sy) ** 2)))); return (g - g.min()) / (g.max() - g.min())
    y, x = np.mgrid[0:256, 0:256]; u = (x / 255 - .5) * 2; v = 1 - y / 255
    n = np.clip((noise(5, 15) * .6 + noise(10, 24) * .4 - .33) * 3.6, 0, 1); w = .5 + .22 * v
    return light(n * np.exp(-(u / w) ** 4) * np.clip((.95 - v) / .5, 0, 1) * np.clip(v / .1, 0, 1) * np.clip((1 - np.abs(u)) / .1, 0, 1))
def spark():
    y, x = np.mgrid[0:32, 0:32]; d = np.hypot((x - 15.5) / 5, (y - 15.5) / 8); return light(np.clip(np.exp(-d ** 2) * 1.5, 0, 1) * (d < 2))

def pictures():
    P = {'none': np.zeros((32, 32, 4))}
    for i in range(3):                              # lanes 4 and 5 are lanes 2 and 1 mirrored by the game
        s = SHEAR[i]; P.update({f'nb_frame{i}': frame(s), f'nb_front{i}': front(s), f'nb_ring{i}': ring(s), f'nb_centre{i}': centre(s), f'nb_lit{i}': lit(s), f'nb_dim{i}': full(s, .42)})
    for b, n in BUTTONS.items():                    # src/song_buttons.h
        for i in range(3):
            for m in (0, 1): P[f'nb_{b}{i}{"m" if m else ""}'] = centre(SHEAR[i], n, bool(m))
    for i, s in enumerate(SHEAR):
        P.update({f'gem_base{i}': note('base', s), f'gem_body{i}': note('body', s), f'gem_tap{i}': note('tap', s)})
        P.update({f'gem_cap_{k}{i}': note('cap', s, k) for k in ('normal', 'hopo', 'tap')})
        P.update({f'star_base{i}': note('base', s, flat=True), f'star_body{i}': note('body', s, flat=True), f'star_tap{i}': note('tap', s, flat=True)})
        P.update({f'star_cap_{k}{i}': note('cap', s, k, True) for k in ('normal', 'hopo', 'tap')})
    P.update({f'open_{k}': bar(k) for k in ('base', 'body', 'hopo')}); P.update({'tail': tail(1), 'tail_dead': tail(.4), 'tail_wide': tail(1, 256, 128, 1)})
    P['nb_neck'] = neck()
    P.update({'fx_glow': glow(), 'fx_smoke0': smoke(4), 'fx_smoke1': smoke(9), 'fx_spark': spark()})
    return P
def pack(p):
    out = b''; levels = 0; m = mul(p); up = lambda a, b: (a + b - 1) // b * b
    while True:
        h, w = m.shape[:2]; im = unmul(m).round().clip(0, 255).astype('uint8')
        d = np.frombuffer(etcpak.compress_bc3(im.tobytes(), w, h), 'uint8').reshape(h // 4, w // 4 * 16); pitch = up(w // 4, 32) * 16
        q = np.zeros((up(up(h // 4, 32) * pitch, 4096) // pitch, pitch), 'uint8'); q[:h // 4, :d.shape[1]] = d
        out += q.reshape(-1, 2)[:, ::-1].tobytes()
        if min(w, h) <= 16 or levels == 3: return out, levels
        m = m.reshape(h // 2, 2, w // 2, 2, 4).mean((1, 3)); levels += 1
if __name__ == '__main__':
    P = pictures(); head = b''; body = b''; total = 0
    for n, p in P.items():
        d, lv = pack(p); o = zlib.compressobj(9, zlib.DEFLATED, -15, 9); z = o.compress(d) + o.flush(); total += len(d)
        head += struct.pack('<24s2H3I', n.encode(), p.shape[1], p.shape[0], lv, len(z), len(d)); body += z
    open(sys.argv[1], 'wb').write(b'GHLANES1' + struct.pack('<I', len(P)) + head + body); print(len(P), 'pictures', total, 'bytes', len(body), 'packed')
    if len(sys.argv) > 2:                           # what the game puts together, in its order
        COL = np.array(((0, 1, 0), (1.2, 0, 0), (1.15, 1, 0), (0, .6, 1.5), (1.3, .7, 0)))
        def over(dst, n, col=(1, 1, 1), flip=False, add=False):
            p = P[n][:, ::-1] if flip else P[n]; a = p[..., 3:] / 255; c = (p[..., :3] * col).clip(0, 255); dst[:] = np.minimum(dst + c * a, 255) if add else dst * (1 - a) + c * a
        S = np.zeros((128 * 4 + 256 * 5 + 160, 1290, 3)) + (40, 42, 50)
        for i in range(5):
            j, f = min(i, 4 - i), i > 2; x = i * 258
            for r, t in enumerate((('nb_frame', f'nb_{("lt", "lb", "rb", "rt", "south")[i]}{j}{"m" if f else ""}', 'nb_ring'), ('nb_frame', None, 'nb_ring', 'nb_dim'), ('nb_frame', 'nb_centre', 'nb_ring', 'nb_lit'), ('nb_frame', 'nb_centre', 'nb_ring', 'nb_front'))):
                D = S[r * 128:r * 128 + 128, x:x + 256]
                for n in t:
                    if n: over(D, n if n[-1] == 'm' or n[-1].isdigit() else n + str(j), (1, 1, 1) if n[3:6] not in ('rin', 'dim', 'lit') else COL[i] * (.5 if r == 1 else .8 if n == 'nb_ring' else 1), f)
            for r, k in enumerate(('normal', 'hopo', 'tap')):
                D = S[512 + r * 256:768 + r * 256, x:x + 256]; over(D, f'gem_base{i}'); 
                if k != 'tap': over(D, f'gem_body{i}', COL[i])
                over(D, f'gem_cap_{k}{i}')
                if k == 'tap': over(D, f'gem_tap{i}', COL[i], add=True)
            for r, k in enumerate(('normal', 'hopo', 'tap')):
                D = S[1280 + r * 128:1408 + r * 128, x:x + 256]; over(D, f'star_base{i}'); over(D, f'star_body{i}', COL[i]); over(D, f'star_cap_{k}{i}')
            over(S[1700:1764, x:x + 128], 'tail', COL[i])
        D = S[1764:1828, 0:512]; over(D, 'open_base'); over(D, 'open_body', (.5, 0, .75))
        Image.fromarray(S.astype('uint8')).save(sys.argv[2])
