/* SPDX-License-Identifier: GPL-3.0-only */
/* IN C's ensemble: up to 16 players walk through a piece (a list of fragments: Terry Riley's In C, 53 of them, or
 * one arranged from the pool), each one repeating its fragment until it moves on, never more than inc_spread
 * fragments ahead of the slowest one still playing (Riley's direction: stay within 2 or 3 of each other; a player on
 * HOLD does not count, the others may leave it behind); an eighth-note pulse on high C under it all. No platform
 * calls (the VIBE port takes this file as it is).
 *
 * The pool of fragments, by id: 0..52 In C's (ROM, protected), INC_ID_USER.. the INC_NUSER user fragments
 * (inc_user[], RAM, len 0 = an empty slot), INC_ID_EDIT the editor's buffer (inc_edit). A piece: inc_piece_t, its
 * voices (players 1..voices play) and its list of ids; the main loop writes inc_piece, then inc_piece_ver++: the ISR
 * takes the new list at once (a player past its end goes to its last fragment). A fragment the main loop changes
 * while it plays: its notes are read as they come (memory-safe, at worst a note missed).
 *
 * Define before the #include:
 *   INC_SOUND(p, note, vel)   player p (0..15; 16 = the pulse) starts a note (vel 1..127) or ends it (vel 0). The note
 *                             is as it sounds (inc_transpose[p] applied). Called from inc_tick (the audio ISR)
 *
 * The ISR calls inc_tick() once per clock tick (24 a quarter) while the transport runs, inc_silence() when it stops.
 * The main loop writes only the requests (one writer each, no lock):
 *   inc_adv_req[p]++          a short press: p moves on at the end of the repeat it is in (waits while the spread
 *                             would break; before its entry it comes in; at #53 it ends that player's part)
 *   inc_hold[p]               1: p stays on its fragment (a short press still moves it on, one at a time)
 *   inc_silent                bit p: p plays on unheard (muted, or another is soloed): no sound, no MIDI
 *   inc_auto                  1: the players move on by themselves (Riley's "each at their own pace")
 *   inc_pulse_on              the pulse
 *   inc_transpose[p]          semitones added to p's notes (its instrument's register and its octave)
 *   inc_rep_min, inc_rep_max  repeats before moving on (auto), for a fragment of a bar (4 beats): a shorter one
 *                             repeats more, a longer one less (at least once). #53 too: then the player stops.
 *                             Before it comes in, a player rests 0..inc_rep_max bars (silent repeats of #1)
 *   inc_spread                how far the players may drift apart, fragments (1..52)
 *   inc_reset_req++           start the piece again (each writer its own counter: inc_reset_req, inc_reset_rt)
 *   inc_audition              0, or a fragment's id + 1: only that fragment plays, looped, as player INC_AUD (the piano
 *                             roll); the ensemble waits where it is, silent. inc_aud_transpose: its semitones
 * and reads what the ISR shows: inc_frag[p] (the place in the piece's list), inc_state[p] (INC_WAIT, INC_PLAY, INC_DONE), inc_note_cnt[p]
 * (counts p's notes: the LEDs), inc_adv_seen[p] (inc_adv_req - inc_adv_seen: presses still waiting), inc_finished,
 * inc_aud_pos (the audition's tick in its fragment). */
#pragma once
#include <stdint.h>
#include "inc_tables.h"

#define INC_NP 16u
#define INC_PULSE 16u
#define INC_AUD 17u                             /* the audition (inc_audition) */
#define INC_NUSER 64u                           /* user fragments */
#define INC_UEV 32u                             /* notes in one */
#define INC_ULEN (8u * 4u * INC_PPQN)           /* ticks, at most (8 bars) */
#define INC_ID_USER INC_NFRAG
#define INC_ID_EDIT (INC_NFRAG + INC_NUSER)
#define INC_NID (INC_ID_EDIT + 1u)
#define INC_PMAX 64u                            /* fragments in a piece */

