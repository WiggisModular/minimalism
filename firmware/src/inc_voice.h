/* SPDX-License-Identifier: GPL-3.0-only */
/* MINIMALISM's 18 voices: 16 players, the pulse and the piano roll's audition, each one monophonic. A voice plays one
 * sound at a time (inc_tables.h INC_SND: an instrument, the pulse, or a drum), the way a cheap keyboard of the 90s did:
 * two operators (a modulator into a carrier's phase; the carrier a sine, a square, a pulse or a saw, naive, so they
 * alias), a sample held for INC_SND.hold frames (22, 15, 11 kHz) and cut to a few bits before the envelope, a
 * second oscillator (the modulator heard as a square: organs, reeds), vibrato that comes in late, a pitch drop and
 * a filtered noise source for the drums. Integers only; no platform calls (the VIBE port takes this file as it is).
 *
 *   iv_init()                         once: the sine table
 *   iv_note(v, snd, note, vel)        (ISR) voice v starts sound snd: at the MIDI note (as it sounds), or at the
 *                                     sound's own pitch (a drum)
 *   iv_off(v)                         (ISR) the note lets go: the release (a drum rings on)
 *   iv_render(out, n)                 (ISR) adds n stereo frames to out (L R L R ...), Q15
 *   iv_level[v]                       the mixer: 0..32767 (Q15), written by the main loop; 0 = silent
 *
 * The cost: per frame and sounding voice two phase steps, two multiplies and the held sample; every hold frames a
 * new sample (two table reads or a compare, a multiply; the second oscillator and the noise a few more); the
 * envelopes and the vibrato every IV_CTL frames, the gains glide across those frames (no zipper). A voice that
 * faded costs nothing. tests/sound_tour.c renders every sound and times the worst case against the old engine. */
#pragma once
#include <stdint.h>
#include "inc_tables.h"

#define IV_N 18u                                /* 16 players, the pulse, the audition (the piano roll) */
#define IV_CTL 16u                              /* frames per control step (tools/gen_inc.py: CTL) */
#define IV_TAB_BITS 11u
#define IV_Q24 (1 << 24)
#define IV_SUB_AMP 24000                        /* the second oscillator's square, before sub_q15 */

static int16_t iv_sin[1u << IV_TAB_BITS];       /* a cycle, Q15: RAM (4 KiB), the ISR reads no flash for it */
static volatile uint16_t iv_level[IV_N];        /* the mixer, Q15 (main loop writes) */

typedef struct {
    uint32_t ph_c, ph_m, inc_c, inc_m;          /* the phases; the steps without the pitch drop and the vibrato */
    int32_t env;                                /* Q24 */
    int32_t ienv;                               /* the index envelope: Q24, 1 at the note's start, decays */
    int32_t penv;                               /* the pitch drop: Q24, 1 at the start */
    int32_t gl, gr;                             /* the gains now (per frame) */
    int32_t vel_q15;
    uint32_t rng;                               /* the noise */
    int32_t nlp;                                /* the noise filter's state */
    uint32_t lfo;                               /* the vibrato's phase */
    int32_t hs;                                 /* the sample held */
    uint16_t vt;                                /* control steps since the note began (the vibrato's delay) */
    uint8_t hc;                                 /* frames until the next sample */
    uint8_t stage;                              /* 0 silent, 1 attack, 2 decay / sustain, 3 release */
    uint8_t note, snd;
} iv_t;
static iv_t iv[IV_N];

/* a note's phase step: f * 2^32 / 44100 (dinghy.c's INC_C9: MIDI 120..131, lower octaves shift right) */
static const uint32_t IV_INC_C9[12] = {
    815363807u, 863847862u, 915214929u, 969636441u, 1027294024u, 1088380105u,
    1153098554u, 1221665363u, 1294309365u, 1371273005u, 1452813141u, 1539201906u};
static uint32_t iv_inc(uint32_t note) { if (note > 131u) note = 131u; return IV_INC_C9[note % 12u] >> (10u - note / 12u); }

