/* SPDX-License-Identifier: GPL-3.0-only */
/* MINIMALISM: minimal music on the M-VAVE FM-1, by the rules of Terry Riley's In C (1964), for 16 players and a pulse.
 * Each player has its own voice (a cheap keyboard of the 90s) and its own MIDI channel; the 16 white keys are the 16
 * players. Built on Dinghy (zvenson): platform.c is its plumbing, unchanged. The ensemble is in inc_engine.h, the
 * voices in inc_voice.h, the sounds in inc_tables.h (tools/gen_inc.py), the web app's link in ml_link.h: none of them
 * knows the FM-1. No score is in the firmware: the web app (web/minimalism.html) sends In C, or any MIDI file chopped
 * into fragments, into the user slots; a new FM-1 has the DEMO piece (MINIMALISM's own) in PIECE 1.
 *
 * What there is: FRAGMENTS (128 user slots U1..U128, up to 32 notes and 8 bars each), PIECES (PIECE 1..8, each a
 * list of up to 64 fragments, a number of voices and a name), ENSEMBLES (each voice's instrument, octave, level, mute
 * and solo: E1..E8). Edits play at once and are kept until SAVE.
 *
 *   white keys     player 1..16 (F3 .. G5). Tap: moves on to its next fragment at the end of the repeat it is in.
 *                  Hold (2 s): HOLD on / off: it stays on its fragment (its key glows). In the MIXER: mute
 *   PLAY           starts / stops (stopped, places stay); at the end: from the top
 *   REC            the piece from the top
 *   PRESETS        the ensemble 1..8 (its edits are let go)
 *   SELECT         the voice 1..16 that ALGORITHM and OCT- / OCT+ change
 *   ALGORITHM      the selected voice's instrument: 26 that play the notes, 4 drum kits (a note's name picks a drum)
 *   USB SysEx      the web app: fragments and pieces in and out (ml_link.h)
 *   OCT- OCT+      the selected voice an octave down / up (-3..+3)
 *   HOME           KNOB 1 / 2 the fewest / most repeats of a fragment (as they are, whatever its length),
 *                  KNOB 3 the spread (how many fragments the players may drift apart; HOLD does not count),
 *                  KNOB 4 tempo
 *   GLO            the MIXER, 4 pages of 4 voices, GLO again = the next page; KNOB 1..4 the levels (CC 7 out);
 *                  a white key mutes / unmutes its voice (it plays on, unheard and without MIDI; the key is lit)
 *   SEL (a tap)    ARRANGE the piece: KNOB 1 the piece (PIECE 1..8), KNOB 2 its voices, SELECT a place in its
 *                  list (the last: + to add one), ALGORITHM the fragment there (the slots in use), OCT- take it out,
 *                  OCT+ copy it, SEQ: edit it. SEL + key: mute (every page)
 *   SEQ (a tap)    the FRAGMENT editor (a piano roll): SELECT the fragment (U1..U128), a key writes a
 *                  note at the cursor and moves it on, KNOB 1 the cursor, KNOB 2 the length, KNOB 3 the velocity
 *                  (of the note there too), KNOB 4 the fragment's length, FX deletes the note, ARP a rest, OCT- /
 *                  OCT+ the keys' octave, ALGORITHM the instrument heard, PLAY: only this fragment, looped (the
 *                  ensemble waits where it is). SEQ + key: solo (every page)
 *   SAVE           what to save (SELECT: ENSEMBLE, PIECE, FRAGMENT) and where (ALGORITHM: the slot), SAVE again
 *                  writes it. Saving to another slot is a copy
 *   HOME (5 s)     HELP for the page it was pressed on; SELECT the next, any button back
 *   EDIT           SETTINGS: KNOB 1 the pulse, KNOB 2 auto (players move on by themselves), KNOB 3 SYNC AUTO /
 *                  INTERNAL; EDIT or HOME = back
 *   MIDI out       player p on channel p (1..16), the notes as they sound (a kit: General MIDI drum notes); the
 *                  pulse is not sent
 *   MIDI in        a clock (24 a quarter) leads the tempo; START plays from the top, STOP stops
 *   SMK-37         the 16 pads are the players too, coloured by what they do
 *
 * The UI is built on Foundation's framework (BridgeTech-Agent-Lab/foundation, foundation-v1.0.8, MPL-2.0, in
 * framework/ as it came; foundation.snapshot, docs/foundation-conformance.md): its page router for the pages, its LED
 * compositor for the buttons, its redraw signatures for the screen, its control descriptors for the knobs' ranges, its
 * Credits renderer for the last HELP page. The platform under it stays Dinghy's.
 *
 * Integers only (no FPU, no libgcc, no 64-bit division): docs/RULES.md. */
#include <stdint.h>
#define APP_NAME "MINIMALISM"
#define STORE_MAGIC 0x434E4931u                 /* "1INC": our settings, not another firmware's (from when this was
                                                 * called IN C: a new one would lose what is saved) */
static void app_idle(void);
static void app_rt(uint32_t st);
#define LCD_IDLE app_idle                       /* while the screen's DMA runs: MIDI out drains (platform.c) */
#define MIDI_RT_HOOK(st) app_rt(st)             /* clock and transport as they arrive (usb.c, midi_uart.c) */
#define LCD_MIRROR 1                            /* FM-1 Mirror: kit_mirror.h */
#include "platform.c"
/* Foundation's UI services (framework/, MPL-2.0; plain C, no fm1-base calls): the pages, the button LEDs, the redraws,
 * the knobs' ranges, the Credits page. control.h's pickup divides 64-bit values; it is never called (docs/RULES.md) */
#include "../../framework/page.h"
#include "../../framework/led.h"
#include "../../framework/display.h"
#include "../../framework/control.h"
#include "../../framework/render.h"

/* ---- MIDI out: the ISR plays, the main loop sends (midi_send is main-loop only): a ring, one writer each side */
#define OQ_N 512u
static volatile uint32_t oq[OQ_N], oq_w, oq_r, oq_lost;
static void oq_put(uint32_t st, uint32_t d1, uint32_t d2)
{
    if (oq_w - oq_r >= OQ_N) { oq_lost++; return; }
    oq[oq_w % OQ_N] = st | d1 << 8 | d2 << 16;
    oq_w++;
}
static void oq_drain(void)
{
    while (oq_r != oq_w) {
        uint32_t m = oq[oq_r % OQ_N];
        midi_send(m & 0xFFu, m >> 8 & 0x7Fu, m >> 16 & 0x7Fu);
        oq_r++;
    }
}

/* ---- the piece and its voices (the ISR) */
#include "inc_voice.h"
#define INC_SOUND(p, note, vel) app_sound(p, note, vel)
static void app_sound(uint32_t p, uint32_t note, uint32_t vel);
#include "inc_engine.h"
static volatile uint8_t voice_instr[16];        /* each player's instrument (main loop writes) */
static volatile uint8_t aud_instr;              /* the editor's instrument, or ARP's (main loop writes) */
static uint8_t thru_v;                          /* ARP: the voice whose sound plays the piece through */
static uint8_t midi_sent[16];                   /* the note each player's channel has on (a kit: its drum note) */
static uint32_t instr_snd(uint32_t ins, uint32_t note)   /* an instrument's sound for a note (a kit: its name's drum) */
{
    return ins < INC_NMELODIC ? ins : INC_KIT_SND[ins - INC_NMELODIC][note % 12u];
}
static void app_sound(uint32_t p, uint32_t note, uint32_t vel)
{
    if (p == INC_PULSE) {                       /* the pulse */
        if (vel) iv_note(p, INC_SND_PULSE, note, vel); else iv_off(p);
        return;
    }
    if (p == INC_AUD) {                         /* the editor's fragment: heard only (no MIDI) */
        if (vel) iv_note(p, instr_snd(aud_instr, note), note, vel); else if (iv[p].note == note) iv_off(p);
        return;
    }
    if (vel) {
        uint32_t ins = voice_instr[p], snd = instr_snd(ins, note), mnote = note;
        if (ins >= INC_NMELODIC) mnote = INC_KIT_GM[ins - INC_NMELODIC][note % 12u];   /* its General MIDI drum */
        iv_note(p, snd, note, vel);
        midi_sent[p] = (uint8_t)mnote;
        oq_put(0x90u | p, mnote, vel);
    } else {
        if (iv[p].note == note) iv_off(p);
        oq_put(0x80u | p, midi_sent[p], 0);
    }
}

#define CLOCK_TICK(tick, ofs) ((void)(tick), (void)(ofs), inc_tick())
#include "kit_clock.h"
#include "kit_mirror.h"

static void app_rt(uint32_t st)                 /* TIMER5: a master's START begins the piece again */
{
    clock_rt(st);
    if (st == 0xFAu && !clk_sync_int) inc_reset_rt++;
}

/* a key written in the editor is heard at once (when the fragment is not playing): the main loop asks, the ISR plays */
static volatile uint32_t pv_req;                /* note | vel << 8 | a count << 16 */
#define PV_STEPS 900u                           /* ~330 ms in 16-frame steps */

static volatile uint32_t isr_us, isr_us_max;    /* the render's cost (the SETTINGS page shows it) */
#ifdef DINGHY_HOST
#define fm1_ticks() 0u                          /* (the host has no cycle counter: DINGHY_PERF=1 measures there) */
#define FM1_TICKS_PER_US 24u
#endif
static void app_audio(int32_t *out, uint32_t n)
{
    static uint32_t was_run, pv_seen, pv_left, pv_note;
    uint32_t f, t0 = fm1_ticks(), us, req = pv_req;
    if (req != pv_seen) {
        pv_seen = req;
        if (!inc_audition) {
            int32_t nt = (int32_t)(req & 0xFFu) + inc_aud_transpose;
            pv_note = (uint32_t)(nt < 1 ? 1 : nt > 127 ? 127 : nt);
            iv_note(INC_AUD, instr_snd(aud_instr, pv_note), pv_note, req >> 8 & 0x7Fu);
            pv_left = PV_STEPS;
        }
    }
    for (f = 0; f < n; f += CLK_CTL) {          /* the clock in 16-frame steps, each note on its own step (~0.4 ms) */
        clock_audio(CLK_CTL);
        if (was_run && !clk_run) inc_silence(); /* stopped: every note ends */
        was_run = clk_run;
        if (pv_left && !--pv_left && !inc_audition && iv[INC_AUD].note == pv_note) iv_off(INC_AUD);
        iv_render(out + 2u * f, CLK_CTL);
    }
    us = (fm1_ticks() - t0) / FM1_TICKS_PER_US;
    isr_us = us;
    if (us > isr_us_max) isr_us_max = us;
}

/* ---- what survives a power-off: the settings and the 8 ensembles (the settings sector); the 8 pieces and their names
 * (slot SL_PIECE); the 512 user fragments as inc_store holds them (slots SL_FRAG, SL_FRAG + 1: its first SLOT_MAX
 * bytes, the rest) */
typedef struct {
    char name[12];
    uint8_t instr[16];                          /* 0..INC_NINSTR-1 */
    int8_t oct[16];                             /* -3..+3, on top of the instrument's register */
    uint8_t level[16];                          /* 0..127 */
    uint16_t mute, solo;                        /* bit p */
} ens_t;
#define NENS INC_NPRESET
#define NPIECE 8u                               /* PIECE 1..8 (set.piece; pcs.pc[0..7]) */
#define SET_VER 5u
#define SET_HEAD uint8_t ver, tempo, pulse, autoadv, sync_int, ens, rep_min, rep_max, spread, piece, ending, pad2
static struct {
    SET_HEAD;
    ens_t e[NENS];                              /* as saved */
} set;
static struct {
    inc_piece_t pc[NPIECE];
    char pname[NPIECE][12];                     /* the pieces' names ("" : PIECE n) */
} pcs;
#define SL_FRAG 0u
#define SL_PIECE 2u
#define FR_A (sizeof inc_store < SLOT_MAX ? (uint32_t)sizeof inc_store : (uint32_t)SLOT_MAX)
#define FR_B ((uint32_t)sizeof inc_store - FR_A)
_Static_assert(sizeof inc_store <= 2u * SLOT_MAX && sizeof pcs <= SLOT_MAX && SL_PIECE < NSLOT, "the store: its slots");
/* the versions before, read once and carried over: SET_VER 4 kept the pieces (64 places of the 128 slots) in the
 * settings sector, the fragments in blobs 0..7 (16 each, room for 32 notes each); SET_VER 3 had In C in the firmware
 * (fragment ids 0..52 its own, 53.. the 64 user slots; piece 0 was In C), SET_VER 2 had no pieces. The ensembles before
 * SET_VER 4 named the old sounds: the factory ensembles of the new ones take their place */
typedef struct { uint8_t voices, n, frag[64]; } piece4_t;
typedef struct { SET_HEAD; ens_t e[NENS]; piece4_t pc[NPIECE]; char pname[NPIECE][12]; } set4_t;
typedef struct { SET_HEAD; ens_t e[NENS]; piece4_t pc[NPIECE]; } set3_t;
typedef struct { uint8_t instr[16]; int8_t oct[16]; uint8_t level[16]; uint16_t mute, solo; } ens2_t;
typedef struct { SET_HEAD; ens2_t p[NENS]; } set2_t;
static union { set4_t v4; set3_t v3; set2_t v2; } set_old;
#define V3_NFRAG 53u                            /* (In C's fragments, in the firmware until SET_VER 3) */
#define V4_FPB 16u                              /* (SET_VER 4: fragments a blob, blobs) */
#define V4_NBLOB 8u
static ens_t cur;                               /* the ensemble as it plays, with its edits */
#define REP_MAX 64u