typedef struct { uint16_t len; uint8_t n, pad; inc_ev_t ev[INC_UEV]; } inc_ufrag_t;   /* sorted by start */
typedef struct { uint8_t voices, n, frag[INC_PMAX]; } inc_piece_t;
static inc_ufrag_t inc_user[INC_NUSER], inc_edit;
static inc_piece_t inc_piece;                   /* the main loop writes, then inc_piece_ver++ */
static volatile uint32_t inc_piece_ver;
static inc_piece_t inc_pc;                      /* the ISR's copy */
static uint32_t inc_pc_ver = ~0u;

static void inc_piece_inc(inc_piece_t *q)       /* In C itself: 16 players, the 53 in order */
{
    uint32_t i;
    q->voices = 16; q->n = INC_NFRAG;
    for (i = 0; i < INC_PMAX; i++) q->frag[i] = (uint8_t)(i < INC_NFRAG ? i : 0u);
}
static const inc_ufrag_t *inc_uf(uint32_t id) { return id == INC_ID_EDIT ? &inc_edit : &inc_user[id - INC_ID_USER]; }
static uint32_t inc_flen(uint32_t id)           /* ticks (an empty one: an eighth's rest) */
{
    uint32_t l;
    if (id < INC_NFRAG) return INC_FRAG_LEN[id];
    if (id >= INC_NID) return INC_EIGHTH;
    l = inc_uf(id)->len;
    return l < INC_EIGHTH ? INC_EIGHTH : l > INC_ULEN ? INC_ULEN : l;
}
static uint32_t inc_fn(uint32_t id)             /* its notes */
{
    uint32_t n;
    if (id < INC_NFRAG) return (uint32_t)(INC_FRAG_EV[id + 1u] - INC_FRAG_EV[id]);
    if (id >= INC_NID) return 0;
    n = inc_uf(id)->n;
    return n > INC_UEV ? INC_UEV : n;
}
static const inc_ev_t *inc_fev(uint32_t id)
{
    return id < INC_NFRAG ? &INC_EV[INC_FRAG_EV[id]] : id < INC_NID ? inc_uf(id)->ev : INC_EV;
}
static uint32_t inc_last(void) { return inc_pc.n ? inc_pc.n - 1u : 0u; }
static uint32_t inc_id(uint32_t i) { return inc_pc.frag[i < INC_PMAX ? i : 0u]; }   /* the fragment at place i */
enum { INC_WAIT = 0, INC_PLAY = 1, INC_DONE = 2 };

/* the main loop writes */
static volatile uint8_t inc_adv_req[INC_NP], inc_hold[INC_NP];
static volatile uint32_t inc_silent, inc_auto = 1, inc_pulse_on = 1, inc_reset_req, inc_reset_rt;
static volatile int8_t inc_transpose[INC_NP];
static volatile uint32_t inc_rep_min = 8, inc_rep_max = 20, inc_spread = 3;
static volatile uint32_t inc_audition;
static volatile int8_t inc_aud_transpose;
static volatile uint32_t inc_aud_pos;           /* (the ISR writes) */
/* the ISR writes */
static volatile uint8_t inc_frag[INC_NP], inc_state[INC_NP], inc_adv_seen[INC_NP];
static volatile uint32_t inc_note_cnt[INC_NP], inc_finished;

static struct {
    uint16_t pos;                               /* the tick in the fragment's repeat */
    uint16_t off_at;                            /* the sounding note ends at this pos */
    uint16_t ev;                                /* the next note of the fragment (0..) */
    uint8_t reps, target;                       /* repeats played; how many before moving on (auto); INC_WAIT: the
                                                 * silent repeats of the first fragment before it comes in */
    uint8_t sounding;                           /* the note sounding, 0 = none */
} inc_pl[INC_NP];
static uint32_t inc_t, inc_rng = 0x1C0FFEEu, inc_reset_seen, inc_reset_rt_seen, inc_pulse_note;

