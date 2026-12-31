/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Tomas Hepner (JRNDM) */
/* Mossfot, el sonido: plantas FM, colchon, susurro, bichos, agua, bajo, break, eco, nube y efectos.
 * eng_block() corre en la interrupcion de audio; la app manda ordenes por eng_cmd(). */
#pragma once
#include "fastmath.h"
#include "snd.h"
#define SR 44100.0f

/* ------------------------------------------------ ordenes y parametros --- */
enum { C_PLANT, C_TONE, C_SYL, C_FX, C_THUNDER, C_POUR };
typedef struct { uint8_t op, a, b, n; int32_t in; float v[6]; } cmd_t;
enum { FX_ST, FX_SC, FX_RE, FX_WA, FX_GA, NFX };
static volatile struct {
    float filt, space, sdec, tone, glide, drive;    /* filt -1..1, los demas 0..1 */
    float rain, plants;                      /* 0..1 */
    float reso[3];                           /* notas del resonador, Hz */
    uint8_t rate, beat, beat_go;             /* beat 0 nada, 1 lento, 2 jungle; beat_go: arranca de nuevo */
    int8_t bass;                             /* nota MIDI del bajo que se toca, -1 ninguna */
    uint8_t bass_leg;                        /* ligada con la anterior */
    uint32_t bass_n;                         /* cambia con cada nota */
} ep = {.space = 0.6f, .sdec = 0.45f, .tone = 0.25f, .drive = 0.68f, .glide = 0.35f, .rate = 2, .bass = -1, .reso = {130.8f, 164.8f, 440.0f}};
static volatile struct { uint32_t hits, step, sing, k, s, h; int32_t next; } es;   /* lo que el motor le cuenta a la app */

#define NCMD 64u
static cmd_t cq[NCMD];
static volatile uint32_t cq_w, cq_r;
static void eng_cmd(cmd_t c)                 /* solo desde el lazo principal */
{
    if (cq_w - cq_r < NCMD) {
        cq[cq_w % NCMD] = c;
        cq_w++;
    }
}
static const float STEP_LEN[3] = {60.0f / 66 / 4 * SR, 60.0f / 66 / 4 * SR, 60.0f / 164 / 4 * SR};
static const float RATE_MUL[5] = {4, 3, 2, 1, 0.5f};

/* --------------------------------------------------------- herramientas --- */
static float sn[1025];
static uint32_t nz = 0x1234567u;
static inline float osc(uint32_t p) { uint32_t i = p >> 22; float f = (float)(p & 0x3FFFFFu) * 2.3841858e-7f; return sn[i] + (sn[i + 1] - sn[i]) * f; }
static inline float tri(uint32_t p) { float x = (float)(int32_t)p * 4.6566129e-10f; return 2.0f * fm_fabsf(x) - 1.0f; }
static inline float saw(uint32_t p) { return (float)(int32_t)p * 4.6566129e-10f; }
static inline float wn(void) { nz ^= nz << 13; nz ^= nz >> 17; nz ^= nz << 5; return (float)(int32_t)nz * 4.6566129e-10f; }
static inline uint32_t inc(float hz) { return (uint32_t)(hz * 97391.549f); }
static inline float hz(float m) { return 440.0f * fm_exp2f((m - 69.0f) / 12.0f); }
static inline float sat(float x) { x = fm_clampf(x, -3.0f, 3.0f); return x * (27.0f + x * x) / (27.0f + 9.0f * x * x); }
/* tope de salida: recto hasta .7 y recien ahi redondea. Un saturador sobre la mezcla entera hacia que el bajo aplastara todo lo demas */
#ifndef GSAL
#define GSAL 4.6f
#endif
static inline float tope(float x) { float a = fm_fabsf(x); if (a <= .7f) return x; a = .7f + .28f * sat((a - .7f) * 3.5714f); return x < 0 ? -a : a; }
typedef struct { float a, b, w, k, d; } svf_t;    /* filtro de estado variable (TPT) */
static void svf_set(svf_t *s, float f, float q) { s->w = fm_tanf(3.14159265f * fm_minf(f, 19000.0f) / SR); s->k = 1.0f / q; s->d = 1.0f / (1.0f + s->w * (s->w + s->k)); }
static inline float svf(svf_t *s, float x, float *lp) { float v3 = x - s->b, v1 = s->d * (s->a + s->w * v3), v2 = s->b + s->w * v1; s->a = 2 * v1 - s->a; s->b = 2 * v2 - s->b; *lp = v2; return v1; }

/* ---------------------------------------------------------------- voces --- */
#define NPV 12
static struct { uint32_t p, q, i, j; float ix, ixk, e, ak, dk, l, r; int32_t at; uint8_t on; } pv[NPV];
/* especie: relacion FM, indice, nota base, duracion, volumen */
static const struct { float r, q, d, l; } SPV[5] = {{3.5f, .9f, 4.8f, .075f}, {4, .35f, 1.7f, .11f}, {1, .4f, 9, .06f}, {2, .4f, 2.4f, .07f}, {1, .6f, 11, .15f}};
#define NTV 8
static struct { uint32_t p, i, am, ai; float ik, f, e, ak, dk, l, r; int32_t at; uint8_t on, tri, dr; } tv[NTV];

