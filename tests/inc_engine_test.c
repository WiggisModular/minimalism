/* SPDX-License-Identifier: GPL-3.0-only */
/* IN C's ensemble on a computer (inc_engine.h, no FM-1): whole performances tick by tick.
 *   cc -O1 -Wall -Ifirmware/src -o build/host/inc_engine_test tests/inc_engine_test.c && build/host/inc_engine_test
 * Checks: every player rests 0..max bars (on #1's grid), comes in, reaches #53 and leaves after its repeats there
 * (without waiting for the others), the piece ends; the spread never passes inc_spread (1, 3, 8); a held
 * player never moves on by itself, and does not hold the others back; the repeats scale with the fragment's length; a tap moves a player exactly one fragment; every note-on has its note-off (per channel
 * and note); a silent (muted) player sends nothing; the score's lengths are whole eighths; a note sounds 90 % of its length; the audition (the piano
 * roll) plays its fragment alone, looped and transposed, the ensemble silent and in place, and ends clean. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static int on_cnt[18][128];                     /* notes sounding, per player and note */
static long notes[18], bad_off, muted_notes;
static uint32_t note_lo[18] = {999}, note_hi[18];
static uint32_t silent_test;
static void sound(uint32_t p, uint32_t note, uint32_t vel)
{
    if (vel) {
        if (silent_test >> p & 1u) muted_notes++;
        on_cnt[p][note]++; notes[p]++;
        if (note < note_lo[p]) note_lo[p] = note;
        if (note > note_hi[p]) note_hi[p] = note;
    } else if (--on_cnt[p][note] < 0) bad_off++;
}
#define INC_SOUND(p, note, vel) sound(p, note, vel)
#include "inc_engine.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint32_t spread_now(void)
{
    uint32_t p, lo = 99, hi = 0;
    for (p = 0; p < INC_NP; p++)
        if (inc_state[p] != INC_DONE && !inc_hold[p]) { if (inc_frag[p] < lo) lo = inc_frag[p]; if (inc_frag[p] > hi) hi = inc_frag[p]; }
    return hi >= lo && lo != 99 ? hi - lo : 0;
}

static long early_out;                          /* players out of #53 while another was still before it */
static void performance(uint32_t seed, uint32_t spread)
{
    uint32_t t, p, max_spread = 0, entered = 0, in_at[INC_NP] = {0};
    memset(on_cnt, 0, sizeof on_cnt); memset(notes, 0, sizeof notes); bad_off = 0;
    inc_auto = 1; inc_pulse_on = 1; inc_silent = 0; silent_test = 0; inc_spread = spread;
    memset((void *)inc_hold, 0, sizeof inc_hold);
    inc_reset(seed);
    for (t = 0; t < 24u * 120u * 240u && !inc_finished; t++) {   /* up to 4 h at 120 */
        uint32_t before[INC_NP], st[INC_NP], s;
        for (p = 0; p < INC_NP; p++) before[p] = inc_frag[p], st[p] = inc_state[p];
        inc_tick();
        for (p = 0; p < INC_NP; p++) {
            CHECK(inc_frag[p] == before[p] || inc_frag[p] == before[p] + 1u, "seed %u: player %u jumped", seed, p);
            if (st[p] == INC_WAIT && inc_state[p] == INC_PLAY) {   /* in: on #1's grid, after 0..max bars */
                entered++; in_at[p] = t;
                CHECK(t % INC_FRAG_LEN[0] == 0u, "seed %u: player %u came in off the grid (%u)", seed, p + 1u, t);
                CHECK(t <= (inc_rep_max * 96u + 36u) / 72u * 72u, "seed %u: player %u came in late (%u)", seed, p + 1u, t);
            }
            if (st[p] == INC_PLAY && inc_state[p] == INC_DONE) {
                uint32_t q, behind = 0;
                CHECK(before[p] == inc_last(), "seed %u: player %u out at #%u", seed, p + 1u, before[p] + 1u);
                for (q = 0; q < INC_NP; q++) behind |= inc_state[q] != INC_DONE && inc_frag[q] < inc_last();
                early_out += behind;
            }
        }
        if ((s = spread_now()) > max_spread) max_spread = s;
    }
    CHECK(inc_finished, "seed %u: the piece never ended", seed);
    CHECK(entered == INC_NP, "seed %u: %u players came in", seed, entered);
    {   uint32_t lo = ~0u, hi = 0;
        for (p = 0; p < INC_NP; p++) { if (in_at[p] < lo) lo = in_at[p]; if (in_at[p] > hi) hi = in_at[p]; }
        CHECK(hi > lo, "seed %u: everyone came in together", seed); }
    CHECK(max_spread <= spread, "seed %u: spread %u, allowed %u", seed, max_spread, spread);
    for (p = 0; p < 17u; p++) {
        uint32_t n;
        for (n = 0; n < 128u; n++) CHECK(on_cnt[p][n] == 0, "seed %u: player %u note %u left on (%d)", seed, p, n, on_cnt[p][n]);
    }
    CHECK(bad_off == 0, "seed %u: %ld note-offs without a note-on", seed, bad_off);
    printf("seed %08x spread %u: %u ticks = %u min %u s at 120 BPM, spread max %u, notes", seed, spread, t, t / 24u / 2u / 60u,
           t / 24u / 2u % 60u, max_spread);
    for (p = 0; p < INC_NP; p++) printf(" %ld", notes[p]);
    printf("\n");
}