static uint32_t inc_rand(uint32_t n)            /* 0..n-1 (xorshift32) */
{
    inc_rng ^= inc_rng << 13; inc_rng ^= inc_rng >> 17; inc_rng ^= inc_rng << 5;
    return n ? inc_rng % n : 0u;
}

static uint32_t inc_target(uint32_t id)         /* repeats before moving on: min..max for a bar, so each fragment
                                                 * lasts about as long (8..20: a performance ~30 min at 120 BPM,
                                                 * tests/inc_engine_test.c) */
{
    uint32_t lo = inc_rep_min, hi = inc_rep_max, r, t;
    if (hi < lo) hi = lo;
    r = lo + inc_rand(hi - lo + 1u);
    t = (r * 4u * INC_PPQN + inc_flen(id) / 2u) / inc_flen(id);
    return t < 1u ? 1u : t > 255u ? 255u : t;
}
static uint32_t inc_wait_target(void)           /* the rest before a player comes in: 0..max bars, in repeats of the
                                                 * piece's first fragment */
{
    uint32_t l = inc_flen(inc_id(0)), r = inc_rand(inc_rep_max + 1u), t = (r * 4u * INC_PPQN + l / 2u) / l;
    return t > 255u ? 255u : t;
}

static void inc_end_note(uint32_t p)
{
    if (inc_pl[p].sounding) { INC_SOUND(p, inc_pl[p].sounding, 0u); inc_pl[p].sounding = 0; }
}

#define INC_GATE_PCT 90u                        /* a note sounds this much of its length: long ones too stay apart */
static uint32_t inc_gate(uint32_t dur)          /* ticks a note of dur ticks sounds (at least 1) */
{
    uint32_t g = dur * INC_GATE_PCT / 100u;
    return g ? g : 1u;
}

static struct { uint32_t frag, pos, ev, active; uint16_t off_at; uint8_t sounding; } inc_aud;

static void inc_ensemble_silence(void)
{
    uint32_t p;
    for (p = 0; p < INC_NP; p++) inc_end_note(p);
    if (inc_pulse_note) { INC_SOUND(INC_PULSE, inc_pulse_note, 0u); inc_pulse_note = 0; }
}
static void inc_aud_end(void)
{
    if (inc_aud.sounding) { INC_SOUND(INC_AUD, inc_aud.sounding, 0u); inc_aud.sounding = 0; }
}
static void inc_silence(void)                   /* the transport stopped: every note ends, places stay */
{
    inc_ensemble_silence();
    inc_aud_end();
    inc_aud.active = 0;                         /* (the next audition starts its fragment from the top) */
}

static void inc_aud_tick(uint32_t want)         /* the audition: fragment id want - 1, looped, nothing else */
{
    uint32_t id = want - 1u, n;
    const inc_ev_t *ev;
    if (id >= INC_NID) id = 0;
    if (!inc_aud.active) { inc_ensemble_silence(); inc_aud.active = 1; inc_aud.frag = 0xFFFFu; }
    if (id != inc_aud.frag) { inc_aud_end(); inc_aud.frag = id; inc_aud.pos = 0; inc_aud.ev = 0; }
    if (inc_aud.pos >= inc_flen(id)) { inc_aud.pos = 0; inc_aud.ev = 0; }
    if (inc_aud.sounding && inc_aud.pos >= inc_aud.off_at) inc_aud_end();
    ev = inc_fev(id); n = inc_fn(id);
    while (inc_aud.ev < n && ev[inc_aud.ev].start <= inc_aud.pos) {   /* (one moved behind the playhead: skipped) */
        const inc_ev_t *e = &ev[inc_aud.ev++];
        int32_t nt = (int32_t)e->note + inc_aud_transpose;
        if (e->start != inc_aud.pos) continue;
        inc_aud_end();
        inc_aud.sounding = (uint8_t)(nt < 1 ? 1 : nt > 127 ? 127 : nt);
        inc_aud.off_at = (uint16_t)(e->start + inc_gate(e->dur));
        INC_SOUND(INC_AUD, inc_aud.sounding, e->vel);
    }
    inc_aud_pos = inc_aud.pos;
    inc_aud.pos++;
}