static void name_set(char *d, const char *s) { uint32_t i; for (i = 0; i < 11u && s[i]; i++) d[i] = s[i]; for (; i < 12u; i++) d[i] = 0; }
static void ens_factory(ens_t *q, uint32_t i)
{
    uint32_t v;
    name_set(q->name, INC_PRESET_NAME[i]);
    for (v = 0; v < 16u; v++) { q->instr[v] = INC_PRESET_INSTR[i][v]; q->oct[v] = INC_PRESET_OCT[i][v]; q->level[v] = 100; }
    q->mute = q->solo = 0;
}
static void set_defaults(void)
{
    uint32_t i;
    memset(&set, 0, sizeof set);
    set.ver = SET_VER; set.tempo = 120; set.pulse = 1; set.autoadv = 1; set.sync_int = 0; set.ens = 0;
    set.rep_min = 8; set.rep_max = 20; set.spread = 3; set.piece = 1;
    for (i = 0; i < NENS; i++) ens_factory(&set.e[i], i);
}
static void pcs_defaults(void)
{
    uint32_t i;
    memset(&pcs, 0, sizeof pcs);
    for (i = 0; i < NPIECE; i++) pcs.pc[i].voices = 16;
}
static void set_head_from(const set2_t *o)      /* (SET_HEAD is the same in every version) */
{
    set.tempo = o->tempo; set.pulse = o->pulse; set.autoadv = o->autoadv; set.sync_int = o->sync_int;
    set.ens = o->ens; set.rep_min = o->rep_min; set.rep_max = o->rep_max; set.spread = o->spread;
}
static void set_check(void)
{
    uint32_t i, v;
    set.ver = SET_VER;
    if (set.tempo < 40u || set.tempo > 240u) set.tempo = 120;
    set.pulse &= 1u; set.autoadv &= 1u; set.sync_int &= 1u;
    if (set.ens >= NENS) set.ens = 0;
    if (set.piece < 1u || set.piece > NPIECE) set.piece = 1;
    if (set.rep_min < 1u || set.rep_min > REP_MAX) set.rep_min = 8;
    if (set.rep_max < set.rep_min || set.rep_max > REP_MAX) set.rep_max = set.rep_min;
    if (set.spread < 1u || set.spread > INC_PMAX - 1u) set.spread = 3;
    if (set.ending > INC_END_LOOP) set.ending = INC_END_EACH;
    for (i = 0; i < NENS; i++) {
        ens_t *q = &set.e[i];
        q->name[11] = 0;
        for (v = 0; v < 16u; v++) {
            if (q->instr[v] >= INC_NINSTR) q->instr[v] = 0;
            if (q->oct[v] < -3 || q->oct[v] > 3) q->oct[v] = 0;
            if (q->level[v] > 127u) q->level[v] = 100;
        }
    }
}
static void pcs_check(void)
{
    uint32_t i, v;
    for (i = 0; i < NPIECE; i++) {
        inc_piece_t *q = &pcs.pc[i];
        if (q->voices < 1u || q->voices > 16u) q->voices = 16;
        if (q->n > INC_PMAX) q->n = 0;
        q->pad = 0;
        for (v = 0; v < INC_PMAX; v++) if (q->frag[v] >= INC_ID_EDIT || v >= q->n) q->frag[v] = 0;
        pcs.pname[i][11] = 0;
        for (v = 0; v < 11u; v++) if (pcs.pname[i][v] && (pcs.pname[i][v] < 0x20 || pcs.pname[i][v] > 0x7E)) pcs.pname[i][v] = '?';
    }
}
#define frag_check inc_frag_check
_Static_assert(INC_NDEMO <= INC_NUSER && INC_NDEMO <= INC_PMAX, "the DEMO fits the slots and a piece");
static void demo_seed(void)                     /* a new FM-1: the DEMO piece in U1.. and PIECE 1 */
{
    static inc_ufrag_t u;
    uint32_t f, i;
    for (f = 0; f < INC_NDEMO; f++) {
        memset(&u, 0, sizeof u);
        u.len = INC_DEMO_LEN[f];
        for (i = INC_DEMO_FRAG_EV[f]; i < INC_DEMO_FRAG_EV[f + 1u] && u.n < INC_UEV; i++) u.ev[u.n++] = INC_DEMO_EV[i];
        inc_uset(f, &u);
        pcs.pc[0].frag[f] = (uint16_t)(INC_ID_USER + f);
    }
    pcs.pc[0].n = INC_NDEMO; pcs.pc[0].voices = 16;
    name_set(pcs.pname[0], INC_DEMO_NAME);
    set.piece = 1;
}
static uint32_t frags_from_v4(void)             /* SET_VER 4's blobs into the pool (once); -> any */
{
    /* (each blob is read into the pool's far end, then put slot by slot at its front) */
    inc_ufrag_t *old = (inc_ufrag_t *)(void *)((uint8_t *)inc_store.ev + sizeof inc_store.ev - V4_FPB * sizeof(inc_ufrag_t));
    static inc_ufrag_t t;
    uint32_t i, k, any = 0, room = INC_POOL - (V4_FPB * sizeof(inc_ufrag_t) + sizeof(inc_ev_t) - 1u) / sizeof(inc_ev_t);
    for (i = 0; i < V4_NBLOB; i++) {
        if (inc_pool_used + V4_FPB * INC_UEV > room) break;   /* (no room left to read into: the rest stays out) */
        if (blob_load(i, old, V4_FPB * sizeof(inc_ufrag_t))) continue;
        for (k = 0; k < V4_FPB; k++) {
            t = old[k];
            frag_check(&t);
            if (t.len && !inc_uset(i * V4_FPB + k, &t)) any = 1;
        }
    }
    for (i = inc_pool_used; i < INC_POOL; i++) { inc_store.ev[i].note = inc_store.ev[i].vel = 0; inc_store.ev[i].start = inc_store.ev[i].dur = 0; }
    return any;
}
/* -> what to write now: 1 the settings, 2 the pieces, 4 the fragments (a new FM-1: the DEMO; an older store: carried
 * over) */
static uint32_t store_load(void)
{
    static inc_ufrag_t t, u;
    uint32_t i, v, found = 1, have_pcs = 0, out = 0, any = 0, v4 = 0;
    pcs_defaults();
    if (settings_load(&set, sizeof set) || set.ver != SET_VER) {
        set_defaults();
        out |= 1u;
        if (!settings_load(&set_old.v4, sizeof set_old.v4) && set_old.v4.ver == 4u) {   /* pieces in the settings */
            set_head_from((const set2_t *)&set_old.v4);
            set.piece = set_old.v4.piece; set.ending = set_old.v4.ending;
            for (i = 0; i < NENS; i++) set.e[i] = set_old.v4.e[i];   /* (already the sounds of now) */
            for (i = 0; i < NPIECE; i++) {
                const piece4_t *o = &set_old.v4.pc[i];
                inc_piece_t *q = &pcs.pc[i];
                q->voices = o->voices;
                q->n = o->n <= 64u ? o->n : 0u;
                for (v = 0; v < q->n; v++) q->frag[v] = o->frag[v];
                memcpy(pcs.pname[i], set_old.v4.pname[i], 12);
            }
            have_pcs = v4 = 1; out |= 2u;
        } else if (!settings_load(&set_old.v3, sizeof set_old.v3) && set_old.v3.ver == 3u) {   /* In C was in the firmware */
            set_head_from((const set2_t *)&set_old.v3);
            for (i = 0; i < NPIECE; i++) {      /* the pieces keep their user fragments (ids 53.. -> 0..) */
                const piece4_t *o = &set_old.v3.pc[i];
                inc_piece_t *q = &pcs.pc[i];
                q->voices = o->voices;
                for (v = 0; v < o->n && v < 64u; v++)
                    if (o->frag[v] >= V3_NFRAG && o->frag[v] < V3_NFRAG + 64u) q->frag[q->n++] = (uint16_t)(o->frag[v] - V3_NFRAG);
            }
            set.piece = set_old.v3.piece ? set_old.v3.piece : 1u;
            have_pcs = v4 = 1; out |= 2u;       /* (its fragments were in the same blobs) */
        } else if (!settings_load(&set_old.v2, sizeof set_old.v2) && set_old.v2.ver == 2u)
            set_head_from(&set_old.v2);         /* (before there were pieces) */
        else found = 0;
    }
    if (!have_pcs && slot_load(SL_PIECE, &pcs, sizeof pcs)) pcs_defaults();   /* (a failed load leaves rubbish) */
    set_check();
    pcs_check();
    cur = set.e[set.ens];
    if (slot_load(SL_FRAG, &inc_store, FR_A) || (FR_B && slot_load(SL_FRAG + 1u, (uint8_t *)&inc_store + FR_A, FR_B))) {
        memset(&inc_store, 0, sizeof inc_store);
        inc_offsets();
        if (v4 && frags_from_v4()) out |= 4u;
    } else inc_offsets();
    for (i = 0; i < INC_NUSER; i++) {           /* each one checked (as if it came in now) */
        if (!inc_store.len[i]) continue;
        any = 1;
        inc_uget(i, &t);
        u = t;
        frag_check(&t);
        if (memcmp(&t, &u, sizeof t)) inc_uset(i, &t);
    }
    if (!found && !any) { demo_seed(); return 7u; }
    return out;
}

static uint32_t silent_mask(void) { return (uint32_t)cur.mute | (cur.solo ? (uint32_t)(uint16_t)~cur.solo : 0u); }
static void apply_mix(void)                     /* the ensemble and the settings into the voices and the engine */
{
    uint32_t p, sil = silent_mask();
    for (p = 0; p < 16u; p++) {
        uint32_t ins = cur.instr[p];
        voice_instr[p] = (uint8_t)ins;
        inc_transpose[p] = (int8_t)(ins < INC_NMELODIC ? 12 * (INC_SND[ins].oct + cur.oct[p]) : 0);
        iv_level[p] = sil >> p & 1u ? 0u : (uint16_t)((uint32_t)cur.level[p] * cur.level[p] * 32767u / (127u * 127u));
    }
    iv_level[INC_PULSE] = set.pulse ? 20000u : 0u;
    iv_level[INC_AUD] = 26000u;
    inc_aud_transpose = (int8_t)(aud_instr < INC_NMELODIC ? 12 * (INC_SND[aud_instr].oct + (inc_through ? cur.oct[thru_v] : 0)) : 0);
    inc_silent = sil;
    inc_auto = set.autoadv;
    inc_pulse_on = set.pulse;
    inc_rep_min = set.rep_min;
    inc_rep_max = set.rep_max;
    inc_spread = set.spread;
    inc_end = set.ending;
}
static int quiet(void)
{
    uint32_t v;
    for (v = 0; v < IV_N; v++) if (iv[v].stage) return 0;
    return 1;
}

/* ---- the pool, the pieces */
static int frag_empty(uint32_t id) { return id >= INC_ID_USER && id < INC_ID_EDIT && !inc_ulen(id - INC_ID_USER); }
static void frag_get(uint32_t id, inc_ufrag_t *d)   /* a fragment as the editor holds it (an empty slot: a bar's rest) */
{
    memset(d, 0, sizeof *d);
    if (id < INC_ID_EDIT) {
        inc_uget(id - INC_ID_USER, d);
        if (!d->len) d->len = 4u * INC_PPQN;
    }
}
static uint32_t frag_first_empty(void)
{
    uint32_t u;
    for (u = 0; u < INC_NUSER; u++) if (!inc_ulen(u)) return INC_ID_USER + u;
    return INC_ID_USER;
}
static uint32_t pool_step(uint32_t id, int32_t e, int skip_empty)   /* e places on in the pool (around), U1..U512 */
{
    int32_t i = (int32_t)id, n = e < 0 ? -e : e, d = e < 0 ? -1 : 1, guard;
    while (n--) {
        guard = (int32_t)INC_ID_EDIT;           /* (all empty: it stays) */
        do {
            i += d;
            if (i < 0) i = (int32_t)INC_ID_EDIT - 1;
            if (i >= (int32_t)INC_ID_EDIT) i = 0;
        } while (skip_empty && frag_empty((uint32_t)i) && --guard > 0);
    }
    return (uint32_t)i;
}
static void piece_get(uint32_t k, inc_piece_t *d) { *d = pcs.pc[(k >= 1u && k <= NPIECE ? k : 1u) - 1u]; }
static void piece_changed(void) { inc_piece_ver++; }