static const float VOW[4][4] = {{820, 1250, 2750, 3900}, {520, 900, 2700, 3800}, {380, 820, 2600, 3700}, {340, 2250, 3000, 4100}};
static const float VW[4] = {1.0f, .75f, .3f, .16f}, VQ[4] = {6, 9, 11, 12};
static struct { int32_t t, n; float f[3]; uint8_t nf, a, b, on; float v, cf, jit, k; uint32_t p, q, vb; svf_t s[4]; float lp; } sy[2];
static uint32_t sy_i;

static struct { int32_t t, n; float lp, lp2; } thunder;
static struct { int32_t t; svf_t s; float pan; } pour;

static void do_cmd(const cmd_t *c)
{
    uint32_t i, b = 0;
    if (c->op == C_PLANT) {                  /* a especie; v: nota, volumen, brillo, pan */
        float f = hz(c->v[0]), d = SPV[c->a].d, pan = c->v[3];
        for (i = 0; i < NPV; i++) { if (!pv[i].on) { b = i; break; } if (pv[i].e < pv[b].e) b = i; }
        pv[b].on = 1; pv[b].p = pv[b].q = 0; pv[b].i = inc(f); pv[b].j = inc(f * SPV[c->a].r);
        pv[b].ix = SPV[c->a].q * c->v[2] / SPV[c->a].r * 0.159f; pv[b].ixk = fm_expf(-4.5f / (d * SR));
        pv[b].at = (int32_t)((d > 5 ? d * .4f : .035f) * SR); pv[b].ak = 1.0f / (float)pv[b].at; pv[b].e = 0;
        pv[b].dk = fm_expf(-(d > 5 ? 8.0f / .6f : 7.5f) / (d * SR));
        pv[b].l = SPV[c->a].l * c->v[1] * (1 - .5f * (pan + 1) * .8f); pv[b].r = SPV[c->a].l * c->v[1] * (.2f + .5f * (pan + 1) * .8f);
    } else if (c->op == C_TONE) {            /* a: triangulo; v: f0, f1, duracion, volumen, pan, modulacion Hz */
        for (i = 0; i < NTV; i++) { if (!tv[i].on) { b = i; break; } if (tv[i].e < tv[b].e) b = i; }
        { float n = c->v[2] * SR; tv[b].on = 1; tv[b].tri = c->a; tv[b].dr = c->b; tv[b].p = tv[b].am = 0; tv[b].f = c->v[0]; tv[b].ik = fm_expf(fm_logf(c->v[1] / c->v[0]) / n * 32.0f);
          tv[b].i = inc(c->v[0]); tv[b].ai = inc(c->v[5]); tv[b].e = 0; tv[b].at = (int32_t)fm_minf(.03f * SR, n * .3f) + 1; tv[b].ak = 1.0f / (float)tv[b].at; tv[b].dk = fm_expf(-6.5f / n);
          tv[b].l = c->v[3] * (.5f - .4f * c->v[4]); tv[b].r = c->v[3] * (.5f + .4f * c->v[4]); }
    } else if (c->op == C_SYL) {             /* a, b vocales; n notas en v[0..2]; v[3] duracion, v[4] volumen, v[5] garganta */
        int k = (int)(sy_i++ & 1u); sy[k].on = 1; sy[k].t = 0; sy[k].n = (int32_t)(c->v[3] * SR); sy[k].nf = c->n; sy[k].a = c->a; sy[k].b = c->b; sy[k].v = c->v[4]; sy[k].k = c->v[5]; sy[k].jit = 0; sy[k].lp = 0;
        for (i = 0; i < 3; i++) sy[k].f[i] = hz(c->v[i]);
        sy[k].cf = sy[k].f[0] * .965f;
    } else if (c->op == C_THUNDER) { thunder.t = 0; thunder.n = (int32_t)(c->v[0] * 1000.0f); }
    else if (c->op == C_POUR) { pour.t = (int32_t)(1.75f * SR); pour.pan = c->v[0]; }
}

/* ---------------------------------------------------------------- break --- */
typedef struct { const uint8_t *d, *hi; const int16_t *hp; int32_t n, pos, p, ix; } adp_t;
static inline int32_t adp_next(adp_t *a)
{
    static const int8_t IX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
    uint32_t c; int32_t s, v;
    if (a->pos >= a->n) a->pos = 0;
    if (!(a->pos & 127)) { a->p = a->hp[a->pos >> 7]; a->ix = a->hi[a->pos >> 7]; }
    c = a->d[a->pos >> 1] >> ((a->pos & 1) * 4) & 15u; a->pos++;
    s = ADT[a->ix]; v = s >> 3;
    if (c & 4u) v += s;
    if (c & 2u) v += s >> 1;
    if (c & 1u) v += s >> 2;
    a->p += c & 8u ? -v : v;
    if (a->p > 32767) a->p = 32767;
    if (a->p < -32768) a->p = -32768;
    a->ix += IX[c & 7u];
    if (a->ix < 0) a->ix = 0;
    if (a->ix > 88) a->ix = 88;
    return a->p;
}
static void adp_seek(adp_t *a, int32_t pos) { int32_t r = pos & 127; a->pos = pos - r; while (r--) adp_next(a); }
typedef struct { adp_t a; int32_t wait, left, tot; float v, e, dk, y0, y1; uint8_t h; } hit_t;
static hit_t brk = {.a = {BRK_D, BRK_I, BRK_P, BRK_N, 0, 0, 0}}, snr[3];
static uint32_t snr_i;
static float bcut = 500, bcut_to = 500, bcut_k, blpl, blpr;
static struct { float snext; uint32_t k; uint8_t beat; } sq;
static struct { uint32_t p; float f, fto, e, eto, gk; int32_t left, turn; float f2; } sub;