static void inc_start_frag(uint32_t p, uint32_t f)   /* place f of the piece */
{
    inc_pl[p].pos = 0;
    inc_pl[p].ev = 0;
    inc_pl[p].reps = 0;
    inc_pl[p].target = (uint8_t)inc_target(inc_id(f));
    inc_frag[p] = (uint8_t)f;
}
static void inc_wait(uint32_t p)                /* p rests, then comes in at the top */
{
    inc_start_frag(p, 0);
    inc_state[p] = INC_WAIT;
    inc_pl[p].target = (uint8_t)inc_wait_target();
}
static void inc_adopt(void)                     /* the piece the main loop wrote (checked: it may be half written) */
{
    uint32_t i;
    inc_pc_ver = inc_piece_ver;
    inc_pc = inc_piece;
    if (inc_pc.n > INC_PMAX) inc_pc.n = INC_PMAX;
    if (inc_pc.voices < 1u || inc_pc.voices > INC_NP) inc_pc.voices = INC_NP;
    for (i = 0; i < INC_PMAX; i++) if (inc_pc.frag[i] >= INC_NID) inc_pc.frag[i] = 0;
}

static void inc_reset(uint32_t seed)            /* the piece from the top: each player rests a while, then comes in */
{
    uint32_t p;
    inc_silence();
    if (seed) inc_rng = seed;
    inc_adopt();
    inc_t = 0;
    inc_finished = 0;
    for (p = 0; p < INC_NP; p++) {
        inc_wait(p);
        if (p >= inc_pc.voices || !inc_pc.n) inc_state[p] = INC_DONE;   /* (not in this piece) */
        inc_adv_seen[p] = inc_adv_req[p];       /* (presses before the start do not count) */
    }
}

static uint32_t inc_slowest(void)               /* the lowest fragment of those still in the piece (HOLD: not counted) */
{
    uint32_t p, m = inc_last();
    for (p = 0; p < INC_NP; p++)
        if (inc_state[p] != INC_DONE && !inc_hold[p] && inc_frag[p] < m) m = inc_frag[p];
    return m;
}

/* a repeat ended: move on, stay, or (at #53) leave */
static void inc_repeat_end(uint32_t p, uint32_t slowest)
{
    uint32_t f = inc_frag[p], pending = (uint8_t)(inc_adv_req[p] - inc_adv_seen[p]);
    uint32_t sp = inc_spread < 1u ? 1u : inc_spread;
    uint32_t last = inc_last();
    uint32_t can = f < last && (inc_hold[p] || f + 1u <= slowest + sp);   /* (a held one moved on by a tap: free) */
    if (inc_pl[p].reps < 255u) inc_pl[p].reps++;
    if (f >= last) {                        /* #53: its repeats like any other, then out (or out on a press) */
        if (pending) inc_adv_seen[p]++;
        if (pending || (inc_auto && !inc_hold[p] && inc_pl[p].reps >= inc_pl[p].target)) {
            inc_end_note(p);
            inc_state[p] = INC_DONE;
            return;
        }
    } else if (pending) {
        if (can) { inc_adv_seen[p]++; inc_start_frag(p, f + 1u); return; }   /* (blocked: the press waits) */
    } else if (can && inc_auto && !inc_hold[p] && inc_pl[p].reps >= inc_pl[p].target) {
        inc_start_frag(p, f + 1u);
        return;
    }
    inc_pl[p].pos = 0;                          /* again */
    inc_pl[p].ev = 0;
}