/* the editor's buffer: a note in, out, the length (the ISR may be playing it: each step leaves it whole) */
static int frag_put(inc_ufrag_t *u, uint32_t pos, uint32_t dur, uint32_t note, uint32_t vel)
{
    uint32_t i, j, end = pos + dur;
    if (pos >= u->len) return -1;
    if (end > u->len) end = u->len;
    for (i = 0; i < u->n; i++)                  /* the one sounding at pos: up to it */
        if (u->ev[i].start < pos && u->ev[i].start + u->ev[i].dur > pos) u->ev[i].dur = (uint16_t)(pos - u->ev[i].start);
    for (i = j = 0; i < u->n; i++)              /* those starting under the new one: out */
        if (u->ev[i].start < pos || u->ev[i].start >= end) u->ev[j++] = u->ev[i];
    u->n = (uint8_t)j;
    if (u->n >= INC_UEV) return -1;
    for (i = u->n; i > 0u && u->ev[i - 1u].start > pos; i--) u->ev[i] = u->ev[i - 1u];
    u->ev[i].note = (uint8_t)note; u->ev[i].vel = (uint8_t)vel;
    u->ev[i].start = (uint16_t)pos; u->ev[i].dur = (uint16_t)(end - pos);
    u->n++;
    return 0;
}
static int frag_at(const inc_ufrag_t *u, uint32_t pos)   /* the note sounding at pos, or -1 */
{
    uint32_t i;
    for (i = 0; i < u->n; i++) if (u->ev[i].start <= pos && u->ev[i].start + u->ev[i].dur > pos) return (int)i;
    return -1;
}
static void frag_del(inc_ufrag_t *u, uint32_t i)
{
    if (i >= u->n) return;
    for (; i + 1u < u->n; i++) u->ev[i] = u->ev[i + 1u];
    u->n--;
}
static void frag_set_len(inc_ufrag_t *u, uint32_t len)
{
    uint32_t i, j;
    for (i = j = 0; i < u->n; i++)
        if (u->ev[i].start < len) {
            inc_ev_t e = u->ev[i];
            if (e.start + e.dur > len) e.dur = (uint16_t)(len - e.start);
            u->ev[j++] = e;
        }
    u->n = (uint8_t)j;
    u->len = (uint16_t)len;
}
static uint32_t frag_room(const inc_ufrag_t *u, uint32_t i)   /* the longest note i may be: to the next one or the end */
{
    return (i + 1u < u->n ? u->ev[i + 1u].start : u->len) - u->ev[i].start;
}
static uint32_t frag_hash(const inc_ufrag_t *u)
{
    const uint8_t *b = (const uint8_t *)u;
    uint32_t h = 2166136261u, i, n = 4u + u->n * sizeof(inc_ev_t);
    for (i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
    return h;
}

/* ---- the screen */
#define C_ACC RGB(255, 196, 64)                 /* warm yellow */
#define C_HOLD RGB(255, 120, 40)
#define C_MUTE RGB(220, 60, 60)
#define C_SOLO RGB(80, 200, 255)
#define C_TXT RGB(210, 210, 210)
#define C_OFF RGB(90, 90, 90)
#define C_DARK RGB(40, 40, 40)
static const uint8_t WHITE[16] = {0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26};   /* player -> key */
#define KEY_LO 53u                              /* the lowest key, F3 */
#define NKEYS 27u

static char *put(char *p, const char *a) { while (*a) *p++ = *a++; *p = 0; return p; }
static char *put_u(char *p, uint32_t v)
{
    char b[10];
    uint32_t n = 0;
    do { b[n++] = (char)('0' + v % 10u); v /= 10u; } while (v);
    while (n) *p++ = b[--n];
    *p = 0;
    return p;
}
static char *put_oct(char *p, int32_t o)
{
    *p++ = o < 0 ? '-' : '+';
    *p++ = (char)('0' + (o < 0 ? -o : o));
    *p = 0;
    return p;
}
static char *put_frag(char *p, uint32_t id, int hash)   /* U12 */
{
    (void)hash;
    if (id < INC_ID_EDIT) return put_u(put(p, "U"), id - INC_ID_USER + 1u);
    return put(p, "-");
}
static char *put_piece(char *p, uint32_t k)     /* its name, or PIECE 3 */
{
    if (k >= 1u && k <= NPIECE && pcs.pname[k - 1u][0]) return put(p, pcs.pname[k - 1u]);
    return put_u(put(p, "PIECE "), k);
}

static void cv_frame(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)   /* a 1-px outline */
{
    cv_rect(x, y, w, 1, c); cv_rect(x, y + h - 1, w, 1, c); cv_rect(x, y, 1, h, c); cv_rect(x + w - 1, y, 1, h, c);
}

/* the head: the piece's title, big and centred (* = edited); a line with the transport (left) and the ensemble (* =
 * edited) or a message (right); a line for what the page is about. Under the page, two rows for K1..K4: what each
 * does and its value. 240 x 240: title 0..32, lines 32..56 and 56..80, the page 80..192, K1..K4 192..240 */
#define TITLE_H 32u
#define ROW_H 24u
#define HEAD_H 80u
#define FOOT_Y 192u
static void draw_line(uint32_t y, const char *l, uint16_t lc, const char *r, uint16_t rc)
{
    cv_begin(240, ROW_H, C_BLACK);
    cv_text(6, 2, &FONT_M, l, lc);
    cv_text(234 - text_w(&FONT_M, r), 2, &FONT_M, r, rc);
    if (y + ROW_H == HEAD_H) cv_rect(0, (int32_t)ROW_H - 1, 240, 1, C_DARK);
    cv_blit(0, y);
}
static void draw_head1(uint32_t ped)            /* the title */
{
    char l[16], *p = put_piece(l, set.piece);
    if (ped) put(p, "*");
    draw_text_box(0, 0, 240, &FONT_L, l, C_ACC, 1);
}
static void draw_head2(uint32_t run, uint32_t ext, uint32_t fin, uint32_t ed, const char *msg)
{
    char l[24], r[24], *p;
    if (msg) {                                  /* a message takes the line */
        cv_begin(240, ROW_H, C_BLACK);
        cv_text(120 - text_w(&FONT_M, msg) / 2, 2, &FONT_M, msg, C_ACC);
        cv_blit(0, TITLE_H);
        return;
    }
    put(l, fin ? "END" : ext ? "SYNC" : run ? "PLAY" : "STOP");
    p = put(r, "E"); p = put_u(p, set.ens + 1u); p = put(p, " "); p = put(p, cur.name);
    if (ed) put(p, "*");
    cv_begin(240, ROW_H, C_BLACK);
    cv_text(6, 2, &FONT_M, l, run ? C_TXT : C_OFF);
    cv_text(234 - text_w(&FONT_M, r), 2, &FONT_M, r, ed ? C_ACC : C_TXT);
    cv_blit(0, TITLE_H);
}
static void draw_head3(uint32_t sel)
{
    char l[32], r[8], *p = put(l, "V");
    p = put_u(p, sel + 1u); p = put(p, " "); put(p, INC_INSTR_NAME[cur.instr[sel]]);
    if (cur.instr[sel] < INC_NMELODIC) put_oct(r, cur.oct[sel]); else put(r, "KIT");
    draw_line(TITLE_H + ROW_H, l, C_WHITE, r, C_TXT);
}
static void draw_head3_ed(uint32_t id, uint32_t ins, uint32_t fed, int32_t oct)   /* (the editor) */
{
    char l[32], r[8], *p = put_frag(l, id, 1);
    if (fed) p = put(p, "*");
    p = put(p, " "); put(p, INC_INSTR_NAME[ins]);
    put_oct(put(r, "OCT"), oct);
    draw_line(TITLE_H + ROW_H, l, fed ? C_ACC : C_WHITE, r, C_TXT);
}
static void draw_head3_arr(uint32_t n, uint32_t voices)   /* (the arranger) */
{
    char l[24], r[12], *p = put(l, "ARRANGE ");
    put(put_u(p, n), n == 1u ? " FRAG" : " FRAGS");
    put(put_u(r, voices), " V");
    draw_line(TITLE_H + ROW_H, l, C_WHITE, r, C_TXT);
}
static void draw_head3_save(uint32_t ld)        /* SAVE and LOAD: the one it is, lit */
{
    cv_begin(240, ROW_H, C_BLACK);
    cv_rect(ld ? 120 : 0, 0, 120, (int32_t)ROW_H - 1, C_ACC);
    cv_text(60 - text_w(&FONT_M, "SAVE") / 2, 2, &FONT_M, "SAVE", ld ? C_OFF : C_BLACK);
    cv_text(180 - text_w(&FONT_M, "LOAD") / 2, 2, &FONT_M, "LOAD", ld ? C_BLACK : C_OFF);
    cv_blit(0, TITLE_H + ROW_H);
}

/* K1..K4: a row of what they do, a row of the values (each 60 px wide, centred) */
static void draw_foot(const char (*lab)[8], const char (*val)[8], uint32_t on)
{
    uint32_t i;
    cv_begin(240, 2u * ROW_H, C_BLACK);
    cv_rect(0, 0, 240, 1, C_DARK);
    for (i = 0; i < 4u; i++) {
        cv_text(30 + (int32_t)i * 60 - text_w(&FONT_M, lab[i]) / 2, 3, &FONT_M, lab[i], C_OFF);
        cv_text(30 + (int32_t)i * 60 - text_w(&FONT_M, val[i]) / 2, 3 + (int32_t)ROW_H, &FONT_M, val[i], on >> i & 1u ? C_TXT : C_DARK);
    }
    cv_blit(0, FOOT_Y);
}
static uint32_t str_hash(uint32_t h, const char *s) { while (*s) h = (h ^ (uint8_t)*s++) * 16777619u; return h * 31u + 7u; }

#define GRID_Y (HEAD_H + 4u)
#define CELL_W 30u
#define CELL_H 44u
static void draw_cell(uint32_t p, uint32_t id, uint32_t idx, uint32_t n, uint32_t state, uint32_t hold, uint32_t sil,
                      uint32_t pend, uint32_t selp)
{   /* 8 across, 2 rows: V1..V8, V9..V16 */
    char s[6];
    uint16_t c = state == INC_DONE ? C_DARK : sil ? C_OFF : state == INC_WAIT ? C_OFF : C_WHITE;
    cv_begin(CELL_W, CELL_H, C_BLACK);
    cv_frame(0, 0, (int32_t)CELL_W, (int32_t)CELL_H, selp ? C_WHITE : pend ? C_ACC : hold ? C_HOLD : C_DARK);
    if (hold) cv_frame(1, 1, (int32_t)CELL_W - 2, (int32_t)CELL_H - 2, C_HOLD);   /* (HOLD: a double frame) */
    put_u(s, p + 1u);
    cv_text(3, 2, &FONT_S, s, sil ? C_MUTE : selp ? C_WHITE : C_OFF);
    if (state == INC_WAIT) put(s, "-");
    else if (state == INC_DONE) put(s, "");
    else put_u(s, id - INC_ID_USER + 1u);
    cv_text((int32_t)CELL_W / 2 - text_w(&FONT_S, s) / 2, 19, &FONT_S, s, c);
    if (state != INC_DONE && n) cv_rect(3, (int32_t)CELL_H - 4, (int32_t)((idx + 1u) * (CELL_W - 6u) / n), 2, sil ? C_OFF : C_ACC);
    cv_blit((p % 8u) * CELL_W, GRID_Y + (p / 8u) * CELL_H);
}
static void draw_dot(uint32_t p, uint32_t on)   /* a note sounds: the cell's corner */
{
    lcd_fill((p % 8u) * CELL_W + CELL_W - 8u, GRID_Y + (p / 8u) * CELL_H + 4u, 4, 4, on ? C_ACC : C_BLACK);
}

static void draw_mix_title(uint32_t page)
{
    char s[24], *p = put(s, "MIXER  ");
    uint32_t i;
    p = put_u(p, page * 4u + 1u); p = put(p, "-"); put_u(p, page * 4u + 4u);
    cv_begin(240, ROW_H, C_BLACK);
    cv_text(6, 2, &FONT_M, s, C_WHITE);
    for (i = 0; i < 4u; i++) cv_rect(170 + (int32_t)i * 16, 7, 10, 10, i == page ? C_ACC : C_DARK);
    cv_rect(0, (int32_t)ROW_H - 1, 240, 1, C_DARK);
    cv_blit(0, TITLE_H + ROW_H);
}
#define STRIP_H (FOOT_Y - HEAD_H - 2u)          /* (110) */
static void draw_strip(uint32_t i, uint32_t p, uint32_t selp)   /* one channel strip: the voice, its sound, the level, M and S */
{
    char s[8];
    uint32_t lvl = cur.level[p], sil = silent_mask() >> p & 1u, h;
    const char *nm = INC_INSTR_SHORT[cur.instr[p]];
    cv_begin(60, STRIP_H, C_BLACK);
    put_u(put(s, "V"), p + 1u);
    cv_text(30 - text_w(&FONT_M, s) / 2, 0, &FONT_M, s, selp ? C_WHITE : C_OFF);
    cv_text(30 - text_w(&FONT_S, nm) / 2, 20, &FONT_S, nm, C_TXT);
    cv_rect(22, 40, 16, 52, C_DARK);
    h = lvl * 52u / 127u;
    cv_rect(22, 40 + 52 - (int32_t)h, 16, (int32_t)h, sil ? C_OFF : C_ACC);
    cv_text(10, 92, &FONT_S, "M", cur.mute >> p & 1u ? C_MUTE : C_DARK);
    cv_text(42, 92, &FONT_S, "S", cur.solo >> p & 1u ? C_SOLO : C_DARK);
    if (selp) cv_frame(0, 0, 60, (int32_t)STRIP_H, C_DARK);
    cv_blit(i * 60u, HEAD_H + 1u);
}

/* the FRAGMENT editor: a piano roll, pitch up (the keys' range and more), time across (the fragment fills the
 * width); the cursor a column, the playhead a strip under it */
#define ROLL_X 26u                              /* (the pitch names to the left) */
#define ROLL_W 210u
#define ROLL_Y (HEAD_H + 2u)
#define ROLL_ROWS 36u
#define ROLL_RH 3u
#define ROLL_H (ROLL_ROWS * ROLL_RH)            /* 108, in 4 strips of 27 px */
#define ROLL_SH (ROLL_H / 4u)
#define PH_Y (ROLL_Y + ROLL_H + 3u)             /* the playhead's strip (4 px, above the knobs' rows) */
static void draw_roll(const inc_ufrag_t *u, uint32_t lo, uint32_t cpos, uint32_t clen)
{
    uint32_t i, len = u->len ? u->len : INC_EIGHTH, b;
    for (b = 0; b < 4u; b++) {
        int32_t y0 = (int32_t)(b * ROLL_SH);
        cv_begin(240, ROLL_SH, C_BLACK);
        for (i = 0; i < ROLL_ROWS; i++) {       /* the rows: the Cs brighter, the black keys darker */
            uint32_t n = lo + ROLL_ROWS - 1u - i, pc = n % 12u;
            int32_t y = (int32_t)(i * ROLL_RH) - y0;
            uint16_t c = pc == 0u ? RGB(52, 52, 52) : (pc == 1u || pc == 3u || pc == 6u || pc == 8u || pc == 10u) ? RGB(10, 10, 10) : RGB(22, 22, 22);
            cv_rect((int32_t)ROLL_X, y, (int32_t)ROLL_W, (int32_t)ROLL_RH - 1, c);
        }
        if (clen) {                             /* the cursor: where a key writes, as long as it writes */
            uint32_t ce = cpos + clen > len ? len : cpos + clen;
            int32_t x = (int32_t)(ROLL_X + cpos * ROLL_W / len), w = (int32_t)((ce - cpos) * ROLL_W / len);
            cv_rect(x, 0, w < 1 ? 1 : w, (int32_t)ROLL_SH, RGB(24, 30, 60));
        }
        for (i = 24u; i < len; i += 24u)        /* the beats */
            cv_rect((int32_t)(ROLL_X + i * ROLL_W / len), 0, 1, (int32_t)ROLL_SH, i % 96u ? C_DARK : C_OFF);
        for (i = 0; i < u->n; i++) {
            const inc_ev_t *e = &u->ev[i];
            int32_t x = (int32_t)(ROLL_X + e->start * ROLL_W / len), w = (int32_t)(e->dur * ROLL_W / len);
            uint32_t nt = e->note < lo ? lo : e->note > lo + ROLL_ROWS - 1u ? lo + ROLL_ROWS - 1u : e->note;   /* (out of view: on the edge) */
            int32_t y = (int32_t)((lo + ROLL_ROWS - 1u - nt) * ROLL_RH) - y0;
            uint32_t v = e->vel > 127u ? 127u : e->vel, at = clen && e->start <= cpos && e->start + e->dur > cpos;
            if (w > 2) w -= 1;                  /* (a gap between repeated notes) */
            if (w < 2) w = 2;
            cv_rect(x, y - 1, w, (int32_t)ROLL_RH + 1, at ? C_WHITE : RGB(128u + v, 64u + v, 16u + v / 4u));
        }
        if (clen) cv_rect((int32_t)(ROLL_X + cpos * ROLL_W / len), 0, 1, (int32_t)ROLL_SH, C_WHITE);
        cv_blit(0, ROLL_Y + b * ROLL_SH);
    }
    lcd_fill(0, ROLL_Y, ROLL_X, ROLL_H, C_BLACK);   /* the Cs' names, beside their rows */
    for (i = 0; i < ROLL_ROWS; i++) {
        uint32_t n = lo + ROLL_ROWS - 1u - i, y = ROLL_Y + i * ROLL_RH;
        if (n % 12u == 0u) {
            char s[4];
            s[0] = 'C'; s[1] = (char)('0' + n / 12u - 1u); s[2] = 0;
            draw_text_box(0, y < ROLL_Y + 6u ? ROLL_Y : y + 16u > ROLL_Y + ROLL_H ? ROLL_Y + ROLL_H - 16u : y - 6u, ROLL_X - 2u, &FONT_S, s, C_OFF, 0);
        }
    }
}
static void draw_playhead(uint32_t from, uint32_t to)   /* the strip, from x to x (0..ROLL_W) */
{
    if (to > from) lcd_fill(ROLL_X + from, PH_Y, to - from, 4, C_ACC);
    else if (to < from) { lcd_fill(ROLL_X, PH_Y, ROLL_W, 4, C_DARK); if (to) lcd_fill(ROLL_X, PH_Y, to, 4, C_ACC); }
}
static const char *len_name(uint32_t t)         /* a length in ticks, as a note value */
{
    switch (t) {
    case 6: return "1/16"; case 12: return "1/8"; case 18: return "3/16"; case 24: return "1/4"; case 36: return "3/8";
    case 48: return "1/2"; case 72: return "3/4"; case 96: return "1/1"; default: return 0;
    }
}
static void ed_pos_name(char *p, uint32_t pos)   /* a position: bar.beat */
{
    p = put_u(p, pos / 24u + 1u); p = put(p, "."); put_u(p, pos % 24u / 6u + 1u);
}
static void ed_len_name(char *p, uint32_t len)   /* 1/4, or 5/16 */
{
    const char *ln = len_name(len);
    if (ln) put(p, ln); else put(put_u(p, len / 6u), "/16");
}

/* the arranger: the piece's list, 4 across, 4 rows in view; the last place: + (a fragment added there) */
#define ARR_COLS 4u
#define ARR_ROWS 4u
#define ARR_W 60u
#define ARR_H 26u
#define ARR_Y (HEAD_H + 4u)
static void draw_arr_cell(uint32_t slot, uint32_t idx, uint32_t id, uint32_t kind, uint32_t curs, uint32_t occ)
{   /* kind: 0 a fragment, 1 the + place, 2 nothing */
    char s[6];
    cv_begin(ARR_W, ARR_H, C_BLACK);
    if (kind == 0u) {
        put_frag(s, id, 0);
        cv_rect(1, 1, (int32_t)ARR_W - 2, (int32_t)ARR_H - 2, occ ? RGB(60, 46, 10) : RGB(16, 16, 16));
        cv_text((int32_t)ARR_W / 2 - text_w(&FONT_M, s) / 2, 3, &FONT_M, s, C_TXT);
    } else if (kind == 1u) cv_text((int32_t)ARR_W / 2 - 5, 3, &FONT_M, "+", C_OFF);
    if (curs) cv_frame(0, 0, (int32_t)ARR_W, (int32_t)ARR_H, C_WHITE);
    (void)idx;
    cv_blit((slot % ARR_COLS) * ARR_W, ARR_Y + (slot / ARR_COLS) * ARR_H);
}

/* K4 on SETTINGS, in this order: all wait on the last, every voice plays out, each again from the first */
static const uint8_t END_ORDER[3] = {INC_END_ALL, INC_END_EACH, INC_END_LOOP};
static const char *const END_NAME[3] = {"EVERY VOICE OUT", "AFTER THE LAST", "LOOP FROM THE TOP"};   /* (by inc_end) */
static const char *const END_SHORT[3] = {"EACH", "LAST", "LOOP"};
static void draw_head3_set(void) { draw_line(TITLE_H + ROW_H, "SETTINGS", C_WHITE, "", C_TXT); }
static void draw_settings(void)
{
    char s[40], *p;
    uint32_t e = set.ending <= INC_END_LOOP ? set.ending : 0u;
    lcd_fill(0, HEAD_H, 240, FOOT_Y - HEAD_H, C_BLACK);
    draw_text_box(0, HEAD_H + 2u, 240, &FONT_S, "THE PIECE ENDS", C_OFF, 1);
    draw_text_box(0, HEAD_H + 18u, 240, &FONT_M, END_NAME[e], C_TXT, 1);
    p = put(s, "DSP "); p = put_u(p, isr_us_max); put(p, " US OF 5800");
    draw_text_box(0, HEAD_H + 46u, 240, &FONT_M, s, C_OFF, 1);
    draw_text_box(0, HEAD_H + 68u, 240, &FONT_M, APP_NAME, C_ACC, 1);
    draw_text_box(0, HEAD_H + 92u, 240, &FONT_S, "PIECES: WEB/MINIMALISM.HTML", C_OFF, 1);
}

/* SAVE / LOAD. The head's third line says which (SAVE or LOAD, lit), the page lists the three things (an ENSEMBLE, a
 * PIECE, a FRAGMENT), the chosen one on a bar with the slot it goes to (or comes from); under it, what is there now, what
 * would happen and what to press. SELECT: the thing (past FRAGMENT: the other side); ALGORITHM: the slot; SAVE: do it */
enum { SV_ENS, SV_PIECE, SV_FRAG, LD_ENS, LD_PIECE, LD_FRAG, SV_N };
static void draw_save(uint32_t what, const uint32_t *to_of, uint32_t ed_src, uint32_t fed, uint32_t ped, uint32_t ened)
{
    static const char *const WHAT[3] = {"ENSEMBLE", "PIECE", "FRAGMENT"};
    char a[24], b[24], *p;
    const char *st;
    uint32_t i, ld = what >= LD_ENS, kind = what % 3u, to = to_of[what];
    lcd_fill(0, HEAD_H, 240, 240u - HEAD_H, C_BLACK);
    for (i = 0; i < 3u; i++) {                  /* the three: each with its slot */
        uint32_t k = to_of[(ld ? LD_ENS : SV_ENS) + i], on = i == kind;
        int32_t y = (int32_t)(HEAD_H + 4u + i * 22u);
        cv_begin(240, 22, on ? C_ACC : C_BLACK);
        cv_text(6, 1, &FONT_M, WHAT[i], on ? C_BLACK : C_OFF);
        if (i == 0u) { p = put_u(put(b, "E"), k + 1u); p = put(p, " "); put(p, set.e[k].name); }
        else if (i == 1u) put_piece(b, k);
        else put_frag(b, INC_ID_USER + k, 1);
        cv_text(234 - text_w(&FONT_M, b), 1, &FONT_M, b, on ? C_BLACK : C_OFF);
        cv_blit(0, (uint32_t)y);
    }
    if (what == SV_ENS) {
        p = put_u(put(a, "E"), set.ens + 1u); p = put(p, " "); p = put(p, cur.name); if (ened) put(p, "*");
        st = to == set.ens ? "INTO ITSELF" : "REPLACES IT";   /* (an ensemble slot is never empty) */
    } else if (what == SV_PIECE) {
        p = put_piece(a, set.piece); if (ped) put(p, "*");
        st = !pcs.pc[to - 1u].n ? "AN EMPTY SLOT" : to == set.piece ? "INTO ITSELF" : "REPLACES IT";   /* (to: 1..8) */
    } else if (what == SV_FRAG) {
        p = put_frag(a, ed_src, 1); if (fed) put(p, "*");
        st = !inc_ulen(to) ? "AN EMPTY SLOT" : INC_ID_USER + to == ed_src ? "INTO ITSELF" : "REPLACES IT";
    } else if (what == LD_ENS) {
        p = put_u(put(a, "E"), set.ens + 1u); p = put(p, " "); p = put(p, cur.name); if (ened) put(p, "*");
        st = ened ? "ITS EDITS ARE LET GO" : "";
    } else if (what == LD_PIECE) {
        p = put_piece(a, set.piece); if (ped) put(p, "*");
        st = ped ? "ITS EDITS ARE LET GO" : !pcs.pc[to - 1u].n ? "AN EMPTY PIECE" : "FROM THE TOP";
    } else {
        p = put_frag(a, ed_src, 1); if (fed) put(p, "*");
        st = fed ? "ITS EDITS ARE LET GO" : "INTO THE EDITOR";
    }
    put(put(b, ld ? "NOW  " : "SAVING  "), a);
    draw_text_box(0, HEAD_H + 4u + 3u * 22u + 6u, 240, &FONT_M, b, C_TXT, 1);
    draw_text_box(0, HEAD_H + 4u + 3u * 22u + 6u + 22u, 240, &FONT_S, "SELECT: WHAT  ALGO: SLOT", C_OFF, 1);
    draw_text_box(0, FOOT_Y + 3u, 240, &FONT_M, st, C_ACC, 1);
    draw_text_box(0, FOOT_Y + 3u + ROW_H, 240, &FONT_M, ld ? "PRESS SAVE TO LOAD" : "PRESS SAVE TO SAVE", C_WHITE, 1);
}

/* HELP (HOME held 5 s): a page for each page, SELECT steps through them */
#define NHELP 6u
#define HELP_LINES 12u
static const char *const HELP_TITLE[NHELP] = {"THE PLAYERS (HOME)", "THE MIXER (GLO)", "ARRANGE (SEL TAP)", "FRAGMENTS (SEQ TAP)", "SAVE / LOAD (SAVE)", "SETTINGS (EDIT)"};
static const char *const HELP_TEXT[NHELP][HELP_LINES] = {
    {"WHITE KEY TAP  MOVE ON", "WHITE KEY 2 S  HOLD ON/OFF", "PLAY START/STOP  REC THE TOP", "SELECT     THE VOICE", "ALGORITHM  ITS INSTRUMENT", "OCT- OCT+  ITS OCTAVE", "PRESETS    ENSEMBLE 1-8", "K1 K2  FEWEST/MOST REPEATS", "K3 THE SPREAD   K4 TEMPO", "SEL+KEY MUTE  SEQ+KEY SOLO", "GLO MIXER    SEL ARRANGE", "SEQ EDITOR   EDIT SETTINGS"},
    {"GLO AGAIN  THE NEXT 4", "K1-K4      THEIR LEVELS", "WHITE KEY  MUTE ITS VOICE", "SEQ+KEY    SOLO", "SELECT     THE VOICE", "", "A LEVEL SENDS CC 7 ON ITS", "CHANNEL. A MUTED VOICE PLAYS", "ON, UNHEARD AND NO MIDI.", "", "HOME       BACK"},
    {"K1 THE PIECE 1-8", "K2 ITS VOICES 1-16", "K4 TEMPO", "SELECT     A PLACE (+: ADD)", "ALGORITHM  ITS FRAGMENT", "OCT-       TAKE IT OUT", "OCT+       COPY IT AFTER", "SEQ        EDIT IT", "           (ON +: A NEW ONE)", "SAVE SAVE  KEEP THE PIECE", "IN C, MIDI FILES: FROM THE", "WEB APP MINIMALISM.HTML"},
    {"SELECT     U1-U128", "ANY KEY    NOTE AT CURSOR", "K1 CURSOR  K2 LENGTH", "K3 VELOCITY", "K4 THE FRAGMENT LENGTH", "FX DELETE NOTE  ARP A REST", "OCT- OCT+  THE KEY OCTAVE", "ALGORITHM  THE SOUND HEARD", "PLAY       LOOP IT ALONE", "SAVE SAVE  KEEP IT", "SAVED TO ANOTHER SLOT:", "A COPY"},
    {"SELECT     WHAT: ENSEMBLE,", "           PIECE, FRAGMENT;", "           PAST LAST: LOAD", "ALGORITHM  THE SLOT", "SAVE AGAIN DO IT", "OTHERS     CANCEL", "", "SAVED TO ANOTHER SLOT: COPY", "A LOAD LETS EDITS GO", "* MARKS UNSAVED EDITS", "FLASH IS WRITTEN AT STOP"},
    {"K1         PULSE ON/OFF", "K2         AUTO: PLAYERS", "           MOVE ON ALONE", "K3         SYNC AUTO/INT", "K4 END     AFTER THE LAST/", "           EVERY VOICE/LOOP", "MIDI OUT   VOICE N ON CH N", "           KITS: GM DRUMS", "MIDI IN    A CLOCK LEADS,", "           START: THE TOP", "MASTER     VOLUME", "HOLD HOME 5 S  THIS HELP"},
};
/* the last HELP page: CREDITS, Foundation's standard Credits page (framework/render.h) drawn with Dinghy's screen */
#define NHELP_PAGES (NHELP + 1u)
static const uint16_t RENDER_TEXT_C[] = {C_ACC, C_ACC, C_OFF, C_TXT, C_TXT, C_OFF, C_OFF, C_OFF};   /* FmRenderStyle */
static void ui_render_begin(void *c) { (void)c; lcd_fill(0, 0, 240, 240, C_BLACK); }
static void ui_render_text(void *c, int32_t x, int32_t y, const char *s, FmRenderStyle st)
{
    int32_t w = text_w(&FONT_S, s);
    (void)c;
    if (!*s || x < 0 || y < 0 || y > 240 - (int32_t)FONT_S.h) return;
    if (x + w > 230) x = 230 - w < 0 ? 0 : 230 - w;   /* (Foundation's layout is for a narrower font: a long line, the
                                                         * SMK-37's identity, moves left, inside the Credits frame) */
    if (w > 240 - x) w = 240 - x;
    draw_text_box((uint32_t)x, (uint32_t)y, (uint32_t)w, &FONT_S, s, st <= FM_RENDER_DIM ? RENDER_TEXT_C[st] : C_OFF, 0);
}
static void ui_render_rect(void *c, int32_t x, int32_t y, int32_t w, int32_t h, FmRenderStyle st)
{
    (void)c;
    if (x < 0 || y < 0 || w <= 0 || h <= 0 || x + w > 240 || y + h > 240) return;
    lcd_fill((uint32_t)x, (uint32_t)y, (uint32_t)w, (uint32_t)h, st == FM_RENDER_DIM ? C_BLACK : st == FM_RENDER_BAR_VALUE ? C_ACC : C_DARK);
}
static void ui_render_end(void *c) { (void)c; lcd_sync(); }
static const FmStandardRenderOps UI_RENDER = {ui_render_begin, ui_render_text, ui_render_rect, ui_render_end, 0};
#ifdef FELUCCA_ID
#define UI_PACKAGE_ID FELUCCA_ID                /* the package's identity (tools/build.py) */
#else
#define UI_PACKAGE_ID "HOST"                    /* (tests/host.c: no package) */
#endif
static const FmCreditsDescriptor UI_CREDITS = {
    APP_NAME, APP_VER, UI_PACKAGE_ID, "ZVENSON (DINGHY)", "FOUNDATION ON DINGHY", "GPL-3.0", "A BUTTON BACK", BTN_HOME
};
static void draw_credits(void)
{
    static const FmCreditsRenderModel model = {&UI_CREDITS, "THE MINIMALISM AUTHORS", 0};
    fm_standard_render_credits(&UI_RENDER, &model);
}
static void draw_help(uint32_t t)               /* the whole screen */
{
    char s[40], *p = put(s, "HELP ");
    uint32_t i;
    if (t >= NHELP) { draw_credits(); return; }
    p = put_u(p, t + 1u); p = put(p, "/"); p = put_u(p, NHELP_PAGES); p = put(p, "  "); put(p, HELP_TITLE[t]);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    draw_text_box(0, 4, 240, &FONT_S, s, C_ACC, 1);
    lcd_fill(0, 22, 240, 1, C_DARK);
    for (i = 0; i < HELP_LINES; i++)
        if (HELP_TEXT[t][i]) draw_text_box(4, 28u + i * 16u, 236, &FONT_S, HELP_TEXT[t][i], C_TXT, 0);
    draw_text_box(0, 224, 240, &FONT_S, "SELECT MORE  A BUTTON BACK", C_OFF, 1);
}

/* ---- the main loop */
static void app_idle(void) { oq_drain(); }      /* (a long redraw does not hold the notes back) */

enum { PG_HOME, PG_MIX, PG_SET, PG_ED, PG_ARR, PG_SAVE, PG_HELP };   /* what a page is about */
#define HELP_MS 5000u                           /* HOME held this long: HELP */
#define LONG_MS 2000u                           /* a press this long is HOLD */
#define MSG_MS 1500u

static int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* ---- the pages, by Foundation's page router (framework/page.h). HOME is no page (FM_PAGE_NONE): HOME leaves any.
 * The short pages: GLO the MIXER (a family of 4: GLO again the next, after the last the first), EDIT the SETTINGS,
 * SEQ (a tap) the editor, SEL (a tap) the arranger; the button that opened one closes it (the MIXER: HOME). SAVE and
 * HELP are modal: MINIMALISM opens them (SAVE, HOME held), as Foundation's Credits. A page's performance buttons are the
 * ones that do something there besides the page buttons; they glow. */
#define B(x) (1u << (x))
#define NO_BTN 0xFFu
enum { PID_MIX1 = 1, PID_MIX2, PID_MIX3, PID_MIX4, PID_SET, PID_ED, PID_ARR, PID_SAVE, PID_HELP, NPID };
enum { FAM_MIX = 1, FAM_SET, FAM_ED, FAM_ARR, FAM_SAVE, FAM_HELP };
#define PG_BUTTONS (B(BTN_HOME) | B(BTN_GLO) | B(BTN_EDIT) | B(BTN_SEQ) | B(BTN_SEL) | B(BTN_SAVE))   /* (every page) */
#define PERF_PLAY (B(BTN_PLAY) | B(BTN_REC) | B(BTN_ARP) | B(BTN_OCT_DOWN) | B(BTN_OCT_UP))
#define PERF_ED (B(BTN_PLAY) | B(BTN_OCT_DOWN) | B(BTN_OCT_UP) | B(BTN_FX) | B(BTN_ARP))
static const FmPageDescriptor PAGES[] = {
    {PID_MIX1, FAM_MIX, BTN_GLO, NO_BTN, FM_PAGE_SHORT, PERF_PLAY},
    {PID_MIX2, FAM_MIX, BTN_GLO, NO_BTN, FM_PAGE_SHORT, PERF_PLAY},
    {PID_MIX3, FAM_MIX, BTN_GLO, NO_BTN, FM_PAGE_SHORT, PERF_PLAY},
    {PID_MIX4, FAM_MIX, BTN_GLO, NO_BTN, FM_PAGE_SHORT, PERF_PLAY},
    {PID_SET, FAM_SET, BTN_EDIT, BTN_EDIT, FM_PAGE_SHORT, PERF_PLAY},
    {PID_ED, FAM_ED, BTN_SEQ, BTN_SEQ, FM_PAGE_SHORT, PERF_ED},
    {PID_ARR, FAM_ARR, BTN_SEL, BTN_SEL, FM_PAGE_SHORT, PERF_PLAY},   /* (OCT- / OCT+ only on a place: ui_perf) */
    {PID_SAVE, FAM_SAVE, BTN_SAVE, NO_BTN, FM_PAGE_MODAL, 0},
    {PID_HELP, FAM_HELP, NO_BTN, NO_BTN, FM_PAGE_MODAL, 0},
};
#define NPAGES (sizeof PAGES / sizeof PAGES[0])
static const uint8_t PAGE_KIND[NPID] = {PG_HOME, PG_MIX, PG_MIX, PG_MIX, PG_MIX, PG_SET, PG_ED, PG_ARR, PG_SAVE, PG_HELP};
static FmPageController ui_pc;
static uint32_t ui_page(void) { return ui_pc.active_id < NPID ? PAGE_KIND[ui_pc.active_id] : PG_HOME; }
static uint32_t ui_mix_page(void) { return ui_page() == PG_MIX ? ui_pc.active_id - PID_MIX1 : 0u; }
static void ui_go(uint8_t id) { ui_pc.active_id = id; }   /* (a modal page, or another page of the MIXER's family) */
static uint32_t ui_perf(void)                   /* what does something on this page besides the page buttons */
{
    return ui_page() == PG_HOME ? PERF_PLAY : fm_page_controller_performance_buttons(&ui_pc, PAGES, NPAGES);
}

/* ---- the knobs' ranges and defaults, as Foundation's control descriptors (framework/control.h); the ranges that move
 * with the fragment or the piece (the cursor, a place, a note's room) stay with their code */
enum { CT_REP_MIN, CT_REP_MAX, CT_SPREAD, CT_TEMPO, CT_LEVEL, CT_VOICE, CT_OCT, CT_ENS, CT_PIECE, CT_VOICES, CT_SLOT,
       CT_ED_OCT, CT_ED_LEN, CT_ED_VEL, CT_FRAG_LEN, NCT };
#define CT_ED (FM_CONTROL_EDITABLE)
static const FmControlDescriptor CTL[NCT] = {
    {CT_REP_MIN, "FEWEST REPEATS", "", 1, (int32_t)REP_MAX, 8, CT_ED},
    {CT_REP_MAX, "MOST REPEATS", "", 1, (int32_t)REP_MAX, 20, CT_ED},
    {CT_SPREAD, "SPREAD", "FRAGMENTS", 1, (int32_t)INC_PMAX - 1, 3, CT_ED},
    {CT_TEMPO, "TEMPO", "BPM", 40, 240, 120, CT_ED},
    {CT_LEVEL, "LEVEL", "", 0, 127, 100, CT_ED},
    {CT_VOICE, "VOICE", "", 0, 15, 0, CT_ED},
    {CT_OCT, "OCTAVE", "", -3, 3, 0, CT_ED | FM_CONTROL_SIGNED},
    {CT_ENS, "ENSEMBLE", "", 0, (int32_t)NENS - 1, 0, CT_ED},
    {CT_PIECE, "PIECE", "", 1, (int32_t)NPIECE, 1, CT_ED},
    {CT_VOICES, "VOICES", "", 1, 16, 16, CT_ED},
    {CT_SLOT, "SLOT", "", 0, (int32_t)INC_NUSER - 1, 0, CT_ED},
    {CT_ED_OCT, "KEY OCTAVE", "", -2, 2, 0, CT_ED | FM_CONTROL_SIGNED},
    {CT_ED_LEN, "LENGTH", "TICKS", 6, (int32_t)INC_ULEN, (int32_t)INC_EIGHTH, CT_ED},
    {CT_ED_VEL, "VELOCITY", "", 1, 127, 100, CT_ED},
    {CT_FRAG_LEN, "FRAGMENT LENGTH", "TICKS", (int32_t)INC_EIGHTH, (int32_t)INC_ULEN, (int32_t)INC_EIGHTH, CT_ED},
};
static int32_t ctl(uint32_t id, int32_t v) { return fm_control_clamp(fm_control_find(CTL, NCT, (uint16_t)id), v); }

/* what the main loop and the web app's link share: unsaved settings, pieces, fragments, the last change, the editor's
 * fragment, and a count of the link's changes (the screen draws again) */
static uint32_t dirty, pdirty, fdirty, t_change, ed_src = INC_ID_USER, ml_changes;

/* ---- the web app's link (ml_link.h): what it puts goes where an edit saved on the FM-1 would */
static void ml_check(inc_ufrag_t *u) { frag_check(u); }
static int ml_apply_frag(uint32_t slot, const inc_ufrag_t *u)   /* 0, or -1: no room in the pool */
{
    static inc_ufrag_t t;
    uint32_t id = INC_ID_USER + slot, clean;
    frag_get(ed_src, &t);
    clean = ed_src == id && !memcmp(&t, &inc_edit, sizeof t);   /* (the editor shows it, unedited: it follows) */
    if (inc_uset(slot, u)) return -1;
    if (clean) frag_get(id, &inc_edit);
    fdirty = 1;
    t_change = fm1_ms;
    ml_changes++;
    return 0;
}
static void ml_apply_piece(uint32_t k, const inc_piece_t *q, const char *name, uint32_t flags)
{
    pcs.pc[k] = *q;
    name_set(pcs.pname[k], name);
    if (flags & 1u) set.piece = (uint8_t)(k + 1u);
    if (set.piece == k + 1u) {                  /* the piece playing: the new list at once (flag 1: from the top) */
        inc_piece = pcs.pc[k];
        piece_changed();
        if (flags & 1u) inc_reset_req++;
    }
    dirty = pdirty = 1;
    t_change = fm1_ms;
    ml_changes++;
}
static void ml_get_piece(uint32_t k, inc_piece_t *q, char *name)
{
    *q = pcs.pc[k];
    memcpy(name, pcs.pname[k], 12);
}
static void ml_apply_save(void) { t_change = fm1_ms - 2001u; }   /* (the save waits for a stop, as ever) */
static void ml_state(uint32_t *unsaved, uint32_t *playing, uint32_t *piece)
{
    *unsaved = dirty || pdirty || fdirty;
    *playing = clk_run;
    *piece = set.piece;
}
#include "ml_link.h"
static uint8_t wrap_instr(uint32_t i, int32_t e) { return (uint8_t)(((int32_t)i + e % (int32_t)INC_NINSTR + (int32_t)INC_NINSTR) % (int32_t)INC_NINSTR); }

static void app_main(void)
{
    uint32_t prev = 0, page = PG_HOME, mix_page = 0, redraw = 1, was_run = 0, w, sel = 0;
    uint32_t dot_drawn = 0, t_down[16] = {0}, armed = 0, flash_t[16] = {0}, cnt_seen[16] = {0};
    uint32_t cc_dirty = 0, cc_t = 0, msg_t = 0, msg_n = 0;
    uint32_t ed_pos = 0, ed_len = (uint32_t)CTL[CT_ED_LEN].initial, ed_vel = (uint32_t)CTL[CT_ED_VEL].initial, ph_drawn = 0;
    uint32_t seq_used = 0, sel_used = 0, arr_cur = 0, pv_n = 0;
    uint32_t ml_seen = 0, sv_what = SV_ENS, sv_to[SV_N] = {0, 1, 0, 0, 1, 0}, ed_ret = PG_HOME, white_mask = 0;
    uint32_t home_t = 0, home_armed = 0, help_t = 0;
    uint8_t sv_ret = FM_PAGE_NONE, help_ret = FM_PAGE_NONE;   /* (the pages SAVE and HELP go back to) */
    int32_t ed_oct = 0;
    const char *msg = 0;
    static char msg_buf[24];
    static inc_ufrag_t tmp_f;
    static inc_piece_t tmp_p;
    /* the screen draws only what changed: a Foundation display state (framework/display.h) for each part of it */
    static FmDisplayState h1_ds, h2_ds, h3_ds, set_ds, mix_ds, ed_ds, ft_ds, sv_ds, help_ds, cell_ds[16], strip_ds[4],
                          arr_ds[ARR_COLS * ARR_ROWS];
    static char ft_lab[4][8], ft_val[4][8];
    static const uint8_t KN[4] = {ENC_KNOB1, ENC_KNOB2, ENC_KNOB3, ENC_KNOB4};
    static const uint8_t PG_ORDER[5] = {BTN_SEQ, BTN_SEL, BTN_GLO, BTN_EDIT, BTN_HOME};   /* (as they are taken) */
    static const uint8_t LED_BTNS[12] = {BTN_HOME, BTN_GLO, BTN_EDIT, BTN_SEQ, BTN_SEL, BTN_SAVE, BTN_PLAY, BTN_REC,
                                         BTN_OCT_DOWN, BTN_OCT_UP, BTN_FX, BTN_ARP};   /* (ENV, LFO: never lit) */
    fm_page_controller_init(&ui_pc);
    w = store_load();                           /* (a new FM-1: the DEMO; an older store carried over: to flash, once) */
    dirty = w & 1u; pdirty = w >> 1 & 1u; fdirty = w >> 2 & 1u;
    clk_tempo = set.tempo;
    clock_set_sync(set.sync_int);
    iv_init();
    piece_get(set.piece, &inc_piece);
    piece_changed();
    frag_get(ed_src, &inc_edit);
    aud_instr = cur.instr[0];
    apply_mix();
    inc_reset(0x1C0FFEEu ^ fm1_ms);
    for (w = 0; w < 16u; w++) white_mask |= 1u << WHITE[w];

    for (;;) {
        uint32_t b, rel, keys, down, held, sil, run, st, ened, ped, fed, chg = 0, open_ed = 0;
        int32_t e;
        uint8_t m0, m1, m2;
        if (mirror_poll()) redraw = 1;
        ml_poll();
        if (ml_changes != ml_seen) {            /* the web app put a fragment or a piece */
            ml_seen = ml_changes;
            if (arr_cur > inc_piece.n) arr_cur = inc_piece.n;
            if (page != PG_HELP && page != PG_SAVE) redraw = 1;
            else if (page == PG_SAVE) fm_display_invalidate(&sv_ds);
        }
        platform_poll();
        clock_poll();
        while (midi_get(&m0, &m1, &m2)) {}      /* (notes in play nothing here: clock and transport came by the hook) */
        oq_drain();

        run = clk_run;
        if (run && !was_run) cc_dirty = 0xFFFFu;   /* the levels go out at each start: a DAW knows the mix */
        if (!run && was_run) {                  /* stopped: every channel quiet (after the note-offs the ISR queued) */
            oq_drain();
            for (w = 0; w < 16u; w++) midi_send(0xB0u | w, 123, 0);
        }
        was_run = run;
        if (inc_finished && run && !inc_audition && !inc_through) clock_stop();   /* the last player left */
        if (inc_through && inc_through_done) { inc_through = 0; clock_stop(); }   /* ARP: the piece played through */

        /* the pages: SEL and SEQ tapped (held with a key they mute / solo), GLO, EDIT, HOME, SAVE */
        b = fm1_input_edges(&rel);
        held = fm1_in.buttons;
        if (page == PG_HELP) {                  /* HELP: SELECT the next / last; a button: back (and nothing else) */
            static const uint8_t ENCS[6] = {ENC_ALGORITHM, ENC_PRESETS, ENC_KNOB1, ENC_KNOB2, ENC_KNOB3, ENC_KNOB4};
            if ((e = fm1_enc_take(ENC_SELECT)) != 0) help_t = (uint32_t)(((int32_t)help_t + e % (int32_t)NHELP_PAGES + (int32_t)NHELP_PAGES) % (int32_t)NHELP_PAGES);
            for (w = 0; w < 6u; w++) fm1_enc_take(ENCS[w]);
            if (b) { ui_go(help_ret); page = ui_page(); mix_page = ui_mix_page(); redraw = 1; lcd_fill(0, 0, 240, 240, C_BLACK); }
            b = rel = 0;
            seq_used = sel_used = 1;            /* (a SEQ / SEL held into it: no tap on its release) */
        }
        if (b & B(BTN_HOME)) { home_t = fm1_ms; home_armed = 1; help_ret = ui_pc.active_id; }
        if (!(held & B(BTN_HOME))) home_armed = 0;
        if (home_armed && fm1_ms - home_t >= HELP_MS) {   /* HOME held: the help for the page it was pressed on */
            static const uint8_t TOPIC[6] = {0, 1, 5, 3, 2, 4};   /* PG_HOME, MIX, SET, ED, ARR, SAVE */
            uint32_t k = help_ret < NPID ? PAGE_KIND[help_ret] : PG_HOME;
            home_armed = 0;
            help_t = k < 6u ? TOPIC[k] : 0u;
            ui_go(PID_HELP);
            page = PG_HELP;
            fm_display_invalidate(&help_ds);
        }
        if (b & B(BTN_SEQ)) seq_used = 0;
        if (b & B(BTN_SEL)) sel_used = 0;
        {   /* the page buttons as MINIMALISM takes them: SEQ and SEL on a tap (not when they were held with a key), GLO,
             * EDIT and HOME on the press; one by one, in that order, through the router */
            uint32_t taps = (rel & B(BTN_SEQ) && !seq_used ? B(BTN_SEQ) : 0u) | (rel & B(BTN_SEL) && !sel_used ? B(BTN_SEL) : 0u) |
                            (b & (B(BTN_GLO) | B(BTN_EDIT) | B(BTN_HOME)));
            for (w = 0; w < 5u && taps; w++) {
                uint32_t btn = PG_ORDER[w];
                if (!(taps & B(btn))) continue;
                redraw = 1;
                if (btn == BTN_HOME) { fm_page_controller_exit(&ui_pc); continue; }   /* HOME: out of any page */
                if (fm_page_controller_exit_if_pressed(&ui_pc, PAGES, NPAGES, B(btn))) {   /* its own button: closed */
                    if (btn == BTN_SEQ && ed_ret == PG_ARR) ui_go(PID_ARR);   /* (the editor: back where it came from) */
                    continue;
                }
                if (btn == BTN_SEQ) open_ed = 1 + (ui_page() == PG_ARR);
                fm_page_controller_select(&ui_pc, PAGES, NPAGES, (uint8_t)btn);   /* (GLO on the MIXER: its next page) */
            }
            page = ui_page();
            mix_page = ui_mix_page();
        }
        if (open_ed) {                          /* the editor opens on: the arranger's place (+: a new one), or the
                                                 * selected voice's fragment; unsaved edits stay */
            frag_get(ed_src, &tmp_f);
            if (!memcmp(&tmp_f, &inc_edit, sizeof tmp_f)) {
                uint32_t id;
                if (open_ed == 2u) id = arr_cur < inc_piece.n ? inc_piece.frag[arr_cur] : frag_first_empty();
                else id = inc_piece.n ? inc_piece.frag[inc_frag[sel] < inc_piece.n ? inc_frag[sel] : inc_piece.n - 1u] : ed_src;
                ed_src = id;
                frag_get(id, &inc_edit);
                ed_pos = 0;
            }
            ed_ret = open_ed == 2u ? PG_ARR : PG_HOME;
            aud_instr = cur.instr[sel];
        }
        if (b & (1u << BTN_SAVE)) {
            if (page == PG_SAVE && sv_what >= LD_ENS) {   /* again: load it (its edits let go) */
                char *p = put(msg_buf, "LOADED ");
                uint32_t k = sv_to[sv_what];
                if (sv_what == LD_ENS) {
                    set.ens = (uint8_t)k; cur = set.e[k]; cc_dirty = 0xFFFFu;
                    put_u(put(p, "E"), k + 1u);
                } else if (sv_what == LD_PIECE) {       /* (from the top) */
                    set.piece = (uint8_t)k;
                    piece_get(k, &inc_piece);
                    piece_changed();
                    inc_reset_req++;
                    arr_cur = 0;
                    put_piece(p, k);
                } else {                        /* into the editor */
                    ed_src = k;
                    frag_get(k, &inc_edit);
                    ed_pos = 0;
                    put_frag(p, k, 1);
                }
                dirty = 1;
                msg = msg_buf; msg_t = fm1_ms; msg_n++;
                t_change = fm1_ms;
                ui_go(sv_ret); page = ui_page(); mix_page = ui_mix_page();
            } else if (page == PG_SAVE) {       /* again: write it (to flash once stopped and quiet) */
                char *p = put(msg_buf, "SAVED ");
                if (sv_what == SV_ENS) {
                    set.e[sv_to[0]] = cur; set.ens = (uint8_t)sv_to[0];
                    p = put_u(put(p, "E"), sv_to[0] + 1u);
                    dirty = 1;
                } else if (sv_what == SV_PIECE) {
                    if (sv_to[1] != set.piece) memcpy(pcs.pname[sv_to[1] - 1u], pcs.pname[set.piece - 1u], 12);   /* (a copy: its name too) */
                    pcs.pc[sv_to[1] - 1u] = inc_piece; set.piece = (uint8_t)sv_to[1];
                    p = put_piece(p, sv_to[1]);
                    dirty = pdirty = 1;
                } else {
                    uint32_t u = sv_to[2];
                    if (inc_edit.len < INC_EIGHTH) inc_edit.len = INC_EIGHTH;
                    if (inc_uset(u, &inc_edit)) p = put(msg_buf, "NO ROOM: NOTES FULL");   /* (INC_POOL in all) */
                    else {
                        ed_src = INC_ID_USER + u;
                        p = put_frag(p, ed_src, 1);
                        fdirty = 1;
                    }
                }
                if (run) put(p, " AT STOP");
                msg = msg_buf; msg_t = fm1_ms; msg_n++;
                t_change = fm1_ms;
                ui_go(sv_ret); page = ui_page(); mix_page = ui_mix_page();
            } else {                            /* what the page is about, to its own slot (a protected one: the
                                                 * first free) */
                sv_ret = ui_pc.active_id;
                sv_what = page == PG_ED ? SV_FRAG : page == PG_ARR ? SV_PIECE : SV_ENS;
                sv_to[0] = set.ens;
                sv_to[1] = set.piece;
                sv_to[2] = (ed_src >= INC_ID_USER && ed_src < INC_ID_EDIT ? ed_src : frag_first_empty()) - INC_ID_USER;
                sv_to[LD_ENS] = set.ens; sv_to[LD_PIECE] = set.piece; sv_to[LD_FRAG] = ed_src;
                ui_go(PID_SAVE);
                page = PG_SAVE;
                fm_display_invalidate(&sv_ds);
            }
            redraw = 1;
        }
        if (page == PG_ED) {                    /* PLAY: the fragment alone (the ensemble stops); again: stop */
            if (b & (1u << BTN_PLAY)) {
                if (inc_audition) { inc_audition = 0; clock_stop(); }
                else { inc_audition = INC_ID_EDIT + 1u; if (!run) clock_start(); }
            }
        } else if (page != PG_SAVE) {
            if (b & (1u << BTN_PLAY)) {
                if (inc_through) { inc_through = 0; clock_stop(); }   /* (ARP playing: it stops) */
                else if (inc_finished) { inc_reset_req++; clock_start(); }
                else clock_toggle();
            }
            if (b & (1u << BTN_REC)) { inc_through = 0; inc_reset_req++; if (!run) clock_start(); }
            if (b & (1u << BTN_ARP)) {          /* ARP: the piece through once, each fragment once (as the MIDI
                                                 * file it was cut from), in the selected voice's sound; again: stop */
                if (inc_through) { inc_through = 0; clock_stop(); }
                else if (inc_piece.n) {
                    aud_instr = cur.instr[sel]; thru_v = (uint8_t)sel;
                    inc_through_done = 0;
                    inc_through = 1;            /* (the ensemble waits where it is, as for the editor's PLAY) */
                    if (!run) clock_start();
                }
            }
        }
        if (page == PG_ED && inc_through) { inc_through = 0; clock_stop(); }   /* (the editor has its own PLAY) */
        if (page != PG_ED && inc_audition) { inc_audition = 0; clock_stop(); }   /* left the editor: it stops */

        /* OCT- / OCT+ and the other page buttons */
        if (page == PG_ED) {
            int i = frag_at(&inc_edit, ed_pos);
            if (b & (1u << BTN_OCT_DOWN)) ed_oct = ctl(CT_ED_OCT, ed_oct - 1);
            if (b & (1u << BTN_OCT_UP)) ed_oct = ctl(CT_ED_OCT, ed_oct + 1);
            if (b & (1u << BTN_FX) && i >= 0) frag_del(&inc_edit, (uint32_t)i);   /* FX: the note out */
            if (b & (1u << BTN_ARP)) ed_pos = (ed_pos + ed_len) % inc_edit.len;   /* ARP: a rest */
        } else if (page == PG_ARR) {
            if (b & (1u << BTN_OCT_DOWN) && arr_cur < inc_piece.n) {   /* out */
                for (w = arr_cur; w + 1u < inc_piece.n; w++) inc_piece.frag[w] = inc_piece.frag[w + 1u];
                inc_piece.n--;
                piece_changed();
            }
            if (b & (1u << BTN_OCT_UP) && arr_cur < inc_piece.n && inc_piece.n < INC_PMAX) {   /* a copy after it */
                for (w = inc_piece.n; w > arr_cur; w--) inc_piece.frag[w] = inc_piece.frag[w - 1u];
                inc_piece.n++;
                arr_cur++;
                piece_changed();
            }
        } else if (page != PG_SAVE) {
            if (b & (1u << BTN_OCT_DOWN)) cur.oct[sel] = (int8_t)ctl(CT_OCT, cur.oct[sel] - 1);
            if (b & (1u << BTN_OCT_UP)) cur.oct[sel] = (int8_t)ctl(CT_OCT, cur.oct[sel] + 1);
        }

        /* the encoders */
        if ((e = fm1_enc_take(ENC_PRESETS)) != 0) {
            uint32_t np = (uint32_t)ctl(CT_ENS, (int32_t)set.ens + e);
            if (np != set.ens) {                /* another ensemble: as saved (the edits are let go) */
                set.ens = (uint8_t)np;
                cur = set.e[np];
                cc_dirty = 0xFFFFu; chg = 1;
                if (page == PG_MIX) redraw = 1;
            }
        }
        if ((e = fm1_enc_take(ENC_SELECT)) != 0) {
            if (page == PG_ED) {                /* another fragment (the edits are let go); playing: at once */
                ed_src = pool_step(ed_src, e, 0);
                frag_get(ed_src, &inc_edit);
                if (ed_pos >= inc_edit.len) ed_pos = 0;
            } else if (page == PG_ARR) {
                arr_cur = (uint32_t)clampi((int32_t)arr_cur + e, 0, (int32_t)(inc_piece.n < INC_PMAX ? inc_piece.n : INC_PMAX - 1u));
            } else if (page == PG_SAVE) {
                sv_what = (uint32_t)clampi((int32_t)sv_what + e, SV_ENS, SV_N - 1);   /* SAVE's 3, then LOAD's */
            } else {
                sel = (uint32_t)ctl(CT_VOICE, (int32_t)sel + e);
                if (page == PG_MIX && sel / 4u != mix_page) { ui_go((uint8_t)(PID_MIX1 + sel / 4u)); mix_page = sel / 4u; redraw = 1; }
            }
        }
        if ((e = fm1_enc_take(ENC_ALGORITHM)) != 0) {
            if (page == PG_ED) aud_instr = wrap_instr(aud_instr, e);
            else if (page == PG_ARR) {          /* the fragment at the place (at +: one added, after the last) */
                if (arr_cur < inc_piece.n) inc_piece.frag[arr_cur] = (uint16_t)pool_step(inc_piece.frag[arr_cur], e, 1);
                else if (inc_piece.n < INC_PMAX) {
                    inc_piece.frag[inc_piece.n] = (uint16_t)pool_step(inc_piece.n ? inc_piece.frag[inc_piece.n - 1u] : 0u, e, 1);
                    inc_piece.n++;
                }
                piece_changed();
            } else if (page == PG_SAVE) {
                if (sv_what == SV_ENS) sv_to[0] = (uint32_t)ctl(CT_ENS, (int32_t)sv_to[0] + e);
                else if (sv_what == SV_PIECE) sv_to[1] = (uint32_t)ctl(CT_PIECE, (int32_t)sv_to[1] + e);
                else if (sv_what == SV_FRAG) sv_to[2] = (uint32_t)ctl(CT_SLOT, (int32_t)sv_to[2] + e);
                else if (sv_what == LD_ENS) sv_to[LD_ENS] = (uint32_t)ctl(CT_ENS, (int32_t)sv_to[LD_ENS] + e);
                else if (sv_what == LD_PIECE) sv_to[LD_PIECE] = (uint32_t)ctl(CT_PIECE, (int32_t)sv_to[LD_PIECE] + e);
                else sv_to[LD_FRAG] = pool_step(sv_to[LD_FRAG], e, 1);   /* (the fragments there are) */
            } else cur.instr[sel] = wrap_instr(cur.instr[sel], e);
        }

        /* the knobs: per page */
        if (page == PG_HOME) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {
                set.rep_min = (uint8_t)ctl(CT_REP_MIN, (int32_t)set.rep_min + e);
                if (set.rep_max < set.rep_min) set.rep_max = set.rep_min;
                chg = 1;
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                set.rep_max = (uint8_t)ctl(CT_REP_MAX, (int32_t)set.rep_max + e);
                if (set.rep_min > set.rep_max) set.rep_min = set.rep_max;
                chg = 1;
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) { set.spread = (uint8_t)ctl(CT_SPREAD, (int32_t)set.spread + e); chg = 1; }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) { set.tempo = (uint8_t)ctl(CT_TEMPO, (int32_t)set.tempo + e); clk_tempo = set.tempo; chg = 1; }
        } else if (page == PG_MIX) {
            for (w = 0; w < 4u; w++)
                if ((e = fm1_enc_take(KN[w])) != 0) {
                    uint32_t p = mix_page * 4u + w;
                    cur.level[p] = (uint8_t)ctl(CT_LEVEL, (int32_t)cur.level[p] + 2 * e);
                    cc_dirty |= 1u << p;
                }
        } else if (page == PG_ED) {
            int i = frag_at(&inc_edit, ed_pos);
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0)   /* the cursor, in 16ths */
                ed_pos = (uint32_t)clampi((int32_t)ed_pos + 6 * e, 0, (int32_t)inc_edit.len - 6);
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {   /* the length (of the note there too) */
                ed_len = (uint32_t)ctl(CT_ED_LEN, (int32_t)ed_len + 6 * e);
                if (i >= 0) {
                    uint32_t d = (uint32_t)clampi((int32_t)inc_edit.ev[i].dur + 6 * e, 1, (int32_t)frag_room(&inc_edit, (uint32_t)i));
                    inc_edit.ev[i].dur = (uint16_t)d;
                    ed_len = d;
                }
            }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) {   /* the velocity (of the note there too) */
                ed_vel = (uint32_t)ctl(CT_ED_VEL, (int32_t)ed_vel + 4 * e);
                if (i >= 0) inc_edit.ev[i].vel = (uint8_t)ed_vel;
            }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {   /* the fragment's length, in eighths */
                frag_set_len(&inc_edit, (uint32_t)ctl(CT_FRAG_LEN, (int32_t)inc_edit.len + (int32_t)INC_EIGHTH * e));
                if (ed_pos >= inc_edit.len) ed_pos = inc_edit.len - 6u;
            }
        } else if (page == PG_ARR) {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) {   /* the piece (its edits let go), from the top */
                uint32_t k = (uint32_t)ctl(CT_PIECE, (int32_t)set.piece + e);
                if (k != set.piece) {
                    set.piece = (uint8_t)k;
                    piece_get(k, &inc_piece);
                    piece_changed();
                    inc_reset_req++;
                    arr_cur = 0;
                    chg = 1;
                }
            }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) {
                inc_piece.voices = (uint8_t)ctl(CT_VOICES, (int32_t)inc_piece.voices + e);
                piece_changed();
            }
            fm1_enc_take(ENC_KNOB3);
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) { set.tempo = (uint8_t)ctl(CT_TEMPO, (int32_t)set.tempo + e); clk_tempo = set.tempo; chg = 1; }
        } else if (page == PG_SAVE) {
            for (w = 0; w < 4u; w++) fm1_enc_take(KN[w]);
        } else {
            if ((e = fm1_enc_take(ENC_KNOB1)) != 0) { set.pulse = e > 0; chg = 1; }
            if ((e = fm1_enc_take(ENC_KNOB2)) != 0) { set.autoadv = e > 0; chg = 1; }
            if ((e = fm1_enc_take(ENC_KNOB3)) != 0) { set.sync_int = e > 0; clock_set_sync(set.sync_int); chg = 1; }
            if ((e = fm1_enc_take(ENC_KNOB4)) != 0) {
                int32_t o = set.ending == INC_END_ALL ? 0 : set.ending == INC_END_LOOP ? 2 : 1;
                set.ending = END_ORDER[clampi(o + (e > 0 ? 1 : -1), 0, 2)];
                chg = 1;
            }
            if (chg) fm_display_invalidate(&set_ds);
        }
        if (chg) { dirty = 1; t_change = fm1_ms; }

        /* the keys: SEQ held + white key solo, SEL held mute; in the editor a key writes a note; in the MIXER a white key
         * mutes; else tap = move on, hold = HOLD */
        keys = fm1_in.notes;
        if (page == PG_MIX || page == PG_ED) armed = 0;   /* (a press begun on another page does nothing here) */
        down = (keys & ~prev) | fm1_input_note_edges();
        prev = keys;
        if (page == PG_ED && !(held & (1u << BTN_SEQ | 1u << BTN_SEL))) {
            for (w = 0; w < NKEYS; w++)
                if (down >> w & 1u) {
                    uint32_t note = (uint32_t)clampi((int32_t)(KEY_LO + w) + 12 * ed_oct, 0, 127);
                    if (frag_put(&inc_edit, ed_pos, ed_len, note, ed_vel)) { msg = "FULL"; msg_t = fm1_ms; msg_n++; }
                    else ed_pos = (ed_pos + ed_len) % inc_edit.len;
                    pv_req = note | ed_vel << 8 | ++pv_n << 16;
                }
            down = 0;
        }
        for (w = 0; w < 16u; w++) {
            uint32_t k = WHITE[w], bit = 1u << w;
            if (down >> k & 1u) {
                if (held & (1u << BTN_SEQ)) { cur.solo ^= (uint16_t)bit; seq_used = 1; continue; }
                if (page == PG_MIX || held & (1u << BTN_SEL)) { cur.mute ^= (uint16_t)bit; sel_used |= (held >> BTN_SEL) & 1u; continue; }
                t_down[w] = fm1_ms;
                armed |= bit;
            }
            if (!(armed & bit)) continue;
            if (keys >> k & 1u) {
                if (fm1_ms - t_down[w] >= LONG_MS) { inc_hold[w] ^= 1u; armed &= ~bit; }
            } else {                            /* let go before LONG_MS (or a press shorter than a loop pass) */
                inc_adv_req[w]++;
                armed &= ~bit;
            }
        }
        if (page == PG_ED && held & (1u << BTN_SEQ | 1u << BTN_SEL)) {   /* (SEQ / SEL + a black key: nothing) */
            seq_used |= (held >> BTN_SEQ) & 1u; sel_used |= (held >> BTN_SEL) & 1u;
        }
        apply_mix();
        sil = silent_mask();
        ened = memcmp(&cur, &set.e[set.ens], sizeof cur) != 0;
        piece_get(set.piece, &tmp_p);
        ped = memcmp(&tmp_p, &inc_piece, sizeof tmp_p) != 0;
        frag_get(ed_src, &tmp_f);
        fed = memcmp(&tmp_f, &inc_edit, sizeof tmp_f) != 0;
        if (msg && fm1_ms - msg_t > MSG_MS) { msg = 0; msg_n++; }

        /* CC 7: a level that moved, at most every 30 ms */
        if (cc_dirty && fm1_ms - cc_t >= 30u) {
            for (w = 0; w < 16u; w++)
                if (cc_dirty >> w & 1u) midi_send(0xB0u | w, 7, cur.level[w]);
            cc_dirty = 0; cc_t = fm1_ms;
        }

        /* the LEDs: a key flashes with its player's notes, glows on HOLD; the MIXER or SEL held shows the mutes, SEQ
         * held the solos; in the editor the key of the note under the cursor */
        {
            int i = frag_at(&inc_edit, ed_pos);
            int32_t ck = i >= 0 ? (int32_t)inc_edit.ev[i].note - (int32_t)KEY_LO - 12 * ed_oct : -1;
            for (w = 0; w < NKEYS; w++) if (page == PG_ED || !(white_mask >> w & 1u))   /* (the black keys, or all) */
                fm1_led_key(KEY_LED(w), page == PG_ED && (int32_t)w == ck);
        }
        for (w = 0; w < 16u; w++) {
            uint32_t c = inc_note_cnt[w], lit, glow;
            if (c != cnt_seen[w]) { cnt_seen[w] = c; flash_t[w] = fm1_ms; }
            if (page == PG_ED && !(held & (1u << BTN_SEQ | 1u << BTN_SEL))) { fm1_led_key_glow(KEY_LED(WHITE[w]), 0); continue; }
            lit = inc_state[w] == INC_PLAY && run && fm1_ms - flash_t[w] < 70u && !(sil >> w & 1u);
            glow = inc_hold[w] && inc_state[w] != INC_DONE;
            if (held & (1u << BTN_SEQ)) lit = cur.solo >> w & 1u, glow = 0;
            else if (page == PG_MIX || held & (1u << BTN_SEL)) lit = cur.mute >> w & 1u, glow = 0;
            fm1_led_key(KEY_LED(WHITE[w]), (int)lit);
            fm1_led_key_glow(KEY_LED(WHITE[w]), (int)(glow && !lit));
#if BOARD_SMK37
            {                                   /* the pad of player w: bottom row 1-8, top row 9-16 */
                uint32_t pad = w < 8u ? w + 8u : w - 8u;
                if (lit) padled_set(pad, 120, 90, 20);
                else if (glow) padled_set(pad, 60, 24, 0);
                else if (sil >> w & 1u) padled_set(pad, 20, 0, 0);
                else if (inc_state[w] == INC_DONE) padled_set(pad, 0, 0, 0);
                else if (w == sel) padled_set(pad, 30, 30, 30);
                else padled_set(pad, 6, 5, 2);
            }
#endif
        }