static int32_t iv_sine_calc(uint32_t ph)        /* (dinghy.c's parabola, ~0.1 %): fills the table */
{
    int32_t x = (int32_t)ph >> 16, ax = x < 0 ? -x : x, y, ay;
    y = (x * (32768 - ax)) >> 13;
    ay = y < 0 ? -y : y;
    y += ((((y * ay) >> 15) - y) * 7373) >> 15;
    return y > 32767 ? 32767 : y < -32767 ? -32767 : y;
}

static void iv_init(void)
{
    uint32_t i;
    for (i = 0; i < (1u << IV_TAB_BITS); i++)
        iv_sin[i] = (int16_t)iv_sine_calc(i << (32u - IV_TAB_BITS));
    for (i = 0; i < IV_N; i++) {
        iv_level[i] = 26000;
        iv[i].rng = 0x9E3779B9u * (i + 1u);
    }
}

static void iv_note(uint32_t v, uint32_t snd, uint32_t note, uint32_t vel)
{
    iv_t *o = &iv[v];
    const inc_snd_t *p = &INC_SND[snd];
    o->note = (uint8_t)note;
    o->snd = (uint8_t)snd;
    o->inc_c = p->fixed_inc ? p->fixed_inc : iv_inc(note);
    o->inc_m = (uint32_t)(((uint64_t)o->inc_c * p->ratio_q8) >> 8);
    o->vel_q15 = (int32_t)(vel * 258u);         /* 127 -> 32766 */
    o->ienv = IV_Q24;
    o->penv = IV_Q24;
    o->vt = 0;                                  /* (the vibrato waits again; its phase runs on) */
    if (o->stage == 0u || p->fixed_inc) { o->ph_c = o->ph_m = 0; o->hc = 1; }   /* (a drum hits from the top; a
                                                 * sounding tone keeps its phase and its held sample: no click) */
    if (!o->hc) o->hc = 1;
    if (p->fixed_inc) o->env = 0;
    o->stage = 1;
}

static void iv_off(uint32_t v)
{
    if (iv[v].stage && iv[v].stage < 3u) iv[v].stage = 3;
}

static int32_t iv_decay(int32_t x, int32_t to, uint32_t coef)   /* to + (x - to) * coef / 65536 */
{
    return to + (int32_t)(((int64_t)(x - to) * coef) >> 16);
}

static void iv_control(iv_t *o, const inc_snd_t *p)   /* one control step: the envelopes */
{
    switch (o->stage) {
    case 1:
        o->env += (int32_t)p->att;
        if (o->env >= IV_Q24) { o->env = IV_Q24; o->stage = 2; }
        break;
    case 2:
        o->env = iv_decay(o->env, (int32_t)p->sus, p->dec);
        if (!p->sus && o->env < 2000) { o->env = 0; o->stage = 0; }
        break;
    case 3:
        o->env = iv_decay(o->env, 0, p->rel);
        if (o->env < 2000) { o->env = 0; o->stage = 0; }
        break;
    }
    o->ienv = iv_decay(o->ienv, 0, p->idx_dec);
    if (p->pamt_q8) o->penv = iv_decay(o->penv, 0, p->pdec);
}

static int32_t iv_vibrato(iv_t *o, const inc_snd_t *p, uint32_t ic)   /* one control step: the carrier's step now */
{
    uint32_t x, ramp;
    int32_t tri;
    if (o->vt < 0xFFFFu) o->vt++;
    if (o->vt <= p->vib_del) return 0;
    ramp = o->vt - p->vib_del;                  /* (fades in over 256 steps, ~90 ms) */
    if (ramp > 256u) ramp = 256u;
    o->lfo += p->vib_inc;
    x = o->lfo >> 16;
    tri = (int32_t)(x < 32768u ? x * 2u : (65535u - x) * 2u) - 32768;   /* -32768..32766 */
    return (int32_t)(((((int64_t)ic * p->vib_q16) >> 16) * tri >> 15) * (int32_t)ramp >> 8);
}

