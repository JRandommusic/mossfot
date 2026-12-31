/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Tomas Hepner (JRNDM) */
/* Mossfot: el jardin, la pantalla y los controles. El sonido esta en eng.h; los dibujos, en art.h. */
#include "art.h"
#include "eng.h"
#define SW 240
#define SH 217
#define TICK 83u                             /* ms por paso del jardin */

/* ---------------------------------------------------------------- estado --- */
typedef struct { int8_t s; uint8_t rsv[3]; float g, w; } plant_t;      /* especie -1 vacio, crecimiento 0..4, agua 0..1 */
#define MAGIC 0x4D4F5331u
static struct { uint32_t magic; plant_t p[NPL]; float hora; uint8_t knob[8]; } sv;
enum { K_FILT, K_RATE, K_SNARE, K_SPACE, K_TONE, K_GLIDE, K_PITCH, K_DRIVE, NK };
static const char *const KN[NK] = {"FILTER", "RATE", "SNARE", "SPACE", "BASS", "GLIDE", "PITCH", "DRIVE"};
static const char *const SPN[5] = {"BELLFLOWER", "BAMBOO", "FERN", "CACTUS", "WILLOW"};
static const char *const FAN[4] = {"DAWN", "DAY", "DUSK", "NIGHT"};
static const float DRY[5] = {.012f, .013f, .013f, .004f, .01f}, PER[5] = {15, 10, 22, 18, 27};
static const int8_t ESC[4][5] = {{0, 2, 4, 7, 9}, {0, 2, 4, 7, 11}, {0, 2, 5, 7, 9}, {-3, 0, 2, 5, 7}};
static const uint8_t BASEN[5] = {72, 60, 60, 72, 36};
static float pn[NPL], ult = -9, boca;        /* proxima nota de cada planta; ultima; hasta cuando canta (s) */
static int8_t pf[NPL];
static uint32_t rs = 0xBADC0DEu, tk, tick_at;
static int cur, sp, tor = -1, golpe, pum, gol_seen, sing_seen;
static float nub, salto = -1, T;             /* nubes 0..1; hora buscada; segundos del jardin */
static struct { float x, y; int st, t, go, dir, vu; } G = {141, 163, 0, 0, -1, 1, 0};
enum { G_IDLE, G_WALK, G_WATER, G_SLEEP, G_DRUM };
#define KX 141
#define KY 163
static float kit;                            /* la bateria: 0 bajo tierra, 1 afuera */
static int tq[3];                            /* cuadros que faltan del golpe: bombo, caja, platillo */
static uint32_t tq_v[3];
static int rg = -1, rg_t;                    /* la nubecita que riega mientras el toca */
static int q[NPL], nq;
static struct { float x, y, a, tx, ty; int d, st, t, p, ul; } ca = {112, 138, 0, 150, 128, 1, 0, 0, -1, -1};
enum { S_PASEA, S_VA, S_MIRA, S_SUBE, S_ARRIBA, S_BAJA };
static struct { float x, y; int go, n, dir; } ab[2] = {{-20, 90, -1, 0, 1}, {260, 70, -1, 0, 1}};
static struct { float x, y, v; int t; uint32_t c; } mo[80];
static uint32_t nmo;
static struct { int16_t x, y, e; } dr[64];
static uint32_t ndr;
static int vp, vs, vb;                       /* bocas del pajaro, el sapo y el buho */
static uint8_t fxon[6];                      /* cinco efectos y DRIFT */
static float dn;