static void run_ticks(uint32_t n) { while (n--) inc_tick(); }

static void set_piece(const inc_piece_t *q) { inc_piece = *q; inc_piece_ver++; }

int main(void)
{
    uint32_t f, p, i;
    inc_piece_t pc;
    inc_piece_inc(&pc);
    set_piece(&pc);                             /* In C */
    /* the score */
    for (f = 0; f < INC_NFRAG; f++) {
        CHECK(INC_FRAG_LEN[f] % INC_EIGHTH == 0u, "fragment %u: %u ticks", f + 1u, INC_FRAG_LEN[f]);
        for (i = INC_FRAG_EV[f]; i < INC_FRAG_EV[f + 1u]; i++) {
            CHECK(INC_EV[i].start + INC_EV[i].dur <= INC_FRAG_LEN[f], "fragment %u: event %u ends past the end", f + 1u, i);
            if (i > INC_FRAG_EV[f]) CHECK(INC_EV[i].start >= INC_EV[i - 1u].start + INC_EV[i - 1u].dur, "fragment %u: overlap", f + 1u);
        }
    }
    CHECK(INC_FRAG_LEN[34] == 768u, "35 is 32 beats");
    /* the gate: 90 % of a note, so even a long one ends before the next begins */
    CHECK(inc_gate(2) == 1u && inc_gate(6) == 5u && inc_gate(12) == 10u && inc_gate(96) == 86u && inc_gate(768) == 691u,
          "gate: %u %u %u %u %u", inc_gate(2), inc_gate(6), inc_gate(12), inc_gate(96), inc_gate(768));
    for (i = 0; i < INC_FRAG_EV[INC_NFRAG]; i++) CHECK(inc_gate(INC_EV[i].dur) < INC_EV[i].dur, "event %u: no gap", i);

    /* whole performances */
    performance(1, 3); performance(0xC0FFEEu, 3); performance(12345u, 1); performance(0xDEADBEEFu, 8);
    CHECK(early_out > 0, "#53: nobody left before the others got there (they should not wait)");
    inc_spread = 3;

    /* the repeats: min..max a bar, scaled by the fragment's length, at least once */
    inc_rep_min = inc_rep_max = 4;
    CHECK(inc_target(0) == 5u, "4 bars of #1 (1.5 beats): %u repeats, not 5", inc_target(0));
    CHECK(inc_target(9) == 32u, "4 bars of #10 (half a beat): %u, not 32", inc_target(9));
    CHECK(inc_target(34) == 1u, "#35 (32 beats): %u, not 1", inc_target(34));
    inc_rep_min = 2; inc_rep_max = 6;
    for (i = 0; i < 200u; i++) { uint32_t t = inc_target(9); CHECK(t >= 16u && t <= 48u, "#10 at 2..6 bars: %u", t); }
    inc_rep_min = 8; inc_rep_max = 20;

    /* transposition: player 3 an octave down (the score spans G3..B5 = 55..83) */
    inc_auto = 1; inc_silent = 0; memset((void *)inc_hold, 0, sizeof inc_hold);
    inc_transpose[2] = -12;
    inc_reset(5);
    note_lo[2] = 999; note_hi[2] = 0;
    run_ticks(24u * 1200u);
    CHECK(note_lo[2] >= 43u && note_hi[2] <= 71u && note_hi[2] > 0u, "transposed: player 3 played %u..%u", note_lo[2], note_hi[2]);
    inc_transpose[2] = 0;

    /* a held player stays (before its entry too: it rests), and does not hold the others back; a tap moves it
     * exactly one (the first: in, at #1) */
    inc_auto = 1; inc_silent = 0; memset((void *)inc_hold, 0, sizeof inc_hold);
    inc_reset(7);
    inc_hold[0] = 1;
    run_ticks(24u * 300u);                      /* 5 min at 120 */
    CHECK(inc_state[0] == INC_WAIT, "held: player 1 came in by itself");
    inc_adv_req[0]++;
    run_ticks(INC_FRAG_LEN[0] + 2u);
    CHECK(inc_state[0] == INC_PLAY && inc_frag[0] == 0u, "tap on a held, resting player: not in at #1");
    CHECK(inc_frag[0] == 0u, "held: player 1 moved to %u", inc_frag[0] + 1u);
    CHECK(spread_now() <= inc_spread, "held: the others' spread %u", spread_now());
    { uint32_t mx = 0; for (p = 1; p < INC_NP; p++) if (inc_frag[p] > mx) mx = inc_frag[p];
      CHECK(mx > inc_spread, "held: the others stayed with the held one (furthest at %u)", mx + 1u); }
    inc_adv_req[0]++;
    run_ticks(INC_FRAG_LEN[0] + 2u);
    CHECK(inc_frag[0] == 1u, "tap on a held player: at %u, not 2", inc_frag[0] + 1u);
    CHECK((uint8_t)(inc_adv_req[0] - inc_adv_seen[0]) == 0u, "tap still pending");
    run_ticks(24u * 120u);
    CHECK(inc_frag[0] == 1u, "held after the tap: moved on to %u", inc_frag[0] + 1u);

    /* manual: auto off, nobody comes in or moves; taps do, and are held back by the spread */
    inc_auto = 0; memset((void *)inc_hold, 0, sizeof inc_hold);
    inc_reset(9);
    run_ticks(24u * 120u);
    for (p = 0; p < INC_NP; p++) CHECK(inc_frag[p] == 0u && inc_state[p] == INC_WAIT, "manual: player %u moved by itself", p + 1u);
    for (i = 0; i < 5u; i++) inc_adv_req[3]++;  /* 5 taps on player 4: in, then 3 get through (the spread) */
    run_ticks(24u * 120u);
    CHECK(inc_frag[3] == inc_spread, "manual: 5 taps took player 4 to %u, not %u", inc_frag[3] + 1u, inc_spread + 1u);
    CHECK((uint8_t)(inc_adv_req[3] - inc_adv_seen[3]) == 1u, "manual: 1 tap should wait");

    /* a silent player plays on, sends nothing */
    inc_auto = 1;
    inc_reset(11);
    memset(on_cnt, 0, sizeof on_cnt);           /* (after the reset: its note-offs end the last section's notes) */
    silent_test = inc_silent = 1u << 5;
    muted_notes = 0;
    run_ticks(24u * 600u);
    CHECK(muted_notes == 0, "muted: player 6 sent %ld notes", muted_notes);
    CHECK(inc_frag[5] > 0u, "muted: player 6 stopped moving");
    inc_silence();
    for (p = 0; p < 18u; p++) for (f = 0; f < 128u; f++) CHECK(on_cnt[p][f] == 0, "silence: player %u note %u left on", p, f);

    /* the audition: fragment #7 alone, an octave down; the ensemble waits in place; SELECT changes it at once */
    {
        uint32_t before[INC_NP], f7 = 6u, nev = INC_FRAG_EV[7] - INC_FRAG_EV[6], q, n;
        inc_silent = silent_test = 0; inc_auto = 1;
        inc_reset(13);
        run_ticks(24u * 240u);
        for (p = 0; p < INC_NP; p++) before[p] = inc_frag[p];
        inc_aud_transpose = -12;
        inc_audition = f7 + 1u;
        memset(notes, 0, sizeof notes); note_lo[17] = 999; note_hi[17] = 0;
        inc_tick();                             /* (the first tick: the ensemble's notes end, #7 begins) */
        for (p = 0; p < 17u; p++) for (n = 0; n < 128u; n++) CHECK(on_cnt[p][n] == 0, "audition: player %u note %u still on", p, n);
        run_ticks(3u * INC_FRAG_LEN[f7] - 1u);
        for (p = 0; p < 17u; p++) CHECK(notes[p] == 0, "audition: player %u played %ld notes", p, notes[p]);
        CHECK(notes[17] == (long)(3u * nev), "audition: %ld notes in 3 passes of #7, not %u", notes[17], 3u * nev);
        CHECK(note_lo[17] >= 43u && note_hi[17] <= 71u, "audition: %u..%u, not an octave down", note_lo[17], note_hi[17]);
        for (p = 0; p < INC_NP; p++) CHECK(inc_frag[p] == before[p], "audition: player %u moved", p + 1u);
        inc_audition = 35;                      /* #35 (SELECT): at once, from its top */
        run_ticks(2);
        for (n = 0, q = 0; n < 128u; n++) q += (uint32_t)on_cnt[17][n];
        CHECK(q <= 1u, "audition: %u notes on after the change", q);
        inc_audition = 0;
        inc_tick();
        for (n = 0; n < 128u; n++) CHECK(on_cnt[17][n] == 0, "audition over: note %u left on", n);
        memset(notes, 0, sizeof notes);
        run_ticks(24u * 60u);
        for (p = 0, q = 0; p < INC_NP; p++) q += notes[p] > 0;
        CHECK(q >= 8u, "after the audition only %u players play again", q);
        inc_silence();
        for (n = 0; n < 128u; n++) CHECK(on_cnt[17][n] == 0, "silence: audition note %u left on", n);
    }

    /* a piece of the pool: 4 voices; a user fragment (U1: C D E, a bar), In C's #7, U1 again; the rest silent */
    {
        uint32_t n, q, plays[INC_NP] = {0};
        inc_ufrag_t *u = &inc_user[0];
        memset(u, 0, sizeof *u);
        u->len = 96; u->n = 3;
        for (i = 0; i < 3u; i++) { u->ev[i].note = (uint8_t)(60u + 2u * i); u->ev[i].vel = 100; u->ev[i].start = (uint16_t)(24u * i); u->ev[i].dur = 24; }
        memset(&pc, 0, sizeof pc);
        pc.voices = 4; pc.n = 3; pc.frag[0] = INC_ID_USER; pc.frag[1] = 6; pc.frag[2] = INC_ID_USER;
        set_piece(&pc);
        inc_auto = 1; inc_silent = silent_test = 0; inc_rep_min = 2; inc_rep_max = 4;
        memset((void *)inc_hold, 0, sizeof inc_hold);
        inc_reset(21);
        memset(on_cnt, 0, sizeof on_cnt); memset(notes, 0, sizeof notes); bad_off = 0;
        for (i = 0; i < 24u * 4u * 400u && !inc_finished; i++) {
            inc_tick();
            for (p = 0; p < INC_NP; p++) if (inc_state[p] == INC_PLAY) plays[p] = 1;
        }
        CHECK(inc_finished, "piece: never ended");
        for (p = 0; p < INC_NP; p++) CHECK(plays[p] == (p < 4u), "piece: player %u %s", p + 1u, p < 4u ? "never played" : "played (4 voices)");
        for (p = 4; p < INC_NP; p++) CHECK(notes[p] == 0, "piece: player %u played %ld notes", p + 1u, notes[p]);
        for (p = 0; p < 4u; p++) CHECK(notes[p] > 0, "piece: player %u silent", p + 1u);
        for (p = 0; p < 17u; p++) for (n = 0; n < 128u; n++) CHECK(on_cnt[p][n] == 0, "piece: player %u note %u left on", p, n);
        CHECK(bad_off == 0, "piece: %ld stray note-offs", bad_off);
        CHECK(note_lo[0] <= 60u, "piece: U1's C never played");

        /* changed while it plays: the list shrinks under the players (they go to its new end), a voice added */
        pc.n = 3; set_piece(&pc);
        inc_reset(23);
        run_ticks(24u * 4u * 3u);                  /* (3 bars: the piece still on) */
        CHECK(!inc_finished, "piece: over after 3 bars");
        pc.n = 1; pc.voices = 6; set_piece(&pc);
        run_ticks(2);
        for (p = 0; p < 6u; p++) CHECK(inc_frag[p] == 0u, "piece shrunk: player %u at place %u", p + 1u, inc_frag[p] + 1u);
        CHECK(inc_state[5] != INC_DONE, "piece: voice 6 added, not in");
        run_ticks(24u * 4u * 200u);
        CHECK(inc_finished, "piece shrunk: never ended");

        /* an empty piece: ends at once, a user fragment with no notes: a rest, no division by 0 */
        pc.n = 0; set_piece(&pc);
        inc_reset(25); run_ticks(3);
        CHECK(inc_finished, "empty piece: not finished");
        memset(&inc_user[1], 0, sizeof inc_user[1]);
        pc.n = 1; pc.voices = 2; pc.frag[0] = INC_ID_USER + 1u; set_piece(&pc);
        inc_reset(27); memset(notes, 0, sizeof notes);
        run_ticks(24u * 4u * 100u);
        CHECK(notes[0] == 0 && notes[1] == 0, "empty fragment: notes played");
        CHECK(inc_finished, "empty fragment: never ended");

        /* the editor's buffer as the audition: what is written is heard */
        inc_edit = *u;
        inc_audition = INC_ID_EDIT + 1u; inc_aud_transpose = 0;
        memset(notes, 0, sizeof notes);
        inc_reset(29); run_ticks(96u * 2u);
        CHECK(notes[17] == 6, "edit buffer audition: %ld notes in 2 passes, not 6", notes[17]);
        inc_edit.ev[2].note = 72; inc_edit.n = 2;   /* (an edit while it plays) */
        run_ticks(96u * 2u);
        CHECK(notes[17] == 10, "edit buffer after an edit: %ld notes, not 10", notes[17]);
        inc_audition = 0; inc_tick();
        for (n = 0; n < 128u; n++) CHECK(on_cnt[17][n] == 0, "edit audition: note %u left on", n);
        (void)q;
        inc_piece_inc(&pc); set_piece(&pc);
    }

    printf(fails ? "inc_engine_test: %d FAILED\n" : "inc_engine_test: all passed\n", fails);
    return fails != 0;
}