static void iv_render(int32_t *out, uint32_t n)
{
    uint32_t v, f, i;
    for (v = 0; v < IV_N; v++) {
        iv_t *o = &iv[v];
        const inc_snd_t *p = &INC_SND[o->snd];
        uint32_t phc, phm, ic, im, wv = p->wave, hold = p->hold ? p->hold : 1u, hc;
        int32_t gl, gr, hs;
        if (!o->stage && !o->gl && !o->gr) continue;   /* silent: free */
        phc = o->ph_c; phm = o->ph_m;
        gl = o->gl; gr = o->gr;
        hc = o->hc ? o->hc : 1u; hs = o->hs;
        for (f = 0; f < n; f += IV_CTL) {
            int32_t a, tl, tr, dl, dr, k;
            iv_control(o, p);
            ic = o->inc_c; im = o->inc_m;
            if (p->pamt_q8) {                   /* the pitch drop: (1 + pamt * penv) */
                uint32_t up = (uint32_t)((((uint64_t)ic * p->pamt_q8) >> 8) * (uint64_t)o->penv >> 24);
                ic += up;
                im += (uint32_t)(((uint64_t)up * p->ratio_q8) >> 8);
            }
            if (p->vib_q16) {                   /* the vibrato: both operators, so the timbre stays */
                int32_t dv = iv_vibrato(o, p, ic);
                ic += (uint32_t)dv;
                im += (uint32_t)(int32_t)(((int64_t)dv * p->ratio_q8) >> 8);
            }
            /* the gain this step ends on: env (Q24) * velocity * mixer level * gain * the voice's place, as Q15 into
             * the Q15 wave (>> 15): a voice at full everything peaks near 32767 * gain_q12 / 4096 / 4 */
            a = (int32_t)(((int64_t)(o->env >> 9) * o->vel_q15) >> 15);              /* Q15 */
            a = (int32_t)(((int64_t)a * iv_level[v]) >> 15);
            a = (int32_t)(((int64_t)a * p->gain_q12) >> 14);                         /* (/4: 17 voices share the scale) */
            tl = (int32_t)(((int64_t)a * INC_PAN_L[v]) >> 15);
            tr = (int32_t)(((int64_t)a * INC_PAN_R[v]) >> 15);
            dl = (tl - gl) / (int32_t)IV_CTL;
            dr = (tr - gr) / (int32_t)IV_CTL;
            k = p->idx_sus + (int32_t)(((int64_t)(p->idx_pk - p->idx_sus) * o->ienv) >> 24);
            for (i = f; i < f + IV_CTL && i < n; i++) {
                phm += im;
                phc += ic;
                if (!--hc) {                    /* a new sample (the others hold it: the low sample rate) */
                    int32_t m = iv_sin[phm >> (32u - IV_TAB_BITS)], s;
                    uint32_t pc = phc + (uint32_t)m * (uint32_t)k;   /* (mod 2^32: wraps) */
                    hc = hold;
                    if (wv == 0u) s = iv_sin[pc >> (32u - IV_TAB_BITS)];
                    else if (wv == 4u) s = (int32_t)pc >> 16;             /* the saw */
                    else s = pc < p->pw ? p->whi : p->wlo;                 /* square, pulse */
                    if (p->sub_q15) s += (((int32_t)phm < 0 ? -IV_SUB_AMP : IV_SUB_AMP) * p->sub_q15) >> 15;
                    if (p->noise_q15) {         /* + the noise, filtered */
                        uint32_t r = o->rng;
                        int32_t x;
                        s = (s * p->tone_q15) >> 15;
                        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
                        x = (int32_t)(r >> 17) - 16384;          /* -16384..16383 */
                        o->nlp += ((x - o->nlp) * p->nf_a) >> 15;
                        x = p->nhp ? x - o->nlp : o->nlp;
                        s += (x * 2 * p->noise_q15) >> 15;
                        o->rng = r;
                    }
                    hs = s & p->qmask;          /* (the bits: the cheap keyboard's own grit) */
                }
                gl += dl; gr += dr;
                out[2u * i] += (hs * gl) >> 15;
                out[2u * i + 1u] += (hs * gr) >> 15;
            }
            gl = tl; gr = tr;                   /* (the rest of the division lands here) */
        }
        o->ph_c = phc; o->ph_m = phm;
        o->gl = gl; o->gr = gr;
        o->hc = (uint8_t)hc; o->hs = hs;
        if (!o->stage && gl < 4 && gr < 4 && gl > -4 && gr > -4) o->gl = o->gr = 0;
    }
}