/* distorsion de la bateria, siempre puesta, con su correccion: volumen automatico (compara la energia limpia con la
   distorsionada, sin contar los graves, y la iguala), el nivel sigue al golpe limpio (las colas no crecen), un filtro baja los
   agudos a medida que sube, y si la zona aspera se dispara, la frena */
static struct { float ei, es, eo, g, dc, l1, l2, hb, he, h1, h2, pi, po, ag, el, eh, k5, kg; uint32_t n; } dv = {.ag = 1};
static float drive_run(float s, float d)
{
    float a = fm_fabsf(s), y, hi, w, c = .92f - .34f * d;
    dv.ei = fm_maxf(a, dv.ei * .9985f); dv.es = fm_maxf(a, dv.es * .99985f);
    y = sat((s + .02f * d) * (1 + 45 * d * d)); a = fm_fabsf(y); dv.dc += (y - dv.dc) * .004f; y -= dv.dc;
    dv.l1 += (y - dv.l1) * c; dv.l2 += (dv.l1 - dv.l2) * c; y = dv.l2;
    dv.eo = fm_maxf(fm_fabsf(y), dv.eo * .9985f);
    dv.g += ((fm_maxf(dv.ei, dv.es * .16f * d) + 1e-5f) / (dv.eo + 1e-3f) - dv.g) * .05f; y *= dv.g;
    dv.hb += (y - dv.hb) * .3f; hi = y - dv.hb; dv.he = fm_maxf(fm_fabsf(hi), dv.he * .998f);
    w = .45f * dv.ei + .05f * dv.es * d; if (dv.he > w) hi *= w / dv.he;
    y = dv.hb + hi;
    dv.h1 += (s - dv.h1) * .028f; a = s - dv.h1;
    /* el "toc" agudo que la distorsion le saca al bombo: se baja solo mientras mandan los graves */
    dv.el = fm_maxf(fm_fabsf(dv.h1), dv.el * .9992f); dv.eh = fm_maxf(fm_fabsf(a), dv.eh * .9985f);
    w = fm_clampf((dv.el - .7f * dv.eh) / (dv.el + 1e-4f) * 2.5f, 0, 1); dv.kg += (1 - .62f * w - dv.kg) * .02f;
    dv.k5 += (y - dv.k5) * .055f; y = dv.k5 + (y - dv.k5) * dv.kg; dv.pi += (a * a - dv.pi) * 2.5e-5f;
    dv.h2 += (y - dv.h2) * .028f; a = y - dv.h2; dv.po += (a * a - dv.po) * 2.5e-5f;
    if (!(dv.n++ & 63u)) dv.ag += (fm_clampf(fm_sqrtf((dv.pi + 1e-7f) / (dv.po + 1e-7f)), .3f, 1.6f) - dv.ag) * .03f;
    return y * dv.ag;
}
static float hit_run(hit_t *h)               /* una muestra a 44,1 kHz de un sample a 22,05 */
{
    float y, g = 1;
    if (h->wait > 0) { h->wait--; return 0; }
    if (h->left <= 0) return 0;
    if (!h->h) { h->y0 = h->y1; h->y1 = (float)adp_next(&h->a) * 3.0517578e-5f; y = h->y0; } else y = .5f * (h->y0 + h->y1);
    h->h ^= 1;
    { int32_t d = h->tot - h->left; if (d < 88) g = (float)d * .01136f; if (h->left < 180) g *= (float)h->left * .00556f; }
    h->left--;
    return y * g * h->v;
}
static void cut(int32_t c, int32_t steps, float v)       /* corchea c del break, steps semicorcheas */
{
    int32_t a = (int32_t)((int64_t)c * 2 * BRK_N / 64), n = steps * BRK_N / 64, i;
    adp_seek(&brk.a, a); brk.y1 = 0; brk.h = 0; brk.wait = 0; brk.left = brk.tot = 2 * n; brk.v = v;
    for (i = 0; i < NHS; i++) {
        int32_t o = (int32_t)HS[i] - a;
        if (o >= -88 && o < n - 88) {
            hit_t *h = &snr[snr_i++ % 3u];
            int32_t nx = (i + 1 < NHS ? (int32_t)HS[i + 1] : SNR_N) - (int32_t)HS[i], from = (int32_t)HS[i] - 66;
            h->a = (adp_t){SNR_D, SNR_I, SNR_P, SNR_N, 0, 0, 0}; adp_seek(&h->a, from < 0 ? 0 : from);
            h->wait = o > 66 ? (o - 66) * 2 : 0; h->left = h->tot = 2 * (nx < 16000 ? nx : 16000); h->h = 0; h->y1 = 0; h->v = v; h->e = 1;
            h->dk = fm_expf(-1.0f / (SR * .007f * fm_powf(25.0f, ep.sdec)));
        }
    }
}
static void sub_note(float len, float m, float m2) { if (sub.e < .05f) sub.f = hz(m); sub.fto = hz(m); sub.f2 = hz(m2); sub.eto = 1; sub.gk = .0009f; sub.left = (int32_t)len; sub.turn = (int32_t)(len * .45f); }
static void tone_now(float f0, float f1, float d, float v, float pan, int t) { cmd_t c = {C_TONE, (uint8_t)t, 1, 0, 0, {f0, f1, d, v, pan, 0}}; do_cmd(&c); }
/* sidechain: el bombo le abre lugar al bajo tocado y apenas al de la base */
static struct { float g; int32_t t; } sc = {1, 0};
static void lado(void) { sc.t = 2400; }
static uint32_t bass_quiet;                  /* muestras desde la ultima nota tocada */

