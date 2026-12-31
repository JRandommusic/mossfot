#!/usr/bin/env python3
# Hornea art.h (dibujos de la pagina, arte.js) y snd.h (break y caja en ADPCM de 4 bits) para el firmware.
# uso: tools/bake.py CARPETA_DE_LA_PAGINA   (con arte.js, break.wav, snare.wav y jardin.js)
import sys, json, re, subprocess, numpy as np
from playwright.sync_api import sync_playwright
W = sys.argv[1]
JS = """()=>{const S=[],add=(n,c)=>{const g=c.getContext('2d'),d=g.getImageData(0,0,c.width,c.height).data;let s='';for(let i=0;i<d.length;i+=4)s+=d[i+3]<128?'-':((d[i]<<16|d[i+1]<<8|d[i+2]).toString(36)+',');S.push([n,c.width,c.height,s])};
const[A,B]=escena();add('back',A);add('front',B);
for(let s=0;s<5;s++)for(let k=1;k<5;k++){for(let w=0;w<3;w++)add(`p${s}${k}${w}`,spr(s,k,w,false));add(`d${s}${k}`,spr(s,k,1,true))}
for(const[n,...a]of[['idle0','idle',0,0,0,1],['idle1','idle',1,0,0,1],['blink','idle',0,0,1,1],['sing2','idle',0,2,0,1],['sing3','idle',0,3,0,1],['sing4','idle',0,4,0,1],['water0','water',0,0,0,1],['water2','water',0,2,0,1],['water4','water',0,4,0,1],['sleep','sleep',0,0,0,1]])add('m_'+n,bicho(...a));
for(let a=0;a<4;a++)for(const o of[0,3])add('m_drum'+a+(o?'b':'a'),bicho('drum',a,o,0,1));for(const k of[0,1])for(const h of[0,1])add('k_'+k+h,bateriaD(k,h));
for(const t of['abeja','mariposa','caracol','sapo','buho','pajaro'])for(const f of[0,1])add('c_'+t+f,bichito(t,f,1));
for(const f of[0,1])for(const b of[false,true])add('t_'+(b?'down':'up')+f,trepa(f,b));
for(let i=0;i<7;i++)add('n_'+i,nube(i));return{S,PL,NUB,CLAVE,F,EST}}"""
with sync_playwright() as p:
    b = p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--no-sandbox']); pg = b.new_page(); pg.set_content('<body></body>')
    pg.add_script_tag(path=W + '/arte.js'); D = pg.evaluate(JS); b.close()
pal = {}; out = []; idx = []; names = []
def px(s):
    for m in re.finditer(r'-|([0-9a-z]+),', s): yield None if m.group(0) == '-' else int(m.group(1), 36)
raw = [(n, w, h, list(px(s))) for n, w, h, s in D['S']]
from collections import Counter
C = Counter(c for r in raw for c in r[3] if c is not None)
print('colores', len(C))
keep = [c for c, _ in C.most_common(250)]
near = lambda c: min(range(len(keep)), key=lambda i: sum(((c >> s & 255) - (keep[i] >> s & 255)) ** 2 for s in (16, 8, 0)))
M = {c: near(c) for c in C}
# sprite: por fila, tramos (salto, largo, pixeles); 0,0 termina la fila
for n, w, h, P in raw:
    P = [None if c is None else M[c] for c in P]; rows = [P[y * w:y * w + w] for y in range(h)]
    ys = [y for y in range(h) if any(c is not None for c in rows[y])]; y0, y1 = (ys[0], ys[-1] + 1) if ys else (0, 0)
    idx.append((len(out), w, h, y0, y1 - y0)); names.append(n)
    for y in range(y0, y1):
        x = 0; r = rows[y]
        while x < w:
            s = x
            while x < w and r[x] is None: x += 1
            if x >= w: break
            sk = x - s
            while sk > 254: out += [254, 0]; sk -= 254
            q = x
            while x < w and r[x] is not None and x - q < 254: x += 1
            out += [sk, x - q] + r[q:x]
        out += [255, 0]