static void inc_tick(void)                      /* the ISR, 24 a quarter while the transport runs */
{
    uint32_t p, slowest, alive = 0;
    if (inc_reset_req != inc_reset_seen || inc_reset_rt != inc_reset_rt_seen) {
        inc_reset_seen = inc_reset_req; inc_reset_rt_seen = inc_reset_rt;
        inc_reset(inc_rng ^ (inc_t * 2654435761u));
    }
    {
        uint32_t want = inc_audition;
        if (want) { inc_aud_tick(want); return; }   /* (the ensemble waits: inc_t stands still too) */
        if (inc_aud.active) { inc_aud_end(); inc_aud.active = 0; }
    }
    if (inc_piece_ver != inc_pc_ver) {          /* the piece changed while it plays: at once */
        uint32_t old = inc_pc.voices;
        inc_adopt();
        for (p = 0; p < INC_NP; p++) {
            if (p >= inc_pc.voices || !inc_pc.n) { inc_end_note(p); inc_state[p] = INC_DONE; }
            else if (p >= old && !inc_finished) inc_wait(p);   /* (a voice added: it comes in) */
            else if (inc_frag[p] > inc_last()) { inc_end_note(p); inc_start_frag(p, inc_last()); }
        }
    }
    if (inc_finished) return;
    slowest = inc_slowest();
    for (p = 0; p < INC_NP; p++) {
        uint32_t f, id, n;
        const inc_ev_t *ev;
        if (inc_state[p] == INC_DONE) continue;
        alive++;
        if (inc_state[p] == INC_WAIT) {         /* resting: silent repeats of #1 (on its grid), then in */
            uint32_t pending = (uint8_t)(inc_adv_req[p] - inc_adv_seen[p]);
            if (inc_t % inc_flen(inc_id(0)) != 0u) continue;
            if (inc_t && inc_pl[p].reps < 255u) inc_pl[p].reps++;
            if (pending) inc_adv_seen[p]++;     /* (a tap: in now) */
            else if (!inc_auto || inc_hold[p] || inc_pl[p].reps < inc_pl[p].target) continue;
            inc_state[p] = INC_PLAY;
            inc_start_frag(p, 0);
        }
        if ((inc_silent >> p & 1u) && inc_pl[p].sounding) inc_end_note(p);   /* muted now: the note stops */
        f = inc_frag[p];
        if (inc_pl[p].pos >= inc_flen(inc_id(f))) {
            inc_repeat_end(p, slowest);
            if (inc_state[p] == INC_DONE) continue;
            f = inc_frag[p];
        }
        if (inc_pl[p].sounding && inc_pl[p].pos >= inc_pl[p].off_at) inc_end_note(p);   /* ends before the next starts */
        id = inc_id(f); ev = inc_fev(id); n = inc_fn(id);
        while (inc_pl[p].ev < n && ev[inc_pl[p].ev].start <= inc_pl[p].pos) {   /* (one moved behind: skipped) */
            const inc_ev_t *e = &ev[inc_pl[p].ev++];
            if (e->start != inc_pl[p].pos) continue;
            inc_end_note(p);
            if (inc_silent >> p & 1u) continue;
            {
                int32_t n = (int32_t)e->note + inc_transpose[p];
                inc_pl[p].sounding = (uint8_t)(n < 1 ? 1 : n > 127 ? 127 : n);
            }
            inc_pl[p].off_at = (uint16_t)(e->start + inc_gate(e->dur));   /* (90 %: air between the notes) */
            INC_SOUND(p, inc_pl[p].sounding, e->vel);
            inc_note_cnt[p]++;
        }
        inc_pl[p].pos++;
    }
    /* the pulse: high C in eighths, from the first tick to the last player out */
    if (inc_pulse_note && inc_t % INC_EIGHTH == INC_EIGHTH / 2u) { INC_SOUND(INC_PULSE, inc_pulse_note, 0u); inc_pulse_note = 0; }
    if (inc_t % INC_EIGHTH == 0u && inc_pulse_on && alive) {
        inc_pulse_note = 84;                    /* C6 */
        INC_SOUND(INC_PULSE, inc_pulse_note, (inc_t / INC_EIGHTH) % 2u ? 64u : 84u);
    }
    if (!alive) { inc_silence(); inc_finished = 1; }
    inc_t++;
}