static void seq_step(void)
{
    static const uint8_t FR[8][8] = {{0, 1, 2, 3, 4, 5, 6, 7}, {8, 9, 10, 11, 12, 13, 14, 15}, {16, 17, 18, 19, 20, 21, 22, 23}, {24, 25, 26, 27, 28, 29, 30, 31},
                                     {0, 1, 2, 3, 5, 2, 6, 7}, {8, 9, 10, 11, 10, 13, 14, 15}, {16, 17, 18, 3, 20, 2, 22, 7}, {24, 25, 26, 27, 0, 29, 2, 2}};
    static const int8_t RT[4] = {0, 0, -4, -2};
    uint32_t k = sq.k, x = k % 16u, c = k >> 4, y = k % 32u;
    float L = STEP_LEN[sq.beat];
    if (sq.beat == 1) {
        if (y == 0 || y == 18) { tone_now(92, 46, .17f, .6f, -.1f, 1); es.hits++; lado(); }
        if (y == 8 || y == 24) tone_now(240, 120, .16f, .14f, .2f, 1);
    } else if (sq.beat == 2) {
        uint32_t f = c % 16u; int air = f >= 14;
        if (k == 0) { bcut = 500; bcut_to = 11000; bcut_k = .000022f; }
        if (x == 0 && f == 14) { bcut_to = 700; bcut_k = .00005f; }
        if (x == 0 && f == 0 && c) { bcut_to = 11000; bcut_k = .0002f; }
        if (c % 8u == 7 && x >= 12) cut(2, 1, .35f + (float)(x - 12) * .17f);
        else if (!(x & 1u)) cut(FR[c % 8u][x >> 1], 2, 1);
        {   /* lo que de verdad suena en esta semicorchea del break: lo toca Mossfot */
            static const uint8_t KS[] = {0, 2, 10, 16, 19, 26, 32, 34, 40, 42, 48, 54, 58};
            static const uint8_t SN[] = {4, 7, 9, 11, 12, 15, 17, 20, 22, 23, 25, 28, 30, 31, 35, 36, 39, 41, 44, 45, 47, 50, 52, 55, 57, 59, 60, 61, 62, 63};
            uint32_t e = c % 8u == 7 && x >= 12 ? 4 : FR[c % 8u][x >> 1] * 2u + (x & 1u), i;
            for (i = 0; i < sizeof KS; i++) if (KS[i] == e) { es.k++; lado(); }
            for (i = 0; i < sizeof SN; i++) if (SN[i] == e) es.s++;
            if (!(x & 1u)) es.h++;
        }
        if (c >= 2 && !air && bass_quiet > 4u * 44100u) {
            float z = 33.0f + (float)RT[(c >> 2) % 4u];
            /* nunca empieza junto con un bombo: si coinciden, los dos se oyen como un timbal */
            if (y == 4) sub_note(L * 19, z, z);
            if (y == 22) { float w = c % 4u == 3 ? z + 7 : z - 2; sub_note(L * 15, w, w); }
        }
        if (c % 8u == 3 && x == 0) es.sing++;
    }
    sq.k++; es.step = sq.k;
}

/* ------------------------------------------------------- memoria grande --- */
#define ECN 16384u
#define FXN 40960
static int16_t ecb[ECN] PLAT_POOL, fxb[FXN] PLAT_POOL;
static float cmb[3][1024] PLAT_POOL;
static const uint16_t FDL[8] = {1013, 1201, 1367, 1531, 1693, 1861, 2011, 2203}, APL[3] = {211, 337, 491};
static float fdb[12880] PLAT_POOL, apb[1039] PLAT_POOL;
static struct { uint32_t w; float lfo, l1, l2, hp, y0, y1; } ec;
static struct { uint16_t p[8], ap[3]; float z[8], hp, l0, r0, l1, r1; } rv;
static struct { float g[NFX], f, t[NFX]; int32_t w, sn, L, kn, gn, frozen; float ge; uint32_t c, cp[3]; float cz[3]; svf_t fl, fr; } fx;
static struct { uint32_t p, q, s; float f, e, c, gd; uint32_t seen; svf_t lp; int32_t t; } bs;
static uint32_t drp[8]; static float drl, drg; static uint32_t dro[4];
static float raing, rl1, rl2;
static uint8_t half;