def arr(t, n, v, k=24): return f'static const {t} {n}[{len(v)}] = {{\n' + ',\n'.join(','.join(map(str, v[i:i + k])) for i in range(0, len(v), k)) + '};\n'
a = '/* generado por tools/bake.py: no editar */\n#pragma once\n'
a += arr('uint32_t', 'ART_PAL', [f'0x{c:06X}' for c in keep], 10) + arr('uint8_t', 'ART_PX', out, 40)
a += 'typedef struct { uint32_t o; uint8_t w, h, y0, n; } spr_t;\nstatic const spr_t ART[] = {' + ','.join('{%d,%d,%d,%d,%d}' % i for i in idx) + '};\n'
a += 'enum {' + ','.join('A_' + n for n in names) + '};\n'
h2 = lambda s: '0x' + s[1:].upper()
a += '#define NPL %d\nstatic const struct { uint8_t x, y; } PL[NPL] = {%s};\n' % (len(D['PL']), ','.join('{%d,%d}' % (p['x'], p['y']) for p in D['PL']))
a += 'static const struct { float x, y; int8_t l; float d; } NUB[7] = {%s};\n' % ','.join('{%g,%g,%d,%gf}' % (n[0], n[1], n[3], n[4]) if '.' in '%g' % n[4] else '{%g,%g,%d,%d}' % (n[0], n[1], n[3], n[4]) for n in D['NUB'])
a += 'static const struct { float h; uint32_t c[5], m; float a; } CLAVE[8] = {%s};\n' % ','.join('{%rf,{%s},%s,%rf}' % (float(k[0]), ','.join(map(h2, k[1])), h2(k[2]), float(k[3])) for k in D['CLAVE'])
F = D['F']; g = []
for i in range(26): g.append('{' + ','.join(F.get(chr(65 + i), '00000')) + '}')
a += 'static const uint8_t LET[26][5] = {' + ','.join(g) + '};\n'
a += 'static const struct { uint8_t x, y, q; } EST[60] = {' + ','.join('{%d,%d,%d}' % (e[0], e[1], int(e[2] * 255)) for e in D['EST']) + '};\n'
open('app/art.h', 'w').write(a); print('arte', len(out), 'bytes,', len(idx), 'dibujos')
# ---- sonido
ST = [7]
T = [7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767]
IX = [-1,-1,-1,-1,2,4,6,8]
def adpcm(x):
    p = 0; ix = 0; d = []; hp = []; hi = []; rec = []
    for i, s in enumerate(x):
        if i % 128 == 0: hp.append(p); hi.append(ix)
        st = T[ix]; df = int(s) - p; n = 8 if df < 0 else 0; df = abs(df); v = st >> 3
        if df >= st: n |= 4; df -= st; v += st
        if df >= st >> 1: n |= 2; df -= st >> 1; v += st >> 1
        if df >= st >> 2: n |= 1; v += st >> 2
        p = max(-32768, min(32767, p - v if n & 8 else p + v)); ix = max(0, min(88, ix + IX[n & 7])); d.append(n); rec.append(p)
    if len(d) & 1: d.append(0)
    return [d[i] | d[i + 1] << 4 for i in range(0, len(d), 2)], hp, hi, np.array(rec)
o = '/* generado por tools/bake.py. Bateria: muestras de Virtuosity Drums (Versilian Studios), CC0 */\n#pragma once\n' + arr('int16_t', 'ADT', T)
for f, n in (('break', 'BRK'), ('snare', 'SNR')):
    x = np.frombuffer(subprocess.run(['ffmpeg', '-v', 'error', '-i', f'{W}/{f}.wav', '-f', 's16le', '-ac', '1', '-ar', '22050', '-'], capture_output=True).stdout, '<i2')
    d, hp, hi, rec = adpcm(x); e = rec - x; print(f, len(x), 'muestras', len(d) + 3 * len(hp), 'bytes, ruido dB', round(20 * np.log10(e.std() / x.std()), 1))
    o += f'#define {n}_N {len(x)}\n' + arr('uint8_t', n + '_D', d, 40) + arr('int16_t', n + '_P', hp) + arr('uint8_t', n + '_I', hi, 40)
hs = json.loads(re.search(r'const HS=(\[.*?\])', open(W + '/jardin.js').read()).group(1))
o += f'#define NHS {len(hs)}\n' + arr('uint32_t', 'HS', [int(h * 22050) for h in hs])
open('app/snd.h', 'w').write(o)