static uint32_t ru(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static float rf(void) { return (float)(ru() >> 8) * 5.9604645e-8f; }
static int ri(int n) { return (int)(rf() * (float)n) % n; }
static float mn(float a, float b) { return a < b ? a : b; }
static float mx(float a, float b) { return a > b ? a : b; }
static int iround(float x) { return (int)fm_floorf(x + .5f); }
static float dist(float x, float y) { return fm_sqrtf(x * x + y * y + 1e-9f); }
static int fase(void) { float h = sv.hora; return h < .12f ? 0 : h < .42f ? 1 : h < .58f ? 2 : h < .95f ? 3 : 0; }
static float nota(int o, int j) { return hz((float)(o + ESC[fase()][j % 5] + 12 * (j / 5))); }

/* -------------------------------------------------------- sonido, ordenes --- */
static void tono(int tr, float f0, float f1, float in, float d, float v, float pan, float am)
{ cmd_t c = {C_TONE, (uint8_t)tr, 0, 0, (int32_t)(in * SR), {f0, f1, d, v, fm_clampf(pan, -1, 1), am}}; eng_cmd(c); }
static float grid(uint32_t n)                /* segundos hasta el proximo multiplo de n semicorcheas; 0 sin ritmo */
{ uint32_t s = es.step, w = (n - s % n) % n; return ep.beat ? ((float)es.next + (float)w * STEP_LEN[ep.beat]) / SR : 0; }
static int trasp(void) { static const int8_t TR[5] = {-12, -5, 0, 5, 12}; int i = sv.knob[K_PITCH] / 20; return TR[i > 4 ? 4 : i]; }
static float silaba(float in, float d, int n, int a, int b, int c, float v)
{
    int j[3] = {a, b, c}, i, tr = trasp(); cmd_t m = {C_SYL, (uint8_t)ri(4), (uint8_t)ri(4), (uint8_t)n, (int32_t)(in * SR), {0, 0, 0, d, v, fm_exp2f((float)tr / 40.0f)}};
    for (i = 0; i < 3; i++) m.v[i] = (float)(65 + tr + ESC[fase()][j[i] % 5] + 12 * (j[i] / 5));
    eng_cmd(m); return in + d * .92f;
}
enum { SG_CORTA, SG_LARGA, SG_QUEJA, SG_ZZZ };
static int salta(int j) { static const int8_t P[6] = {-3, -2, -1, 1, 2, 3}; int p = P[ri(6)], k = j + p; return k < 0 || k > 7 ? j - p : k; }
static void canta(int k)
{
    /* cada canto se inventa en el momento: silabas, notas, duraciones y respiros. Nunca arranca dos veces seguidas en la misma nota */
    static int ulj = -1; int n = k == SG_LARGA ? 3 + ri(4) : k == SG_CORTA ? 1 + ri(3) : 1, s, j; float f; if (T < boca) return; f = ep.beat ? grid(4) : .08f;
    do j = k == SG_ZZZ ? ri(3) : k == SG_QUEJA ? 2 + ri(4) : ri(6); while (j == ulj);
    ulj = j;
    for (s = 0; s < n; s++) {
        int fin = s == n - 1, q[3], i, m; float r = rf(), d; m = k == SG_ZZZ ? 1 : k == SG_QUEJA ? 2 + ri(2) : fin ? 1 + ri(3) : r < .5f ? 1 : r < .85f ? 2 : 3;
        q[0] = q[1] = q[2] = j; for (i = 1; i < m; i++) { j = k == SG_QUEJA ? (j > 0 ? j - 1 : 0) : salta(j); q[i] = j; }
        d = k == SG_ZZZ ? 2.2f + rf() : k == SG_QUEJA ? 2 + rf() : fin ? 2.4f + rf() * 1.6f : m == 1 && rf() < .4f ? .8f + rf() * .5f : 1.3f + rf() * 1.4f;
        f = silaba(f, d, m, q[0], q[1], q[2], k == SG_ZZZ ? .08f : .42f); if (k == SG_LARGA && !fin) f += rf() < .3f ? .7f : rf() * .35f; j = salta(j);
    }
    boca = T + f;
}
static void efecto(int k, int on, float in) { cmd_t c = {C_FX, (uint8_t)k, 0, 0, (int32_t)(in * SR), {on ? 1.0f : 0.0f}}; const int8_t *S = ESC[fase()];
    if (k == FX_RE && on) { ep.reso[0] = hz((float)(48 + S[0])); ep.reso[1] = hz((float)(48 + S[2])); ep.reso[2] = hz((float)(60 + S[3])); } eng_cmd(c); }
static float filtro(void) { float v = (float)sv.knob[K_FILT] - 50; return fm_fabsf(v) < 5 ? 0 : (v < 0 ? v + 5 : v - 5) / 45.0f; }
static void perillas(void) { ep.drive = .36f + .64f * (float)sv.knob[K_DRIVE] / 100; ep.filt = filtro(); ep.rate = (uint8_t)(sv.knob[K_RATE] / 20 > 4 ? 4 : sv.knob[K_RATE] / 20); ep.sdec = (float)sv.knob[K_SNARE] / 100; ep.space = (float)sv.knob[K_SPACE] / 100; ep.tone = (float)sv.knob[K_TONE] / 100; ep.glide = (float)sv.knob[K_GLIDE] / 100; }

/* ------------------------------------------------------------- el jardin --- */
static void mota(float x, float y, float v, int t, uint32_t c) { if (nmo < 80) { mo[nmo].x = x; mo[nmo].y = y; mo[nmo].v = v; mo[nmo].t = t; mo[nmo].c = c; nmo++; } }
static void suena(int i)
{
    static const uint32_t MC[5] = {0xD9C7EC, 0xC5DD8A, 0xA9DCC0, 0xF6E2A0, 0xA9D4DC};
    plant_t *p = &sv.p[i]; int k = (int)p->g, s = p->s, j, x = i % 5, y = PL[i].y < 105 ? 0 : PL[i].y < 135 ? 1 : 2, n = k > 2 ? 2 : 1, len = s == 2 || s == 4; float t0, st;
    if (k < 1 || p->w < .05f) return;
    pf[i] = 8; golpe = 4; t0 = ep.beat ? grid(len ? 8 : 2) : .02f; st = ep.beat ? STEP_LEN[ep.beat] / SR * (len ? 8 : 3) : len ? 1.8f : .5f + .12f * (float)x;
    for (j = 0; j < n; j++) { int d = x + j * 2 + (k > 1 && rf() < .4f); cmd_t c = {C_PLANT, (uint8_t)s, 0, 0, (int32_t)((t0 + (float)j * st) * SR), {(float)(BASEN[s] + ESC[fase()][d % 5] + 12 * (d / 5) + (y == 0 && BASEN[s] == 60 ? 12 : 0)), .35f + .65f * p->w, .3f + .25f * (float)k, ((float)PL[i].x - 120) / 110}}; eng_cmd(c); }
    for (j = 0; j < k + 1; j++) mota((float)PL[i].x + rf() * 16 - 8, (float)PL[i].y - 10 - rf() * (float)k * 9, .5f + rf() * .5f, 24 + ri(14), MC[s]);
}
static void agua(int i, float a) { if (sv.p[i].s >= 0) sv.p[i].w = mn(1, sv.p[i].w + a); }
static void despierta(void) { if (G.st == G_SLEEP) G.st = G_IDLE; G.t = 0; }
static void pide(int i) { int k; for (k = 0; k < nq; k++) if (q[k] == i) return; if (nq < NPL) q[nq++] = i; }
static void saca_q(int i) { int k, n = 0; for (k = 0; k < nq; k++) if (q[k] != i) q[n++] = q[k]; nq = n; }

#define LL 36
#define FI 336
#define AB 396
static void tormenta(void)                   /* se nubla (3 s), llueve (25 s), despeja (5 s) */
{
    float u; if (tor < 0) { nub = 0; ep.rain = 0; return; }
    tor++; if (tor < FI && G.st == G_IDLE && G.t > 100) G.t = 100;
    if (tor < LL) { u = (float)tor / LL; nub = u * u * (3 - 2 * u); } else if (tor < FI) nub = 1; else { u = mx(0, 1 - (float)(tor - FI) / (AB - FI)); nub = u * u * (3 - 2 * u); }
    if (tor == 20) { cmd_t c = {C_THUNDER, 0, 0, 0, 0, {.025f}}; eng_cmd(c); }
    if (tor == LL + 170) { cmd_t c = {C_THUNDER, 0, 0, 0, 0, {.015f}}; eng_cmd(c); }
    if (tor == LL - 6) ep.rain = 1;
    if (tor == FI - 24) ep.rain = 0;
    if (tor == LL + 50) canta(SG_LARGA);
    if (tor >= LL && tor < FI) { int i; float c = 5 * mn(1, mn((float)(tor - LL) / 70, (float)(FI - tor) / 50)); if ((tor - LL) % 8 == 0) for (i = 0; i < NPL; i++) agua(i, .05f);
        for (i = 0; (float)i < c; i++) if ((c - (float)i >= 1 || rf() < c - (float)i) && ndr < 64) { dr[ndr].x = (int16_t)ri(240); dr[ndr].y = (int16_t)(34 + ri(24)); dr[ndr].e = (int16_t)(70 + ri(120)); ndr++; }
        if (rf() < .05f) { float f = nota(72, ri(6)); tono(0, f, f, 0, 1.2f, .008f, rf() * 1.4f - .7f, 0); } }
    if (tor >= AB) tor = -1;
}
static int alto(int i) { static const uint8_t H[5] = {0, 9, 18, 27, 38}; return sv.p[i].s >= 0 ? H[(int)sv.p[i].g] : 0; }
static void caracol(void)
{
    float dx, dy, d; int i; ca.t++;
    if (ca.st == S_PASEA || ca.st == S_VA) {
        if (ca.p >= 0 && alto(ca.p) < 9) { ca.p = -1; ca.st = S_PASEA; }
        dx = ca.tx - ca.x; dy = ca.ty - ca.y; d = dist(dx, dy);
        if (d < 1) { if (ca.st == S_VA) { ca.st = S_SUBE; ca.a = 0; } else { ca.st = S_MIRA; ca.t = 0; } }
        else { float v = .16f + .07f * fm_sinf((float)(tk % 25000u) * .25f); if (fm_fabsf(dx) > 4) ca.d = dx < 0 ? -1 : 1; ca.x += dx / d * v; ca.y += dy / d * v * .7f; }
        return;
    }
    if (ca.st == S_MIRA) {
        int c[NPL], n = 0; if (ca.t < 50) return;
        for (i = 0; i < NPL; i++) if (alto(i) >= 18 && i != ca.ul) c[n++] = i;
        ca.t = 0;
        if (n && rf() < .6f) { ca.p = ca.ul = c[ri(n)]; ca.st = S_VA; ca.tx = PL[ca.p].x + 2; ca.ty = PL[ca.p].y + 1; }
        else { float a = rf() * 6.28f, r = fm_sqrtf(rf()); ca.p = -1; ca.st = S_PASEA; ca.tx = 120 + fm_cosf(a) * r * 72; ca.ty = 130 + fm_sinf(a) * r * 25; }
        return;
    }
    if (alto(ca.p) < 9) { ca.st = S_MIRA; ca.a = 0; ca.t = 0; ca.p = -1; return; }
    if (ca.st == S_SUBE) { ca.a += .11f + .05f * fm_sinf((float)(tk % 25000u) * .25f); if (ca.a >= (float)alto(ca.p)) { ca.st = S_ARRIBA; ca.t = 0; } }
    else if (ca.st == S_ARRIBA) { ca.a = mn(ca.a, (float)alto(ca.p)); if (ca.t > 200) ca.st = S_BAJA; }
    else if ((ca.a -= .14f) <= 0) { ca.a = 0; ca.p = -1; ca.st = S_MIRA; ca.t = 20; }
}
enum { H_ABEJA = 1, H_MARI = 2, H_PAJ = 4, H_SAPO = 8, H_BUHO = 16, H_LUCI = 32 };
static int hay(void) { int f = fase(), n = nub > .45f; return (f == 1 && !n ? H_ABEJA : 0) | (f < 2 && !n ? H_MARI : 0) | (f == 0 || (f == 1 && sv.hora < .2f) ? H_PAJ : 0) | (f > 1 || n ? H_SAPO : 0) | (f == 3 ? H_BUHO : 0) | (f > 1 ? H_LUCI : 0); }
static float mxx(void) { return 120 + fm_sinf((float)(tk % 57120u) * .011f) * 88; }
static float mxy(void) { return 66 + fm_sinf((float)(tk % 57120u) * .037f) * 26; }
static void fauna(void)
{
    int h = hay(), i, j;
    for (i = 0; i < 2; i++) {
        if (!(h & H_ABEJA)) { ab[i].go = -1; ab[i].x = fm_clampf(ab[i].x + (ab[i].x > 120 ? 2 : -2), -20, 260); continue; }
        if (ab[i].go < 0 || sv.p[ab[i].go].s < 0) { int c[NPL], n = 0; for (j = 0; j < NPL; j++) if (sv.p[j].s >= 0 && sv.p[j].g >= 2) c[n++] = j; ab[i].go = n ? c[ri(n)] : -1; ab[i].n = 0; if (!n) continue; }
        { plant_t *p = &sv.p[ab[i].go]; float dx = (float)PL[ab[i].go].x + 4 - ab[i].x, dy = (float)PL[ab[i].go].y - 8 - p->g * 9 - ab[i].y, d = dist(dx, dy);
          if (d > 3) { float t = (float)(tk % 6283u); ab[i].dir = dx < 0 ? -1 : 1; ab[i].x += dx / d * 2.2f + fm_sinf(t * .5f) * .8f; ab[i].y += dy / d * 2.2f + fm_cosf(t * .4f) * .8f; }
          else if (++ab[i].n == 4) { float f = nota(72, ri(5)); p->g = mn(4, p->g + .12f); tono(0, f, f, 0, 1.2f, .012f, (ab[i].x - 120) / 140, 0); for (j = 0; j < 5; j++) mota(ab[i].x, ab[i].y, -.3f, 12 + ri(12), 0xE6C04F); }
          else if (ab[i].n > 26) ab[i].go = -1; }
    }
    if ((h & H_MARI) && tk % 410u == 0) for (j = 0; j < 2; j++) tono(0, nota(84, j * 2), nota(84, j * 2), (float)j * .4f, 1.6f, .012f, .3f, 0);
    caracol(); if (tk % 390u == 40) { float f = nota(48, ri(3)); tono(0, f, f, 0, 4, .035f, (ca.x - 120) / 140, 0); }
    if ((h & H_PAJ) && tk % 310u == 10) { int n = 2 + ri(3), b = ri(5); vp = 9; for (j = 0; j < n; j++) { float z = nota(84, (b + j * 2) % 7); tono(0, z * 1.25f, z, (float)j * .19f, .16f, .012f, -.6f, 0); } }
    if ((h & H_SAPO) && tk % 360u == 30) { float z = nota(48, ri(3)); vs = 10; tono(1, z, z * .95f, 0, .5f, .05f, -.3f, 19); }
    if ((h & H_BUHO) && tk % 430u == 70) { float z = nota(60, ri(3)); vb = 16; tono(0, z, z * .97f, 0, .5f, .04f, -.6f, 0); tono(0, z * .98f, z * .84f, .7f, 1.3f, .045f, -.6f, 0); }
    if (fase() == 3 && tor < 0 && tk % 95u == 0) for (j = 0; j < 3; j++) tono(0, 4100, 4050, (float)j * .055f, .04f, .0025f, .7f, 0);
    if ((h & H_LUCI) && tk % 170u == 0) { float f = nota(84, ri(6)); tono(0, f, f, 0, 2.6f, .01f, rf() * 1.6f - .8f, 0); }
    vp--; vs--; vb--;
}
static void bateria(void)
{
    uint32_t v[3] = {es.k, es.s, es.h}; int i; float a = kit;
    for (i = 0; i < 3; i++) { tq[i]--; if (v[i] != tq_v[i]) { tq_v[i] = v[i]; tq[i] = 2; } }
    if (ep.beat == 2 && kit <= 0) { cmd_t c = {C_THUNDER, 0, 0, 0, 0, {.012f}}; eng_cmd(c); }
    kit = ep.beat == 2 ? mn(1, kit + 1.0f / 18) : mx(0, kit - 1.0f / 14);
    if (kit > a || kit < a) for (i = 0; i < 8; i++) { static const uint32_t C[3] = {0xE0B48C, 0xC08A66, 0xC5DD8A}; mota(KX + (rf() - .5f) * 84, KY - 1, 1.2f + rf() * 3, 15 + ri(4), C[ri(3)]); }
    if (G.st == G_DRUM && rg < 0) {
        if (nq) { rg = q[0]; for (i = 1; i < nq; i++) q[i - 1] = q[i]; nq--; }
        else { float b = .22f; for (i = 0; i < NPL; i++) if (sv.p[i].s >= 0 && sv.p[i].w < b) { b = sv.p[i].w; rg = i; } }
        rg_t = 0; if (rg >= 0) { cmd_t c = {C_POUR, 0, 0, 0, 0, {((float)PL[rg].x - 120) / 110}}; eng_cmd(c); }
    }
    if (rg >= 0) { if (++rg_t > 8 && rg_t % 5 == 0) agua(rg, .17f); if (rg_t > 34 || sv.p[rg].s < 0) rg = -1; }
}
static void jardinero(void)
{
    int i; G.t++;
    if (G.st == G_DRUM) { if (ep.beat != 2) { G.st = G_IDLE; G.t = 0; } return; }
    if (ep.beat == 2 && (G.st == G_IDLE || G.st == G_SLEEP)) {
        float dx = KX - G.x, dy = 154 - G.y, d = dist(dx, dy); G.st = G_IDLE;
        if (d > 3) { G.vu = 1; if (fm_fabsf(dx) > 1) G.dir = dx < 0 ? -1 : 1; G.x += dx / d * 2.4f; G.y += dy / d * 2.4f; }
        else { G.vu = 0; G.x = KX; G.y = 154; G.dir = 1; if (kit > .8f) { G.st = G_DRUM; canta(SG_CORTA); } }
        return;
    }
    if (G.st == G_WATER) { if (G.t % 5 == 0) agua(G.go, .17f); if (G.t > 20) { G.st = G_IDLE; G.t = 0; G.go = -1; } return; }
    if (G.go < 0) {
        if (nq) { G.go = q[0]; for (i = 1; i < nq; i++) q[i - 1] = q[i]; nq--; }
        else { float b = .22f; for (i = 0; i < NPL; i++) if (sv.p[i].s >= 0 && sv.p[i].w < b) { b = sv.p[i].w; G.go = i; } }
        if (G.go >= 0) { if (sv.p[G.go].s >= 0 && sv.p[G.go].w < .06f) canta(SG_QUEJA); G.st = G_WALK; G.t = 0; }
    }
    if (G.st == G_WALK) {
        float tx, ty, dx, dy, d; int side; if (G.go < 0 || sv.p[G.go].s < 0) { G.st = G_IDLE; G.go = -1; return; }
        side = (float)PL[G.go].x > G.x ? 1 : -1; tx = (float)(PL[G.go].x - side * 30); ty = (float)(PL[G.go].y + 4); dx = tx - G.x; dy = ty - G.y; d = dist(dx, dy);
        if (d < 3) { cmd_t c = {C_POUR, 0, 0, 0, 0, {(G.x - 120) / 110}}; G.x = tx; G.y = ty; G.dir = side; G.st = G_WATER; G.t = 0; eng_cmd(c); if (rf() < .5f) canta(SG_CORTA); }
        else { if (fm_fabsf(dx) > 1) G.dir = dx < 0 ? -1 : 1; G.x += dx / d * 2.4f; G.y += dy / d * 2.4f; }
        return;
    }
    G.vu = 0;
    if (G.st == G_IDLE && G.t > 12) { float dx = 141 - G.x, dy = 163 - G.y, d = dist(dx, dy); if (d > 3) { G.vu = 1; if (fm_fabsf(dx) > 1) G.dir = dx < 0 ? -1 : 1; G.x += dx / d * 2.4f; G.y += dy / d * 2.4f; } }
    if (G.t > 150 && G.st == G_IDLE) { G.st = G_SLEEP; G.t = 0; }
    if (G.st == G_SLEEP && G.t % 520 == 20) canta(SG_ZZZ);
}
static void deriva(void)                     /* DRIFT: el jardin toca los efectos solo */
{
    float b = STEP_LEN[ep.beat] * 4 / SR; int k; if (!fxon[5]) return;
    ep.filt = fm_clampf(filtro() + .5f * fm_sinf(T * .13f) * fm_sinf(T * .051f + 1), -1, 1); if (T < dn) return;
    if (dn > 0) { static const uint8_t O[7] = {FX_ST, FX_SC, FX_RE, FX_GA, FX_WA, FX_RE, FX_WA}; k = O[ri(7)]; if (!fxon[k]) { float in = ep.beat ? grid(4) : .05f, d = b * (k == FX_WA || k == FX_RE ? 4.0f : (float)(1 + ri(2))); efecto(k, 1, in); efecto(k, 0, in + d); } }
    dn = T + b * (ep.beat ? 4 + rf() * 6 : 2 + rf() * 4);
}
static void paso(void)
{
    uint32_t i, n; int p; float viva = 0;
    tk++; T += (float)TICK * .001f; golpe--; pum--; tormenta(); deriva();
    if ((int)es.hits != gol_seen) { gol_seen = (int)es.hits; pum = 2; mota(132 + rf() * 16 - 8, 172, .7f, 16, 0xF0D793); }
    if ((int)es.sing != sing_seen) { sing_seen = (int)es.sing; canta(SG_CORTA); }
    sv.hora += salto >= 0 ? .008f : 1.0f / 2900; if (sv.hora >= 1) sv.hora -= 1; if (salto >= 0 && fm_fabsf(sv.hora - salto) < .0085f) salto = -1;
    fauna();
    for (i = 0, n = 0; i < ndr; i++) { dr[i].y = (int16_t)(dr[i].y + 11); if (dr[i].y < dr[i].e) dr[n++] = dr[i]; } ndr = n;
    for (i = 0, n = 0; i < nmo; i++) { mo[i].y -= mo[i].v; if (--mo[i].t > 0) mo[n++] = mo[i]; } nmo = n;
    for (p = 0; p < NPL; p++) { plant_t *a = &sv.p[p]; if (a->s < 0) continue; pf[p]--; a->w = mx(0, a->w - DRY[a->s] / 12); if (a->w > .15f) a->g = mn(4, a->g + .012f); else if (a->w == 0) a->g = mx(.4f, a->g - .002f);
        if (a->g >= 1 && a->w > .05f) viva += .25f;
        if (T >= pn[p] && T - ult > 1.3f) { suena(p); pn[p] = T + PER[a->s] * (1 + (float)p * .037f) / (a->g > 3 ? 1.15f : 1) * (.85f + rf() * .3f); ult = T; } }
    ep.plants = mn(1, viva); if (tk % 640u == 600 && viva > 0 && G.st != G_SLEEP) canta(SG_LARGA);
    bateria(); jardinero();
}

/* ------------------------------------------------------------- el dibujo --- */
static uint16_t lut[256];
static uint16_t c565(uint32_t c) { return RGB(c >> 16 & 255u, c >> 8 & 255u, c & 255u); }
static uint32_t mez(uint32_t a, uint32_t b, float t) { int i; uint32_t o = 0, k = (uint32_t)(fm_clampf(t, 0, 1) * 256.0f); for (i = 0; i < 24; i += 8) o |= (((a >> i & 255u) * (256u - k) + (b >> i & 255u) * k) >> 8) << i; return o; }
static uint32_t mul(uint32_t a, uint32_t b) { int i; uint32_t o = 0; for (i = 0; i < 24; i += 8) o |= ((a >> i & 255u) * (b >> i & 255u) / 255u) << i; return o; }
static void mk_lut(uint32_t luzc, uint32_t mix, float t) { uint32_t i; for (i = 0; i < sizeof ART_PAL / 4; i++) lut[i] = c565(mul(t > 0 ? mez(ART_PAL[i], mix, t) : ART_PAL[i], luzc)); }
static int alza;                             /* el jardin se dibuja 10 filas mas arriba, para que entre la tierra */
static void px(int x, int y, uint32_t c, int w, int h) { uint16_t k = c565(c); int i, j; y -= alza; for (j = y < 0 ? 0 : y; j < y + h && j < SH; j++) for (i = x < 0 ? 0 : x; i < x + w && i < SW; i++) cv_px[j * SW + i] = k; }
static uint32_t lz;                          /* luz de la hora: los dibujos hechos a mano tambien la reciben */
static void pl(int x, int y, uint32_t c, int w, int h) { px(x, y, mul(c, lz), w, h); }
static void mezcla(int y, int x0, int x1, uint16_t c, uint32_t a)   /* a 0..32 sobre lo que hay */
{ uint32_t s = (c | (uint32_t)c << 16) & 0x07E0F81Fu; int x; y -= alza; if (y < 0 || y >= SH) return; if (x0 < 0) x0 = 0; if (x1 > SW) x1 = SW; for (x = x0; x < x1; x++) { uint32_t d = cv_px[y * SW + x]; d = (d | d << 16) & 0x07E0F81Fu; d = (d + (((s - d) * a) >> 5)) & 0x07E0F81Fu; cv_px[y * SW + x] = (uint16_t)(d | d >> 16); } }
static void ell(float cx, float cy, float rx, float ry, uint32_t c, uint32_t a) { int y, r = (int)ry + 1; uint16_t k = c565(c); for (y = -r; y <= r; y++) { float q = 1 - (float)(y * y) / (ry * ry); int w; if (q < 0) continue; w = iround(rx * fm_sqrtf(q)); mezcla(iround(cy) + y, iround(cx) - w, iround(cx) + w + 1, k, a); } }
static int suelo = 999;                      /* los dibujos se cortan en esta fila: lo de abajo sigue bajo tierra */
static void spr(int id, int x, int y, int flip)
{
    const spr_t *s = &ART[id]; const uint8_t *p = ART_PX + s->o; int r;
    for (r = 0; r < s->n; r++) { int cx = 0, yy = y + s->y0 + r - alza; uint16_t *row = cv_px + yy * SW; int in = yy >= 0 && yy < SH && yy + alza < suelo;
        for (;;) { int sk = *p++, n = *p++, i; if (sk == 255) break; cx += sk; if (in) for (i = 0; i < n; i++) { int xx = flip ? x + s->w - 1 - cx - i : x + cx + i; if (xx >= 0 && xx < SW) row[xx] = lut[p[i]]; } p += n; cx += n; } }
}
static int nativo;                           /* 1: la escena, en RGB565 comun; se da vuelta para la pantalla al final */
static void letras(const char *s, int x, int y, uint32_t c) { if (nativo) y -= alza; for (; *s; s++, x += 8) if (*s >= 'A' && *s <= 'Z') { int j, i; for (j = 0; j < 5; j++) for (i = 0; i < 3; i++) if (LET[*s - 'A'][j] >> (2 - i) & 1) { uint16_t k = c565(c); int u, v; for (v = 0; v < 2; v++) for (u = 0; u < 2; u++) if (!nativo) cv_pset(x + i * 2 + u, y + j * 2 + v, k); else if (x + i * 2 + u >= 0 && x + i * 2 + u < SW && y + j * 2 + v >= 0) cv_px[(y + j * 2 + v) * SW + x + i * 2 + u] = k; } } }
static void luz(float h, uint32_t c[5], uint32_t *m) { int i = 0, j; float t; while (i < 6 && CLAVE[i + 1].h < h) i++; t = fm_clampf((h - CLAVE[i].h) / (CLAVE[i + 1].h - CLAVE[i].h), 0, 1); for (j = 0; j < 5; j++) c[j] = mez(CLAVE[i].c[j], CLAVE[i + 1].c[j], t); *m = mez(CLAVE[i].m, CLAVE[i + 1].m, t); }

static void cielo(const uint32_t c[5])
{
    static const uint8_t B[5] = {0, 34, 62, 84, 130}; float h = sv.hora; int i, x, y, k;
    for (i = 0; i < 5; i++) px(0, B[i], c[i], SW, (i < 4 ? B[i + 1] : SH) - B[i]);
    for (i = 1; i < 4; i++) for (y = 0; y < 6; y++) for (x = y * 3 % 4; x < SW; x += y < 3 ? 4 : 2) px(x, B[i] - 1 - y, c[i], 1, 1);
    for (y = 0; y < 26; y++) for (x = y * 3 % 4; x < SW; x += y > 12 ? 4 : 2) px(x, 129 - y, c[4], 1, 1);
    if (h > .56f && h < .95f) { float no = mn(1, mn((h - .56f) * 12, (.95f - h) * 12)); for (i = 0; i < 60; i++) { float qq = (float)EST[i].q / 255; if (qq < no && (tk + (uint32_t)(qq * 300)) % 90u > 5) { k = qq > .93f ? 2 : 1; px(EST[i].x, EST[i].y, qq > .8f ? 0xFFF6DC : 0x8FA3BF, k, k); } } }
    if (h < .56f || h > .97f) { static const uint8_t R[5] = {52, 43, 34, 25, 16}, A[5] = {6, 9, 12, 14, 32}; static const uint32_t K[5] = {0xF0B070, 0xE8955C, 0xE8A968, 0xF0C67C, 0xF8E3A8}; float p = ((h > .9f ? h - 1 : h) + .03f) / .58f, X = 120 - fm_cosf(p * 3.14159f) * 92, Y = 112 - fm_sinf(p * 3.14159f) * 74; for (i = 0; i < 5; i++) ell(X, Y, R[i], R[i], K[i], A[i]); }
    if (h > .54f) { static const uint8_t R[4] = {34, 26, 19, 12}, A[4] = {6, 9, 12, 32}; static const uint32_t K[4] = {0x8EA4C8, 0xA3B4CF, 0xBCC6D6, 0xEFE9D2}; float p = (h - .54f) / .45f, X = 120 - fm_cosf(p * 3.14159f) * 92, Y = 112 - fm_sinf(p * 3.14159f) * 74; for (i = 0; i < 4; i++) ell(X, Y, R[i], R[i], K[i], A[i]); ell(X + 3, Y - 2, 2.4f, 2, 0xD3CCB4, 32); ell(X - 4, Y + 4, 3, 2.2f, 0xD3CCB4, 32); }
}
static void nubes(const uint32_t c[5])
{
    int i, y; uint16_t d = c565(mez(0x33425A, c[0], .3f)); if (nub <= 0) return;
    for (y = 0; y < SH; y++) mezcla(y, 0, SW, d, (uint32_t)(nub * .45f * 32));
    mk_lut(0xFFFFFF, mez(0x2C3850, c[1], .45f), .45f);
    for (i = 0; i < 7; i++) { float dd = NUB[i].d * .8f, u = fm_clampf((nub - dd) / (1 - dd), 0, 1), l = NUB[i].l; if (u <= 0) continue; u = u * u * (3 - 2 * u);
        spr(A_n_0 + i, iround(NUB[i].x - 75 + l * (1 - u) * (l < 0 ? NUB[i].x + 80 : 320 - NUB[i].x) + fm_sinf((float)(tk % 52360u) * .012f + (float)i * 1.7f) * 3), iround(NUB[i].y - 34), 0); }
}
static void una_planta(int i)
{
    plant_t *p = &sv.p[i]; int x = PL[i].x, y = PL[i].y, k = (int)p->g, w;
    if (p->w > .5f) ell((float)x, (float)y - 1, 8, 1.6f, mul(0x3B2A30, lz), 32);
    if (k < 1) { ell((float)x, (float)y - 2, 3, 1.5f, mul(0x8A6252, lz), 32); pl(x, y - 6, 0x8BAB59, 1, 4); pl(x - 2, y - 6, 0xA9BF67, 2, 1); pl(x + 1, y - 7, 0xA9BF67, 2, 1); return; }
    w = iround(1 + fm_sinf((float)(tk % 57120u) * .11f + (float)x * .05f) * (.9f + nub * .7f) + (pf[i] > 5 ? .6f : 0)); w = w < 0 ? 0 : w > 2 ? 2 : w;
    spr(A_p010 - 0 + p->s * 16 + (k - 1) * 4 + (p->w < .12f ? 3 : w), x - 26, y - 60, 0);
}
static void mossfot(void)
{
    int a = T < boca && G.st != G_SLEEP, id, m = 2 + (int)((tk >> 1) % 3u); static const uint8_t AGU[3] = {A_m_water2, A_m_water4, A_m_water2};
    if (G.st == G_DRUM) id = A_m_drum0a + ((tq[1] > 0) + 2 * (tq[2] > 0)) * 2 + a; else if (G.st == G_SLEEP) id = A_m_sleep; else if (G.st == G_WATER) id = a ? AGU[m - 2] : A_m_water0; else if (a) id = A_m_sing2 + m - 2; else if ((G.st == G_WALK || G.vu) && (tk >> 1 & 1u)) id = A_m_idle1; else id = tk % 46u < 2 ? A_m_blink : A_m_idle0;
    ell(G.x, G.y, 13, 3, mul(0x2B4A3C, lz), 32); spr(id, iround(G.x) - (G.dir > 0 ? 30 : 34), iround(G.y) - 72 + ((G.st == G_DRUM ? tq[0] : pum) > 0 ? 2 : 0), G.dir < 0);
    if (G.st == G_SLEEP) letras("Z", iround(G.x) + G.dir * 20, iround(G.y) - 28 - (int)((tk >> 2) % 6u), mul(0xEFE3C6, lz));
    if (G.st == G_WATER) { int k; for (k = 0; k < 5; k++) pl(iround(G.x) + G.dir * (29 + k % 3 * 2), iround(G.y) - 28 + (int)((tk * 3 + (uint32_t)k * 5) % 26u), k & 1 ? 0xA9D4DC : 0x6FA9BD, 1, 3); }
}
static void la_bateria(void)
{
    float e = 1 - (1 - kit) * (1 - kit), m = mn(1, kit * 3); int h = iround(e * 46);
    ell(KX, KY + 1, 40 * m, 4, mul(0x3B2A30, lz), 32); ell(KX, KY, 38 * m, 3, mul(0x6B4A44, lz), 32);
    if (h > 0) { suelo = KY + 3; spr(A_k_00 + (tq[0] > 0) * 2 + (tq[2] > 0), KX - 42 + (kit < 1 ? (tk & 1u ? 1 : -1) : 0), KY + 3 - h, 0); suelo = 999; }
}
static void nubecita(void)
{
    static const int8_t N[4][3] = {{0, 1, 9}, {-6, 0, 6}, {6, 0, 6}, {0, -3, 7}}; static const uint32_t C[4] = {0x5F6C80, 0x8391A3, 0x8391A3, 0xA5B2BD};
    int i, x, y; float u; if (rg < 0) return;
    x = PL[rg].x; y = PL[rg].y - 62; u = mn(1, mn((float)rg_t / 8, (float)(35 - rg_t) / 6)); if (u <= .1f) return;
    for (i = 0; i < 4; i++) ell((float)(x + N[i][0]), (float)(y + N[i][1]), (float)N[i][2] * u, (float)N[i][2] * .6f * u, mul(C[i], lz), 32);
    if (rg_t > 8) for (i = 0; i < 6; i++) pl(x - 8 + i * 3, y + 6 + (int)((tk * 4 + (uint32_t)i * 13) % 50u), i & 1 ? 0xA9D4DC : 0x6FA9BD, 1, 4);
}
static void bicho(int id, float x, float y, int d) { spr(id, iround(x) - 13, iround(y) - 22, d < 0); }
static void escena(void)
{
    uint32_t c[5], m; int h = hay(), i, j, k, o[NPL + 3], n = 0; float oy[NPL + 3];
    cv_begin(SW, SH, 0); nativo = 1; luz(sv.hora, c, &m); cielo(c); nubes(c); alza = 10;
    lz = mez(m, mez(m, 0x5D6F8C, .7f), nub * .6f); mk_lut(lz, 0, 0); spr(A_back, 0, 0, 0);
    if (h & H_BUHO) bicho(A_c_buho0 + (vb > 0 || tk % 50u < 3), 45, 57, 1); else if (h & H_PAJ) bicho(A_c_pajaro0 + (vp > 0 && (tk & 2u)), 45, 57, 1);
    if (golpe > 0) { ell(40, 90, 7, 7, mul(0x5D5364, lz), 32); ell(40, 90, 3, 3, mul(0xB597CF, lz), 32); }
    for (i = -1; i < 2; i += 2) for (j = -1; j < 2; j += 2) { pl(PL[cur].x + i * 14 - (i > 0 ? 3 : 0), PL[cur].y + j * 6, 0xF6E2A0, 4, 1); pl(PL[cur].x + i * 14, PL[cur].y + j * 6 - (j > 0 ? 2 : 0), 0xF6E2A0, 1, 3); }
    for (i = 0; i < NPL; i++) if (sv.p[i].s >= 0) { o[n] = i; oy[n++] = PL[i].y; }
    o[n] = -1; oy[n++] = G.y; o[n] = -2; oy[n++] = ca.y + .5f; if (kit > 0) { o[n] = -3; oy[n++] = KY; }
    for (i = 1; i < n; i++) for (j = i; j > 0 && oy[j - 1] > oy[j]; j--) { float t = oy[j]; oy[j] = oy[j - 1]; oy[j - 1] = t; k = o[j]; o[j] = o[j - 1]; o[j - 1] = k; }
    for (i = 0; i < n; i++) if (o[i] >= 0) una_planta(o[i]); else if (o[i] == -1) mossfot(); else if (o[i] == -3) la_bateria();
        else { int f = ca.st == S_MIRA || ca.st == S_ARRIBA ? 0 : (int)(tk >> 3 & 1u); if (ca.st >= S_SUBE) spr((ca.st == S_BAJA ? A_t_down0 : A_t_up0) + (f ? A_t_up1 - A_t_up0 : 0), iround(ca.x) - 7, iround(ca.y - ca.a) - 21, 0); else bicho(A_c_caracol0 + f, ca.x, ca.y, ca.d); }
    nubecita(); spr(A_front, 0, 0, 0);
    { int y = 179 + (pum > 0); ell(132, (float)y + 3, 14, 5, mul(0x1D3634, lz), 32); ell(132, (float)y, 13, 5, mul(0x5A3B34, lz), 32); pl(121, y - 6, 0x8C5A41, 22, 6); pl(121, y - 6, 0xB38055, 22, 1); ell(143, (float)y - 2, 3.5f, 5, mul(0xD9B194, lz), 32); ell(143, (float)y - 2, 2, 3, mul(pum > 0 ? 0xF6E2A0 : 0x4C3638, lz), 32); pl(126, y - 4, 0x2B1D22, 10, 2); }
    if (h & H_SAPO) bicho(A_c_sapo0 + (vs > 0), 70, 185, 1);
    if (h & H_MARI) bicho(A_c_mariposa0 + (int)(tk >> 1 & 1u), mxx(), mxy(), 1);
    for (i = 0; i < 2; i++) if (ab[i].x > -12 && ab[i].x < 252) bicho(A_c_abeja0 + (int)(tk & 1u), ab[i].x, ab[i].y, ab[i].dir);
    if (fase() == 3) for (i = 0; i < NPL; i++) if (sv.p[i].s == 0 && sv.p[i].g >= 2 && sv.p[i].w > .1f) ell((float)PL[i].x + 4, (float)PL[i].y - sv.p[i].g * 7, 13, 14, 0xC9B4EC, 6);
    for (i = 0; i < (int)nmo; i++) k = mo[i].t > 14 ? 2 : 1, px(iround(mo[i].x + fm_sinf((float)mo[i].t * .3f) * 2), iround(mo[i].y), mo[i].c, k, k);
    if (h & H_LUCI) for (i = 0; i < 16; i++) if ((tk + (uint32_t)i * 13) % 50u < 34) { float a = (float)(tk % 34907u) * .018f + (float)i * 2.1f; k = i % 4 ? 1 : 2; px(iround(120 + fm_sinf(a * 1.3f + (float)i) * 96), iround(104 + fm_cosf(a + (float)i * 1.7f) * 48), i % 3 ? 0xF0D27A : 0xF6E2A0, k, k); }
    alza = 0;
    for (i = 0; i < (int)ndr; i++) px(dr[i].x, dr[i].y, 0x7FB3C4, 1, 5);
    letras(FAN[fase()], 14, 10, 0xF6E8C8); nativo = 0;
    for (i = 0; i < SW * SH; i++) cv_px[i] = (uint16_t)(cv_px[i] << 8 | cv_px[i] >> 8);
    cv_blit(0, 0);
}
static struct { char a[12]; int bar; uint32_t until; } ms;
static void aviso(const char *a, int bar) { int i; for (i = 0; i < 11 && a[i]; i++) ms.a[i] = a[i]; ms.a[i] = 0; ms.bar = bar; ms.until = plat_ms() + 1400u; }
void app_say(const char *a, const char *b) { (void)b; aviso(a, -1); if (ann_on()) ann_say(a, 0, ANN_NOW); }
static void barra(int x, int y, int w, float v, uint32_t c) { cv_rect(x, y, w, 4, c565(0x2C454B)); if (v > 0) cv_rect(x, y, iround((float)w * mn(v, 1)), 4, c565(c)); }
static void pie(void)                        /* la franja de abajo: la planta elegida, o lo que se acaba de tocar */
{
    plant_t *p = &sv.p[cur]; cv_begin(SW, 240 - SH, c565(0x141F29));
    if (plat_ms() < ms.until) { letras(ms.a, 14, 6, 0xF6E2A0); if (ms.bar >= 0) barra(120, 9, 106, (float)ms.bar / 100, 0xE6C04F); }
    else { letras(p->s < 0 ? "EMPTY" : SPN[p->s], 14, 6, 0xEFE3C6);
        if (p->s >= 0) { int dry = p->w < .12f; barra(112, 6, 48, p->w, 0x7FB3C4); barra(112, 13, 48, p->g / 4, 0xA9BF67); letras(dry ? "DRY" : p->g >= 4 ? "FULL" : "GROWING", 170, 6, dry ? 0xE8927A : 0xA9BF67); }
        else letras(SPN[sp], 226 - 8 * (int)(sp == 0 ? 10 : sp == 1 || sp == 3 || sp == 4 ? 6 : 4), 6, 0x5C8B52); }
    cv_blit(0, SH);
}

/* ---------------------------------------------------------- los controles --- */
static int8_t bk[27]; static int nbk, oct, mnote = -1; static uint32_t pb, pk, hold_at, fx_at[6];
static void bajo(int liga) { ep.bass_leg = (uint8_t)liga; ep.bass = nbk ? (int8_t)(29 + bk[nbk - 1] + 12 * oct) : mnote >= 0 ? (int8_t)mnote : -1; ep.bass_n++; golpe = 4; }
static void tecla(int k, int on)
{ int i, n = 0, l = nbk > 0; if (on) { if (nbk < 27) bk[nbk++] = (int8_t)k; bajo(l); } else { int top = nbk && bk[nbk - 1] == k; for (i = 0; i < nbk; i++) if (bk[i] != k) bk[n++] = bk[i]; nbk = n; if (top) bajo(1); } }
static volatile uint32_t mq[16], mq_w, mq_r;
static void plantar(void) { plant_t *p = &sv.p[cur]; if (p->s >= 0) { app_say("SPOT TAKEN", ""); return; } p->s = (int8_t)sp; p->g = .4f; p->w = .2f; pf[cur] = 0; pn[cur] = T + 1; saca_q(cur); pide(cur); despierta(); app_say(SPN[sp], ""); }
static void sacar(void) { if (sv.p[cur].s < 0) { app_say("EMPTY", ""); return; } sv.p[cur].s = -1; saca_q(cur); app_say("REMOVED", ""); }
static void input(void)
{
    static const char *const FXN_[6] = {"STUTTER", "SCRATCH", "RESONATE", "WASH", "GATE", "DRIFT"}, *const BE[3] = {"BEAT OFF", "SLOW BEAT", "JUNGLE"};
    uint32_t b = plat_buttons(), k = plat_keys(), dn_ = b & ~pb, up = pb & ~b, now = plat_ms(), i, sc = 0, li = 0; int32_t e; int shift = (int)(b >> B_SAVE & 1u); static uint8_t used;
    for (i = 0; i < 27; i++) if ((k ^ pk) >> i & 1u) tecla((int)i, (int)(k >> i & 1u));
    while (mq_r != mq_w) { uint32_t m = mq[mq_r % 16u], st = m >> 8 & 0xF0u, d = m >> 16 & 127u, v = m >> 24; mq_r++; if (st == 0x90u && v) { int l = mnote >= 0; mnote = (int)d; if (!nbk) bajo(l); } else if ((st == 0x80u || st == 0x90u) && mnote == (int)d) { mnote = -1; if (!nbk) bajo(1); } }
    /* FX SEL ENV LFO EDIT GLO: los seis efectos. Toque corto, queda; mantenido, mientras se aprieta */
    for (i = 0; i < 6; i++) { uint32_t bit = 1u << i;
        if (dn_ & bit) { fxon[i] ^= 1u; fx_at[i] = fxon[i] ? now : 0; app_say(FXN_[i], ""); if (i < 5) efecto((int)i, fxon[i], fxon[i] && i == FX_ST && ep.beat ? grid(1) : 0); else { dn = 0; if (!fxon[5]) ep.filt = filtro(); } }
        if ((up & bit) && fx_at[i]) { if (now - fx_at[i] > 280u && i < 5) { fxon[i] = 0; efecto((int)i, 0, 0); } fx_at[i] = 0; } }
    if (dn_ >> B_HOME & 1u) hold_at = now | 1u;          /* HOME: planta; mantenida, saca */
    if (hold_at && (b >> B_HOME & 1u) && (int32_t)(now - hold_at) > 600) { hold_at = 0; sacar(); }
    if ((up >> B_HOME & 1u) && hold_at) { hold_at = 0; plantar(); }
    if (dn_ >> B_SAVE & 1u) used = 0;
    if ((up >> B_SAVE & 1u) && !used) app_say(plat_store_save(OBJ_GARDEN, &sv, sizeof sv) == 0 ? "SAVED" : "NOT SAVED", "");
    if (dn_ >> B_ARP & 1u) { if (sv.p[cur].s < 0) app_say("EMPTY", ""); else { pide(cur); despierta(); app_say("WATER", ""); } }
    if (dn_ >> B_SEQ & 1u) { rs ^= now * 2654435761u; if (!rs) rs = 1; despierta(); canta(SG_LARGA); app_say("SING", ""); }
    if (dn_ >> B_PLAY & 1u) { ep.beat = (uint8_t)((ep.beat + 1) % 3); ep.beat_go = 1; despierta(); app_say(BE[ep.beat], ""); }
    if (dn_ >> B_REC & 1u) { despierta(); if (tor < 0) tor = 0; else if (tor >= FI) tor = (int)(LL * nub * .8f); else if (tor >= LL) { tor = LL + 1; ep.rain = 1; } app_say("RAIN", ""); }
    if (dn_ >> B_OCTDN & 1u) { oct = oct > -1 ? oct - 1 : -1; if (nbk) bajo(1); aviso("OCTAVE", (oct + 1) * 33); }
    if (dn_ >> B_OCTUP & 1u) { oct = oct < 2 ? oct + 1 : 2; if (nbk) bajo(1); aviso("OCTAVE", (oct + 1) * 33 + (oct == 2)); }
    if ((e = plat_enc(EN_SELECT)) != 0) { static const uint8_t ORD[NPL] = {0, 1, 2, 3, 5, 4}; int j = 0; while (ORD[j] != cur) j++; cur = ORD[((j + e) % NPL + NPL) % NPL]; ms.until = 0; }
    if ((e = plat_enc(EN_ALGO)) != 0) { sp = ((sp + e) % 5 + 5) % 5; app_say(SPN[sp], ""); }
    if ((e = plat_enc(EN_PRESET)) != 0) { static const float H[4] = {.02f, .2f, .47f, .7f}; int f = (fase() + 1) % 4; if (e > 0 && salto < 0) { salto = H[f]; app_say(FAN[f], ""); } }
    for (i = 0; i < 4; i++) if ((e = plat_enc(EN_K1 + (int)i)) != 0) { uint32_t j = i + (shift ? 4u : 0u); int v = sv.knob[j] + e * 4; if (shift) used = 1; sv.knob[j] = (uint8_t)(v < 0 ? 0 : v > 100 ? 100 : v); perillas(); aviso(KN[j], sv.knob[j]); }
    for (i = 0; i < 27; i++) { int j; for (j = 0; j < 5; j++) if (((int)i + 5 - ESC[fase()][j] + 12) % 12 == 0) sc |= 1u << i; }
    for (i = 0; i < 6; i++) if (fxon[i]) li |= 1u << i;
    if (ep.beat) li |= 1u << B_PLAY;
    if (tor >= 0) li |= 1u << B_REC;
    plat_lights(li | b, k, 0, sc & ~k, 1); pb = b; pk = k;
}

/* ----------------------------------------------------------- la plataforma --- */
static void nuevo(void) { static const uint8_t KD[8] = {50, 50, 35, 60, 25, 35, 50, 50}; int i; sv.magic = MAGIC; sv.hora = .02f; for (i = 0; i < NPL; i++) { sv.p[i].s = -1; sv.p[i].g = sv.p[i].w = 0; } for (i = 0; i < 8; i++) sv.knob[i] = KD[i]; }
void app_init(void)
{
    int i, ok = plat_store_load(OBJ_GARDEN, &sv, sizeof sv) == (int)sizeof sv && sv.magic == MAGIC && sv.hora >= 0 && sv.hora < 1;
    for (i = 0; ok && i < NPL; i++) if (sv.p[i].s < -1 || sv.p[i].s > 4 || !(sv.p[i].g >= 0 && sv.p[i].g <= 4) || !(sv.p[i].w >= 0 && sv.p[i].w <= 1)) ok = 0;
    for (i = 0; ok && i < 8; i++) if (sv.knob[i] > 100) ok = 0;
    if (!ok) nuevo();
    kit = 0; rg = -1; for (i = 0; i < 3; i++) tq[i] = 0;
    cur = sp = 0; tor = -1; T = 0; ult = -9; boca = 0;
    for (i = 0; i < NPL; i++) pn[i] = .4f + (float)i * 2.6f;
    eng_init(); perillas();
}
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static float g; float to = (float)master_q12 / 4096.0f * 8000000.0f; uint32_t i, p; int port;
    while (plat_midi_in(&p, &port)) if (mq_w - mq_r < 16u) { mq[mq_w % 16u] = p; mq_w++; }
    if (n > BN) n = BN;
    eng_block(n);
    for (i = 0; i < n; i++) { g += (to - g) * .004f; lr[2 * i] = (int32_t)(bl[i] * g); lr[2 * i + 1] = (int32_t)(br[i] * g); }
}
void app_panic(void) { eng_panic(); }
void app_ui_init(void) { rs ^= plat_ms() * 2654435761u + 1u; tick_at = plat_ms(); escena(); pie(); }
void app_input_only(void) { input(); }
void app_frame(void)
{
    uint32_t now = plat_ms(); input();
    if (now - tick_at >= TICK) { if (now - tick_at > 1000u) tick_at = now - TICK; while (plat_ms() - tick_at >= TICK) { tick_at += TICK; paso(); } escena(); pie(); }
    ann_tick(now);
}
static int distinto(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a != *b; }   /* el compilador del chip no trae string.h */
int app_expect(const char *w, int *got)
{
    int i, n = 0; for (i = 0; i < NPL; i++) n += sv.p[i].s >= 0;
    if (!distinto(w, "plants")) *got = n; else if (!distinto(w, "drummer")) *got = G.st == G_DRUM; else if (!distinto(w, "kit")) *got = (int)(kit * 100 + .5f); else if (!distinto(w, "water")) *got = sv.p[cur].s < 0 ? -1 : (int)(sv.p[cur].w * 100); else if (!distinto(w, "beat")) *got = ep.beat; else if (!distinto(w, "phase")) *got = fase(); else if (!distinto(w, "storm")) *got = tor; else if (!distinto(w, "bass")) *got = ep.bass; else if (!distinto(w, "growth")) *got = (int)(sv.p[cur].g * 10); else if (!distinto(w, "drift")) *got = fxon[5]; else return 0;
    return 1;
}