static void eng_init(void)
{
    int i;
    for (i = 0; i <= 1024; i++) sn[i] = fm_sinf((float)i * 6.28318531f / 1024.0f);
    fx.L = 8000; fx.ge = 1; thunder.t = 1; thunder.n = 0; bass_quiet = 1u << 30;
    svf_set(&fx.fl, 1000, 1); fx.fr = fx.fl; svf_set(&pour.s, 2000, .7f); svf_set(&bs.lp, 300, 1.2f);
}
static void eng_panic(void)
{
    int i;
    for (i = 0; i < NPV; i++) pv[i].on = 0;
    for (i = 0; i < NTV; i++) tv[i].on = 0;
    sy[0].on = sy[1].on = 0; sq.beat = 0; brk.left = 0; ep.beat = 0; ep.bass = -1;
}

static cmd_t pend[48]; static uint32_t npend;
#define BN 256
static float scb[BN], drb[BN], bl[BN], br[BN], brs[BN], bvo[BN];           /* mezcla izq, der; envio a la nube; voz */

static void eng_block(uint32_t n)
{
    uint32_t i, k;
    float spc = ep.space / .6f, duck;
    while (cq_r != cq_w) { cmd_t c = cq[cq_r % NCMD]; cq_r++; if (npend < 48u) pend[npend++] = c; }
    for (k = 0; k < npend;) { if (pend[k].in < (int32_t)n) { if (pend[k].op == C_FX) fx.t[pend[k].a] = pend[k].v[0]; else do_cmd(&pend[k]); if (pend[k].op == C_FX && pend[k].v[0] > 0) { if (pend[k].a == FX_ST) fx.sn = 0; if (pend[k].a == FX_SC) fx.kn = 0; if (pend[k].a == FX_GA) fx.gn = 0; } pend[k] = pend[--npend]; } else pend[k++].in -= (int32_t)n; }
    for (i = 0; i < n; i++) drb[i] = bl[i] = br[i] = brs[i] = bvo[i] = 0;
    /* plantas */
    for (k = 0; k < NPV; k++) if (pv[k].on) {
        float e = pv[k].e, ix = pv[k].ix, l = pv[k].l, r = pv[k].r; uint32_t p = pv[k].p, q = pv[k].q; int32_t at = pv[k].at;
        for (i = 0; i < n; i++) {
            float s; if (at > 0) { at--; e += pv[k].ak; } else e *= pv[k].dk;
            ix *= pv[k].ixk; s = osc(p + (uint32_t)(int32_t)(osc(q) * ix * 4294967296.0f)) * e; p += pv[k].i; q += pv[k].j;
            bl[i] += s * l; br[i] += s * r;
        }
        pv[k].e = e; pv[k].ix = ix; pv[k].p = p; pv[k].q = q; pv[k].at = at; if (at <= 0 && e < 2e-4f) pv[k].on = 0;
    }
    /* colchon: cuatro notas graves que respiran, segun cuantas plantas hay */
    { static const float M[4] = {36, 43, 48, 55}, G[4] = {.5f, .3f, .22f, .1f}, H[4] = {.031f, .0253f, .0492f, .0377f}; float g[4]; static uint32_t di[8]; static float at[4];
      for (k = 0; k < 4; k++) { dro[k] += inc(H[k]) * n; g[k] = G[k] * (.6f + .35f * osc(dro[k])); if (!di[2 * k]) { float f = hz(M[k]); di[2 * k] = inc(f * .9971f); di[2 * k + 1] = inc(f * 1.0029f); at[k] = g[k]; } }
      for (i = 0; i < n; i++) { float s = 0; drg += (ep.plants - drg) * 6e-6f; for (k = 0; k < 4; k++) { at[k] += (g[k] - at[k]) * .001f; s += (tri(drp[2 * k]) + tri(drp[2 * k + 1])) * at[k]; drp[2 * k] += di[2 * k]; drp[2 * k + 1] += di[2 * k + 1]; }
        drl += (s - drl) * .058f; s = drl * drg * .042f; bl[i] += s; br[i] += s; } }
    duck = sq.beat == 2 ? .56f : 1;
    { static float dk = 1; for (i = 0; i < n; i++) { dk += (duck - dk) * 3e-5f; bl[i] *= dk; br[i] *= dk; brs[i] = (bl[i] + br[i]) * .36f; } }
    /* bichos, gotas y troncos */
    for (k = 0; k < NTV; k++) if (tv[k].on) {
        for (i = 0; i < n; i++) {
            float s; if (!(i & 31u)) { tv[k].f *= tv[k].ik; tv[k].i = inc(tv[k].f); }
            if (tv[k].at > 0) { tv[k].at--; tv[k].e += tv[k].ak; } else tv[k].e *= tv[k].dk;
            s = (tv[k].tri ? tri(tv[k].p) : osc(tv[k].p)) * tv[k].e; tv[k].p += tv[k].i; if (tv[k].ai) { s *= (int32_t)tv[k].am < 0 ? .1f : 1; tv[k].am += tv[k].ai; }
            if (tv[k].dr && sq.beat == 1) { drb[i] += s * (tv[k].l + tv[k].r) * .5f; continue; }
            bl[i] += s * tv[k].l; br[i] += s * tv[k].r; brs[i] += s * (tv[k].l + tv[k].r) * .3f;
        }
        if (tv[k].at <= 0 && tv[k].e < 3e-4f) tv[k].on = 0;
    }
    /* susurro: aire con forma de boca y un hilo de tono */
    for (k = 0; k < 2; k++) if (sy[k].on) {
        float d = (float)sy[k].n;
        for (i = 0; i < n && sy[k].on; i++) {
            float u = (float)sy[k].t / d, e, air, ton, x, y = 0, lp; int q;
            if (!(i & 63u)) { float m = fm_minf(1, u * 1.33f), z; int ni = (int)(u * (float)sy[k].nf); float vf; if (ni >= sy[k].nf) ni = sy[k].nf - 1;
                for (q = 0; q < 4; q++) svf_set(&sy[k].s[q], (VOW[sy[k].a][q] * (1 - m) + VOW[sy[k].b][q] * m) * sy[k].k, VQ[q]);
                sy[k].jit += (wn() - sy[k].jit) * .06f; sy[k].vb += inc(4.9f) * 64u; z = osc(sy[k].vb) * u * .007f + sy[k].jit * .02f; sy[k].cf += (sy[k].f[ni] - sy[k].cf) * .014f; vf = sy[k].cf * (1 + z); sy[k].p = inc(vf); }
            e = u < .4f ? u * 2.5f : u > .5f ? (1 - u) * 2 : 1; air = u < .4f ? .5f - .75f * u : .2f + .36f * (u - .4f); ton = u < .4f ? .02f + 1.5f * u : .62f - .9f * (u - .4f);
            sy[k].lp += (saw(sy[k].q) - sy[k].lp) * .19f; sy[k].q += sy[k].p; x = wn() * air * .58f + sy[k].lp * ton;
            for (q = 0; q < 4; q++) y += svf(&sy[k].s[q], x, &lp) * sy[k].s[q].k * VW[q];
            bvo[i] += y * e * sy[k].v * 2.0f; if (++sy[k].t >= sy[k].n) sy[k].on = 0;
        }
    }
    /* lluvia, regadera, trueno */
    if (ep.rain > 0 || raing > 1e-4f || pour.t > 0 || thunder.t < thunder.n)
        for (i = 0; i < n; i++) {
            float w = wn(), s, lp; raing += (ep.rain - raing) * 1.9e-5f; rl1 += (w - rl1) * .16f; rl2 += (rl1 - rl2) * .03f; s = (rl1 - rl2) * raing * .02f;
            if (pour.t > 0) { float u = 1 - (float)pour.t / (1.75f * SR), e = u < .28f ? u * 3.6f : u > .6f ? (1 - u) * 2.5f : 1, y = svf(&pour.s, w, &lp) * e * .013f; pour.t--; bl[i] += y * (1 - pour.pan * .6f); br[i] += y * (1 + pour.pan * .6f); brs[i] += y * .3f; }
            if (thunder.t < 220500 && thunder.n) { float u = (float)thunder.t / 220500.0f, e = u < .14f ? u * 7 : (1 - u) * (1 - u) * 1.35f; thunder.lp += (w - thunder.lp) * .018f; thunder.lp2 += (thunder.lp - thunder.lp2) * .018f; s += thunder.lp2 * e * (float)thunder.n * .012f; if (++thunder.t >= 220500) thunder.n = 0; }
            bl[i] += s; br[i] += s; brs[i] += s * .15f;
        }
    /* bajo que se toca */
    if (bs.seen != ep.bass_n) { bs.seen = ep.bass_n; if (ep.bass >= 0) { bs.f = hz((float)ep.bass); if (!ep.bass_leg) { bs.t = 0; bs.gd = 1; } else bs.gd = 1.0f / ((.004f + ep.glide * ep.glide * .22f) * SR); } }
    for (i = 0; i < n; i++) { if (sc.t > 0) { sc.t--; sc.g -= sc.g * .0057f; } else sc.g += (1 - sc.g) * .0003f; scb[i] = sc.g; }
    if (ep.bass >= 0) bass_quiet = 0; else if (bass_quiet < 1u << 30) bass_quiet += n;
    { static float cf = 60; float tone = ep.tone, base = 220.0f * fm_powf(9.0f, tone);
      if (ep.bass >= 0 || bs.e > 1e-4f) for (i = 0; i < n; i++) {
        float x, lp, to = ep.bass < 0 ? 0 : bs.t < 3500 ? 1 : .72f; uint32_t in;
        cf += (bs.f - cf) * bs.gd; if (!(i & 31u)) { float c = base + bs.f + base * 1.4f * fm_expf(-(float)bs.t / 7000.0f); bs.c += (c - bs.c) * .3f; svf_set(&bs.lp, bs.c, 1.2f); }
        bs.e += (to - bs.e) * (to == 0 ? .00032f : to < 1 ? .00007f : .0032f); bs.t++; in = inc(cf);
        x = osc(bs.p) * .8f + tri(bs.p) * .35f + saw(bs.s) * tone * tone * .5f; bs.p += in; bs.s += in + (in >> 8);
        svf(&bs.lp, x, &lp); lp = sat(lp * bs.e * 1.7f) * .108f * (.32f + .68f * scb[i]); bl[i] += lp; br[i] += lp;
      } }
    /* ritmo: cada semicorchea en su muestra exacta */
    if (ep.beat_go) { ep.beat_go = 0; sq.beat = ep.beat; sq.k = 0; sq.snext = 200; brk.left = 0; snr[0].left = snr[1].left = snr[2].left = 0; es.step = 0; }
    if (sq.beat || brk.left > 0 || sub.e > 1e-4f || snr[0].left + snr[1].left + snr[2].left > 0) {
        float cu = 0;
        for (i = 0; i < n; i++) {
            float s, y, b; if (sq.beat) { sq.snext -= 1; if (sq.snext <= 0) { seq_step(); sq.snext += STEP_LEN[sq.beat]; } }
            s = hit_run(&brk);
            for (k = 0; k < 3; k++) { hit_t *h = &snr[k]; if (h->left > 0) { y = hit_run(h) * h->e; if (h->wait <= 0 && h->tot - h->left > 620) h->e *= h->dk; s += y; } }
            if (sq.beat == 1) { y = drive_run(drb[i], ep.drive); bl[i] += y; br[i] += y; brs[i] += y * .1f; } else s = drive_run(s, ep.drive);
            bcut += (bcut_to - bcut) * bcut_k; if (!(i & 31u)) cu = 1 - fm_expf(-6.2832f * bcut / SR);
            blpl += (s - blpl) * cu; blpr += (blpl - blpr) * fm_minf(1, cu * 1.6f); b = blpr * .31f;
            if (sub.left > 0) { sub.left--; if (sub.turn > 0 && --sub.turn == 0) sub.fto = sub.f2; if (sub.left < 1200) sub.eto = 0; } else sub.eto = 0;
            sub.f += (sub.fto - sub.f) * .0006f; sub.e += (sub.eto - sub.e) * (sub.eto > 0 ? .00012f : .0002f); sub.p += inc(sub.f);
            y = sat(osc(sub.p) * sub.e * 1.8f) * .024f * (.6f + .4f * scb[i]); bl[i] += b + y; br[i] += b + y; brs[i] += b * .02f;
        }
        es.next = (int32_t)sq.snext;
    } else es.next = 0;
    /* eco oscuro y nube, a media velocidad; se interpola a la salida */
    { float wa = fx.g[FX_WA], fb = .925f + .055f * wa;
      for (i = 0; i < n; i++) {
        float v = bvo[i], el, l, r;
        if (half ^= 1) { ec.y0 = ec.y1; rv.l0 = rv.l1; rv.r0 = rv.r1; el = ec.y0; l = rv.l0; r = rv.r0; }
        else {
            float d, x, y, a; uint32_t w = ec.w, di; int q; float o[8], su = 0; uint32_t off = 0;
            ec.lfo += .55f / 22050.0f; if (ec.lfo >= 1) ec.lfo -= 1;
            d = (sq.beat == 2 ? .549f : .682f) * 22050.0f + 48.0f * osc((uint32_t)(ec.lfo * 4294967040.0f)); di = (uint32_t)d; a = d - (float)di;
            x = (float)ecb[(w - di) & (ECN - 1)] * (1 - a) + (float)ecb[(w - di - 1) & (ECN - 1)] * a; x *= 3.0517578e-5f;
            ec.l1 += (x - ec.l1) * .48f; ec.l2 += (ec.l1 - ec.l2) * .48f; ec.hp += (ec.l2 - ec.hp) * .06f; y = sat((ec.l2 - ec.hp) * 1.4f) * .72f;
            { float z = fm_clampf(v + y * .6f, -1, 1); ecb[w & (ECN - 1)] = (int16_t)(z * 32000.0f); } ec.w++; ec.y1 = y; el = (ec.y0 + ec.y1) * .5f;
            x = brs[i] + v * .8f + y * .35f * spc + wa * .8f * (bl[i] + br[i]); rv.hp += (x - rv.hp) * .07f; x -= rv.hp;
            for (q = 0; q < 3; q++) { float *b = apb + off + rv.ap[q], t = *b, u = x - .6f * t; *b = u; x = t + .6f * u; off += APL[q]; if (++rv.ap[q] >= APL[q]) rv.ap[q] = 0; }
            for (q = 0, off = 0; q < 8; q++) { o[q] = fdb[off + rv.p[q]]; su += o[q]; off += FDL[q]; }
            su *= .25f;
            for (q = 0, off = 0; q < 8; q++) { float u = (o[q] - su) * fb; rv.z[q] += (u - rv.z[q]) * .62f; fdb[off + rv.p[q]] = rv.z[q] + x * .35f + 1e-18f; off += FDL[q]; if (++rv.p[q] >= FDL[q]) rv.p[q] = 0; }
            rv.l1 = (o[0] - o[2] + o[4] - o[6]) * .62f; rv.r1 = (o[1] - o[3] + o[5] - o[7]) * .62f; l = (rv.l0 + rv.l1) * .5f; r = (rv.r0 + rv.r1) * .5f;
        }
        { float g = .5f * spc * (1 + .8f * wa); bl[i] += v * .34f + el * .3f * spc + l * g; br[i] += v * .34f + el * .3f * spc + r * g; }
      } }
    /* efectos sobre todo */
    { float len = STEP_LEN[sq.beat] * RATE_MUL[ep.rate]; int32_t L = (int32_t)fm_minf(len, FXN - 2), GL = (int32_t)len, per = (int32_t)fm_clampf(STEP_LEN[sq.beat] * 4, 26460, 36000), dly[3]; float ff = 0; static float fgn = 1;
      for (k = 0; k < 3; k++) { int32_t d = (int32_t)(SR / ep.reso[k]); dly[k] = d > 1023 ? 1023 : d; }
      if (fx.t[FX_ST] > 0 && L != fx.L && L > fx.L) fx.sn = 0;
      if (fx.t[FX_ST] > 0 || fx.g[FX_ST] < .001f) fx.L = L;
      for (i = 0; i < n; i++) {
        float a = bl[i], b = br[i], m = (a + b) * .5f, v; int st = fx.t[FX_ST] > 0 || fx.g[FX_ST] > .001f, sc = !st && (fx.t[FX_SC] > 0 || fx.g[FX_SC] > .001f);
        for (k = 0; k < NFX; k++) fx.g[k] += (fx.t[k] - fx.g[k]) * (k == FX_WA ? .0003f : .0016f);
        fx.f += (ep.filt - fx.f) * .0004f;
        if (st) {                            /* stutter: graba un trozo y lo repite, cada vuelta mas suave */
            int32_t p = fx.sn % fx.L; if (fx.sn < fx.L) fxb[p] = (int16_t)(fm_clampf(m, -1, 1) * 32000.0f);
            else { float e = 1 - .06f * (float)(fx.sn / fx.L); e = e < .4f ? .4f : e; if (p < 220) e *= (float)p * .00455f; if (fx.L - p < 220) e *= (float)(fx.L - p) * .00455f; v = (float)fxb[p] * 3.125e-5f * e; a += (v - a) * fx.g[FX_ST]; b += (v - b) * fx.g[FX_ST]; }
            fx.sn++; fx.frozen = 1;
        } else if (sc) {                     /* scratch: una mano que va y viene sobre lo ultimo que sono */
            uint32_t pi = 4294967295u / (uint32_t)per; float d = 2 + .24f * SR * (1 + osc((uint32_t)fx.kn * pi + 0xC0000000u)) * (.6f + .4f * osc((uint32_t)fx.kn * (pi / 3u))); int32_t j; float h; d = (float)(FXN - 2) - d; j = (int32_t)d; h = d - (float)j; j = (j + fx.w) % FXN;
            v = ((float)fxb[j] * (1 - h) + (float)fxb[(j + 1) % FXN] * h) * 3.125e-5f; a += (v - a) * fx.g[FX_SC]; b += (v - b) * fx.g[FX_SC]; fx.kn++;
        } else { if (fx.frozen) { fx.frozen = 0; fx.w = 0; } fxb[fx.w] = (int16_t)(fm_clampf(m, -1, 1) * 32000.0f); if (++fx.w >= FXN) fx.w = 0; }
        if (fx.g[FX_RE] > .0005f || fx.cz[0] * fx.cz[0] > 1e-9f) { float x = (a + b) * .055f * fx.g[FX_RE], l = 0, r = 0; for (k = 0; k < 3; k++) { uint32_t p = fx.cp[k]; float o = cmb[k][(p - (uint32_t)dly[k]) & 1023u]; fx.cz[k] += (o - fx.cz[k]) * .42f; cmb[k][p] = x + fx.cz[k] * .972f; fx.cp[k] = (p + 1) & 1023u; l += o * (k == 2 ? .5f : 1); r += o * (k == 1 ? .5f : 1); } a = a * (1 - .5f * fx.g[FX_RE]) + l * .8f; b = b * (1 - .5f * fx.g[FX_RE]) + r * .8f; }
        { static const float GP[8] = {1, 0, 1, 1, 0, 1, 0, .6f}; if (GL < 1) GL = 1; fx.ge += (GP[(fx.gn / GL) & 7] - fx.ge) * .0022f; fx.gn++; v = 1 - fx.g[FX_GA] * .92f * (1 - fx.ge); a *= v; b *= v; }
        if (!(i & 15u)) { float q; ff = fm_fabsf(fx.f); float rq = fm_minf(1, ff * 3); fgn = 1 - .3f * rq; q = 1.0f / (1.25f - 1.03f * rq); svf_set(&fx.fl, fx.f < 0 ? 16000.0f * fm_powf(.014f, ff) : 26.0f * fm_powf(110.0f, ff), q); fx.fr.w = fx.fl.w; fx.fr.k = fx.fl.k; fx.fr.d = fx.fl.d; }
        if (ff > .004f) { float l1, l2, m1, m2, mx = fm_minf(1, ff * 18), fa_ = a * fgn, fb_ = b * fgn; m1 = svf(&fx.fl, fa_, &l1); m2 = svf(&fx.fr, fb_, &l2); if (fx.f < 0) { a += (l1 - a) * mx; b += (l2 - b) * mx; } else { a += (fa_ - fx.fl.k * m1 - l1 - a) * mx; b += (fb_ - fx.fr.k * m2 - l2 - b) * mx; } }
        { float d = 1 - .6f * fx.g[FX_WA]; (void)d; bl[i] = tope(a * GSAL); br[i] = tope(b * GSAL); }
      } }
}