#if BOARD_SMK37
        padled_flush();
#endif
        {   /* the buttons, by Foundation's LED compositor (framework/led.h): lit while it is on (the page's own button,
             * SAVE with edits, OCT- / OCT+ off 0, PLAY on the beat, ARP playing the piece through), and every other
             * one that does something on this page glows (the page buttons, the page's performance buttons) */
            static uint32_t beat_seen, beat_t;
            FmLedFrame lf;
            uint32_t on = 0, fn = PG_BUTTONS | ui_perf();
            int32_t od = page == PG_ED ? ed_oct : page == PG_ARR ? (arr_cur < inc_piece.n ? -1 : 0) : cur.oct[sel];
            int32_t ou = page == PG_ED ? ed_oct : page == PG_ARR ? (arr_cur < inc_piece.n ? 1 : 0) : cur.oct[sel];
            if (page == PG_ARR && arr_cur >= inc_piece.n) fn &= ~(B(BTN_OCT_DOWN) | B(BTN_OCT_UP));   /* (+: nothing to take out) */
            if (clk_ui_beat != beat_seen) { beat_seen = clk_ui_beat; beat_t = fm1_ms; }
            if (ened || ped || fed) on |= B(BTN_SAVE);
            if (od < 0) on |= B(BTN_OCT_DOWN);
            if (ou > 0) on |= B(BTN_OCT_UP);
            if (run && fm1_ms - beat_t > 90u) on |= B(BTN_PLAY);
            if (page != PG_ED && inc_through) on |= B(BTN_ARP);
            on = fm_page_controller_led_buttons(&ui_pc, PAGES, NPAGES, on);
            fm_led_compose(&lf, fn | on, 0u, on, 0u, 0u, 1);
            for (w = 0; w < 12u; w++) {
                fm1_led_key(LED_BTNS[w], (int)(lf.bright_buttons >> LED_BTNS[w] & 1u));
                fm1_led_key_glow(LED_BTNS[w], (int)(lf.dim_buttons >> LED_BTNS[w] & 1u));
            }
        }

        /* the screen: only what changed */
        if (redraw) {
            redraw = 0;
            lcd_fill(0, HEAD_H, 240, 240u - HEAD_H, C_BLACK);
            {
                FmDisplayState *all[] = {&h1_ds, &h2_ds, &h3_ds, &set_ds, &mix_ds, &ed_ds, &ft_ds, &sv_ds, &help_ds};
                for (w = 0; w < sizeof all / sizeof all[0]; w++) fm_display_invalidate(all[w]);
            }
            for (w = 0; w < 16u; w++) fm_display_invalidate(&cell_ds[w]);
            for (w = 0; w < 4u; w++) fm_display_invalidate(&strip_ds[w]);
            for (w = 0; w < ARR_COLS * ARR_ROWS; w++) fm_display_invalidate(&arr_ds[w]);
            dot_drawn = 0; ph_drawn = 0;
        }
        if (page == PG_HELP) {
            if (fm_display_should_redraw(&help_ds, help_t)) draw_help(help_t);
            goto drawn;
        }
        st = ped << 3 | (uint32_t)set.piece << 4;
        if (fm_display_should_redraw(&h1_ds, st)) { draw_head1(ped); }
        st = run | (uint32_t)clk_ext() << 1 | inc_finished << 2 | set.ens << 3 | ened << 7 | (msg_n & 0x3Fu) << 8 | (msg != 0) << 14;
        if (fm_display_should_redraw(&h2_ds, st)) { draw_head2(run, (uint32_t)clk_ext(), inc_finished, ened, msg); }
        if (page == PG_ED) {
            st = 1u << 31 | ed_src | (uint32_t)aud_instr << 9 | fed << 14 | (uint32_t)(ed_oct + 3) << 15;
            if (fm_display_should_redraw(&h3_ds, st)) { draw_head3_ed(ed_src, aud_instr, fed, ed_oct); }
        } else if (page == PG_ARR) {
            st = 1u << 30 | inc_piece.n | (uint32_t)inc_piece.voices << 12;
            if (fm_display_should_redraw(&h3_ds, st)) { draw_head3_arr(inc_piece.n, inc_piece.voices); }
        } else if (page == PG_SAVE) {
            if (fm_display_should_redraw(&h3_ds, 0xFFFFFFF0u | (sv_what >= LD_ENS))) draw_head3_save(sv_what >= LD_ENS);
        } else if (page == PG_MIX) {
            if (fm_display_should_redraw(&h3_ds, 0xFFFFFF00u | mix_page)) draw_mix_title(mix_page);
        } else if (page == PG_SET) {
            if (fm_display_should_redraw(&h3_ds, 0xFFFFFFF8u)) draw_head3_set();
        } else {
            st = sel | (uint32_t)cur.instr[sel] << 4 | (uint32_t)(cur.oct[sel] + 3) << 9;
            if (fm_display_should_redraw(&h3_ds, st)) { draw_head3(sel); }
        }
        if (page != PG_SAVE) {                  /* K1..K4: what each does now, and its value */
            uint32_t ons = 15u, hs = 2166136261u;
            char (*lb)[8] = ft_lab, (*vl)[8] = ft_val;
            for (w = 0; w < 4u; w++) lb[w][0] = vl[w][0] = 0;
            if (page == PG_HOME) {
                put(lb[0], "FEW"); put_u(vl[0], set.rep_min);
                put(lb[1], "MOST"); put_u(vl[1], set.rep_max);
                put(lb[2], "SPRD"); put_u(vl[2], set.spread);
                put(lb[3], "TEMPO"); put_u(vl[3], (clock_bpm10() + 5u) / 10u);
            } else if (page == PG_MIX) {
                for (w = 0; w < 4u; w++) { put_u(put(lb[w], "V"), mix_page * 4u + w + 1u); put_u(vl[w], cur.level[mix_page * 4u + w]); }
            } else if (page == PG_ED) {
                int i = frag_at(&inc_edit, ed_pos);
                put(lb[0], "CURS"); ed_pos_name(vl[0], ed_pos);
                put(lb[1], "LEN"); ed_len_name(vl[1], i >= 0 ? inc_edit.ev[i].dur : ed_len);
                put(lb[2], "VEL"); put_u(vl[2], i >= 0 ? inc_edit.ev[i].vel : ed_vel);
                put(lb[3], "FRAG"); put(put_u(vl[3], inc_edit.len / INC_EIGHTH), "/8");
            } else if (page == PG_ARR) {
                put(lb[0], "PIECE"); put_u(vl[0], set.piece);
                put(lb[1], "VOICE"); put_u(vl[1], inc_piece.voices);
                put(lb[3], "TEMPO"); put_u(vl[3], (clock_bpm10() + 5u) / 10u);
                ons = 11u;
            } else {
                put(lb[0], "PULSE"); put(vl[0], set.pulse ? "ON" : "OFF");
                put(lb[1], "AUTO"); put(vl[1], set.autoadv ? "ON" : "OFF");
                put(lb[2], "SYNC"); put(vl[2], set.sync_int ? "INT" : "AUTO");
                put(lb[3], "END"); put(vl[3], END_SHORT[set.ending <= INC_END_LOOP ? set.ending : 0u]);
            }
            for (w = 0; w < 4u; w++) hs = str_hash(str_hash(hs, lb[w]), vl[w]);
            if (fm_display_should_redraw(&ft_ds, hs ^ ons)) draw_foot((const char (*)[8])lb, (const char (*)[8])vl, ons);
        }
        if (page == PG_HOME) {
            uint32_t dots = 0, fresh = inc_reset_req != inc_reset_seen;   /* (from the top, not yet begun: all wait) */
            for (w = 0; w < 16u; w++) {
                uint32_t pend = !fresh && (uint8_t)(inc_adv_req[w] - inc_adv_seen[w]) != 0u, idx = fresh ? 0u : inc_frag[w];
                uint32_t id = idx < inc_piece.n ? inc_piece.frag[idx] : 0u;
                uint32_t state = !fresh ? inc_state[w] : w < inc_piece.voices && inc_piece.n ? (uint32_t)INC_WAIT : (uint32_t)INC_DONE;
                uint32_t sig = idx | state << 6 | (uint32_t)inc_hold[w] << 8 | (sil >> w & 1u) << 9 |
                               pend << 10 | (uint32_t)(w == sel) << 11 | id << 12 | (uint32_t)inc_piece.n << 19;
                if (fm_display_should_redraw(&cell_ds[w], sig)) {
                    draw_cell(w, id, idx, inc_piece.n, state, inc_hold[w], sil >> w & 1u, pend, w == sel);
                    dot_drawn &= ~(1u << w);
                }
                if (run && fm1_ms - flash_t[w] < 70u && inc_state[w] == INC_PLAY && !(sil >> w & 1u)) dots |= 1u << w;
            }
            for (w = 0; w < 16u; w++)
                if ((dots ^ dot_drawn) >> w & 1u) draw_dot(w, dots >> w & 1u);
            dot_drawn = dots;
        } else if (page == PG_MIX) {
            for (w = 0; w < 4u; w++) {
                uint32_t p = mix_page * 4u + w;
                uint32_t sig = p | (uint32_t)cur.level[p] << 4 | (sil >> p & 1u) << 11 | (cur.mute >> p & 1u) << 12 |
                               (cur.solo >> p & 1u) << 13 | (uint32_t)(p == sel) << 14 | (uint32_t)cur.instr[p] << 15;
                if (fm_display_should_redraw(&strip_ds[w], sig)) { draw_strip(w, p, p == sel); }
            }
        } else if (page == PG_ED) {
            uint32_t x = 0, lo = (uint32_t)((int32_t)KEY_LO + 12 * ed_oct - 2);   /* (the keys and a little more) */
            uint32_t h = frag_hash(&inc_edit) ^ (ed_pos * 2654435761u) ^ (ed_len << 20) ^ ((uint32_t)(ed_oct + 3) << 28);
            if (fm_display_should_redraw(&ed_ds, h)) { draw_roll(&inc_edit, lo, ed_pos, ed_len); ph_drawn = ~0u; }
            if (inc_audition && run) {          /* (the playhead: a pass of the fragment fills the strip) */
                uint32_t len = inc_edit.len ? inc_edit.len : INC_EIGHTH;
                x = (inc_aud_pos + 1u) * ROLL_W / len;
                if (x > ROLL_W) x = ROLL_W;
            }
            if (ph_drawn == ~0u) { lcd_fill(ROLL_X, PH_Y, ROLL_W, 4, C_DARK); ph_drawn = 0; }
            if (x != ph_drawn) { draw_playhead(ph_drawn, x); ph_drawn = x; }
        } else if (page == PG_ARR) {
            uint32_t occ = 0, row0, s, q;
            row0 = arr_cur / ARR_COLS > ARR_ROWS - 2u ? arr_cur / ARR_COLS - (ARR_ROWS - 2u) : 0u;
            for (s = 0; s < ARR_COLS * ARR_ROWS; s++) {
                uint32_t idx = row0 * ARR_COLS + s, kind = idx < inc_piece.n ? 0u : idx == inc_piece.n && idx < INC_PMAX ? 1u : 2u;
                uint32_t id = kind == 0u ? inc_piece.frag[idx] : 0u, curs = idx == arr_cur;
                uint32_t sig;
                for (q = 0, occ = 0; kind == 0u && q < 16u; q++) occ |= inc_state[q] == INC_PLAY && inc_frag[q] == idx;
                sig = id | kind << 9 | curs << 11 | occ << 12 | idx << 13;
                if (fm_display_should_redraw(&arr_ds[s], sig)) { draw_arr_cell(s, idx, id, kind, curs, occ); }
            }
        } else if (page == PG_SAVE) {
            uint32_t sig = sv_what | sv_to[sv_what] << 3 | fed << 10 | ped << 11 | ened << 12 | (uint32_t)set.ens << 13 | (uint32_t)set.piece << 16;
            if (fm_display_should_redraw(&sv_ds, sig)) { draw_save(sv_what, sv_to, ed_src, fed, ped, ened); }
        } else {
            uint32_t sig = set.pulse | set.autoadv << 1 | set.sync_int << 2 | (uint32_t)set.ending << 3 | (isr_us_max / 50u) << 5;
            if (fm_display_should_redraw(&set_ds, sig)) draw_settings();
        }

    drawn:
        if ((dirty || pdirty || fdirty) && !run && quiet() && fm1_ms - t_change > 2000u) {   /* 2 s after a change, stopped and
                                                 * silent (an erase stalls the sound) */
            if (dirty) { set_check(); settings_save(&set, sizeof set); dirty = 0; }
            if (pdirty) { pcs_check(); slot_save(SL_PIECE, &pcs, sizeof pcs); pdirty = 0; }
            if (fdirty) {                       /* (~0.4 s: 8 sectors) */
                slot_save(SL_FRAG, &inc_store, FR_A);
                if (FR_B) slot_save(SL_FRAG + 1u, (const uint8_t *)&inc_store + FR_A, FR_B);
                fdirty = 0;
            }
        }
    }
}
