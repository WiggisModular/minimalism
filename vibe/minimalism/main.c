/* SPDX-License-Identifier: GPL-3.0-only */
/* MINIMALISM as a native Vibe, built with the VIBE FM SDK (Apache-2.0; its NOTICE: vibe/sdk-licences/): minimal
 * music by the rules of Terry Riley's In C (1964), for 16 players and a pulse, each on its own MIDI channel. The
 * ensemble (inc_engine.h), the voices (inc_voice.h) and the sounds (inc_tables.h) are the FM-1 firmware's, included
 * from firmware/src as they are; this file is everything the player sees and touches, on the 480 x 320 display, the
 * 16 RGB pads and the knobs.
 *
 * No score is in here: the DEMO piece (MINIMALISM's own) plays; what you arrange and save is kept (vibe_store_*).
 *
 *   PADS 1..16     the players. Tap: the player moves on to its next fragment at the end of the repeat it is in
 *                  (stopped: the piece starts).
 *                  Hold (2 s): HOLD on / off (it stays on its fragment). Lit by what each one does
 *   KEYS 1..16     the same as the pads (the lowest 16 keys)
 *   PLAY           starts / stops (places stay); at the end: from the top. REC: from the top. STOP: stops
 *   A / B / DATA   the selected player / its instrument (26 that play the notes, 4 drum kits) / the ensemble (E1..E8);
 *                  on ARRANGE: the place / the fragment there
 *   K1 .. K5       the pages PLAY, MIX, SET, ARRANGE, CHOP (or tap the tabs); RETURN: PLAY
 *   PLAY page      encoders 1..4: the fewest repeats, the most repeats, the spread, the tempo
 *   MIX page       encoders 1..4: the levels of the selected player's group of four
 *   SET page       encoders 1..4: the pulse, auto (players move on by themselves), the ending, sync
 *   ARRANGE page   encoders 1..4: the piece (1..8, from the top), its voices, the place, the fragment there. F1 OUT
 *                  (the place out), F2 COPY (a copy after it), F3 ADD (a place at the end), F4 TOP, F5 SAVE, F6 LOAD.
 *                  A number in a place: the players that are there. * after the piece: edits not saved yet
 *   CHOP page      a MIDI file into a PIECE (chop_page.h). The files: A chooses, F1 opens, F2 up, F3 adds a folder.
 *                  The voice as a piano roll: encoders 1..4 the voice, how often it is cut, the cursor (by beats), the
 *                  PIECE it goes to; A the cursor by 16ths, B transposes (OCT - / + by octaves), LEFT / RIGHT from cut
 *                  to cut. F1 a cut here on / off, F2 hear the fragment (looped), F3 the grid, F4 which note of a
 *                  chord, F5 MAKE the piece, F6 the files. DATA stays the ensembles'
 *   MENU           SAVE / LOAD an ENSEMBLE or a PIECE into / from a slot: A the thing, B (or encoder 1) the slot,
 *                  ENTER does it, RETURN goes back. A save of a piece to another slot is a copy
 *   F1..F6         the selected player: NEXT, HOLD, MUTE, SOLO; F5 SAVE and F6 LOAD open the menu (OCT - / + the octave)
 *   HOME           what every control does
 *   MIDI out       player p on channel p (1..16), the notes as they sound (a kit: General MIDI drum notes)
 *   the DAW        every setting is a parameter (automation, the Editor); its transport starts and stops the piece and
 *                  leads the tempo (SYNC AUTO); the 16 players are its mixer (mix_<n>_level / _mute / _solo)
 *
 * What is kept: ensembles.bin (E1..E8), pieces.bin (PIECE 1..8) on a SAVE; work.bin (the piece being worked on, with
 * its edits) when the host asks (VIBE_EV_SAVE: a DAW saves its project, the VIBE switches off); pool.bin (the
 * fragments: the DEMO's and the chopped ones) on a CHOP page's MAKE.
 *
 * The engine runs at 44.1 kHz, as on the FM-1, and is resampled to the host's rate. Two flows (VIBE_PARALLEL_AUDIO):
 * the engine's requests are 8- and 32-bit values with one writer each, as they were between the FM-1's main loop and
 * its audio ISR. */
#include "vibe.h"
#include "vibe_gfx.h"
#include "vibe_dsp.h"
void *memset(void *d, int c, size_t n);       /* (the SDK's: vibe_sdk.c) */

VIBE_PARALLEL_AUDIO

#include "../../firmware/src/inc_voice.h"
static void app_sound(uint32_t p, uint32_t note, uint32_t vel);
#define INC_SOUND(p, note, vel) app_sound(p, note, vel)
#include "../../firmware/src/inc_engine.h"
#include "chop.h"

#define FS_ENGINE 44100u
#define ACCENT 0xFFC440u
#define BG 0x0B0D12u
#define PANEL 0x1A1E28u
#define LINE 0x2A3040u
#define MUTED 0x8A93A6u
#define FG 0xE6EAF2u

/* ---- the parameters: every setting (the DAW saves them, automates them; the Editor shows them) */
enum { P_TEMPO, P_REP_MIN, P_REP_MAX, P_SPREAD, P_PULSE, P_AUTO, P_ENDING, P_SYNC, P_ENS,
       P_INSTR, P_OCT = P_INSTR + 16, P_LEVEL = P_OCT + 16, P_MUTE = P_LEVEL + 16, P_SOLO = P_MUTE + 16,
       P_SELECT = P_SOLO + 16, P_PIECE, P_N };
static const char *const OFF_ON[] = {"OFF", "ON"};
static const char *const ENDINGS[] = {"EACH", "ALL", "LOOP"};
static const char *const SYNCS[] = {"AUTO", "INTERNAL"};
static vibe_param PRM[P_N];
static const char *PGROUP[P_N];
static char prm_id[64][16], prm_name[64][20];   /* (the 16-fold ones, written in vibe_on_init) */

static void prm(int i, const char *id, const char *name, float lo, float hi, float def, const char *unit, int steps,
                const char *const *choices, const char *group)
{
    PRM[i].id = id; PRM[i].name = name; PRM[i].min = lo; PRM[i].max = hi; PRM[i].def = def; PRM[i].unit = unit;
    PRM[i].steps = steps; PRM[i].choices = choices; PGROUP[i] = group;
}
static char *cat(char *d, const char *a, int n, const char *b)   /* a, n (1..16), b */
{
    char nb[4], *p = d;
    while (*a) *p++ = *a++;
    vg_itoa(n, nb);
    for (a = nb; *a; ) *p++ = *a++;
    while (*b) *p++ = *b++;
    *p = 0;
    return d;
}
static void params_make(void)
{
    int p, k = 0;
    prm(P_TEMPO, "tempo", "Tempo", 40, 240, 120, "BPM", 201, 0, "A · PIECE");
    prm(P_REP_MIN, "rep_min", "Fewest repeats", 1, 64, 8, "", 64, 0, "A · PIECE");
    prm(P_REP_MAX, "rep_max", "Most repeats", 1, 64, 20, "", 64, 0, "A · PIECE");
    prm(P_SPREAD, "spread", "Spread", 1, 255, 3, "", 255, 0, "A · PIECE");
    prm(P_PULSE, "pulse", "Pulse", 0, 1, 1, "", 2, OFF_ON, "A · PIECE");
    prm(P_AUTO, "auto", "Auto", 0, 1, 1, "", 2, OFF_ON, "A · PIECE");
    prm(P_ENDING, "ending", "Ending", 0, 2, 0, "", 3, ENDINGS, "A · PIECE");
    prm(P_SYNC, "sync", "Sync", 0, 1, 0, "", 2, SYNCS, "A · PIECE");
    prm(P_ENS, "ensemble", "Ensemble", 0, 7, 0, "", 8, INC_PRESET_NAME, "A · PIECE");
    for (p = 0; p < 16; p++) {
        prm(P_INSTR + p, cat(prm_id[k], "instr_", p + 1, ""), cat(prm_name[k], "Player ", p + 1, " sound"), 0,
            INC_NINSTR - 1, INC_PRESET_INSTR[0][p], "", INC_NINSTR, INC_INSTR_NAME, "B · SOUNDS"); k++;
        prm(P_OCT + p, cat(prm_id[k], "oct_", p + 1, ""), cat(prm_name[k], "Player ", p + 1, " octave"), -3, 3,
            INC_PRESET_OCT[0][p], "", 7, 0, "B · SOUNDS"); k++;
        prm(P_LEVEL + p, cat(prm_id[k], "mix_", p + 1, "_level"), cat(prm_name[k], "Player ", p + 1, " level"), 0, 1,
            100.0f / 127.0f, "", 0, 0, "C · MIX"); k++;
        prm(P_MUTE + p, cat(prm_id[k], "mix_", p + 1, "_mute"), cat(prm_name[k], "Player ", p + 1, " mute"), 0, 1,
            0, "", 2, OFF_ON, "C · MIX"); k++;
    }
    for (p = 0; p < 16; p++)                    /* (the ids and names above took 64 buffers; solo: its own) */
        prm(P_SOLO + p, 0, 0, 0, 1, 0, "", 2, OFF_ON, "C · MIX");
    prm(P_SELECT, "mix_select", "Selected player", 1, 16, 1, "", 16, 0, "C · MIX");
    prm(P_PIECE, "piece", "Piece", 1, 8, 1, "", 8, 0, "A · PIECE");
}
static char solo_id[16][16], solo_name[16][20];
static void params_solo(void)
{
    int p;
    for (p = 0; p < 16; p++) {
        PRM[P_SOLO + p].id = cat(solo_id[p], "mix_", p + 1, "_solo");
        PRM[P_SOLO + p].name = cat(solo_name[p], "Player ", p + 1, " solo");
    }
}
static int pi(int i) { float v = vibe_param_get(i); return (int)(v < 0 ? v - 0.5f : v + 0.5f); }
static void pset(int i, float v)
{
    if (v < PRM[i].min) v = PRM[i].min;
    if (v > PRM[i].max) v = PRM[i].max;
    vibe_param_set(i, v);
}

/* ---- what the audio flow plays: written by the control flow (one writer each), read by the audio */
static volatile uint8_t voice_instr[16];
static volatile uint32_t a_tempo = 120, a_sync_int, a_run_req, a_run_want;
static volatile uint32_t a_running, a_host;     /* (the audio writes: the display shows them) */
static volatile float a_bpm = 120;
static uint8_t midi_sent[16];
static volatile uint32_t aud_sel;               /* the player whose sound a fragment is heard with (CHOP) */
static int cur_frame;                           /* the host frame the engine is at (MIDI out, sample-exact) */

static uint32_t instr_snd(uint32_t ins, uint32_t note)
{
    return ins < INC_NMELODIC ? ins : INC_KIT_SND[ins - INC_NMELODIC][note % 12u];
}
static void app_sound(uint32_t p, uint32_t note, uint32_t vel)   /* (the audio flow: from inc_tick) */
{
    if (p == INC_PULSE) { if (vel) iv_note(p, INC_SND_PULSE, note, vel); else iv_off(p); return; }
    if (p == INC_AUD) { if (vel) iv_note(p, instr_snd(voice_instr[aud_sel], note), note, vel); else iv_off(p); return; }
    if (p >= 16u) { if (!vel) iv_off(p); return; }
    if (vel) {
        uint32_t ins = voice_instr[p], mnote = note;
        if (ins >= INC_NMELODIC) mnote = INC_KIT_GM[ins - INC_NMELODIC][note % 12u];
        iv_note(p, instr_snd(ins, note), note, vel);
        midi_sent[p] = (uint8_t)mnote;
        vibe_midi_send_at((uint8_t)(0x90u | p), (uint8_t)mnote, (uint8_t)vel, cur_frame);
    } else {
        if (iv[p].note == note) iv_off(p);
        vibe_midi_send_at((uint8_t)(0x80u | p), midi_sent[p], 0, cur_frame);
    }
}

/* ---- the control flow's state */
static uint32_t sel;                            /* the selected player */
static int page, help, menu;                    /* 0 PLAY, 1 MIX, 2 SET, 3 ARRANGE, 4 CHOP; HOME's; the SAVE / LOAD menu */
static int menu_row, menu_slot[4];              /* the SAVE / LOAD menu: its row, the slot of each row (1..8) */
static char toast[28];
static uint64_t toast_t;
static uint32_t arr_cur;                        /* ARRANGE's place (n: the "+" after the last) */
static float enc_acc[VE_COUNT];                 /* the encoders' fractions */
static uint64_t pad_t[16];                      /* when a pad (or key) went down, + 1; 0 = up */
static uint8_t pad_used[16];                    /* its hold was HOLD already */
static uint32_t seen_cnt[16];
static uint64_t flash_t[16];
static float sr = 48000.0f;

static void apply(void)                         /* the parameters into the engine and the voices */
{
    uint32_t p, mute = 0, solo = 0, sil;
    for (p = 0; p < 16u; p++) { if (pi(P_MUTE + (int)p)) mute |= 1u << p; if (pi(P_SOLO + (int)p)) solo |= 1u << p; }
    sil = mute | (solo ? (uint16_t)~solo : 0u);
    for (p = 0; p < 16u; p++) {
        uint32_t ins = (uint32_t)pi(P_INSTR + (int)p);
        float l = vibe_param_get(P_LEVEL + (int)p);
        if (ins >= INC_NINSTR) ins = 0;
        voice_instr[p] = (uint8_t)ins;
        inc_transpose[p] = (int8_t)(ins < INC_NMELODIC ? 12 * (INC_SND[ins].oct + pi(P_OCT + (int)p)) : 0);
        iv_level[p] = sil >> p & 1u ? 0u : (uint16_t)(l * l * 32767.0f);
    }
    iv_level[INC_PULSE] = pi(P_PULSE) ? 20000u : 0u;
    inc_silent = sil;
    inc_auto = (uint32_t)pi(P_AUTO);
    inc_pulse_on = (uint32_t)pi(P_PULSE);
    inc_rep_min = (uint32_t)pi(P_REP_MIN);
    inc_rep_max = (uint32_t)pi(P_REP_MAX);
    if (inc_rep_max < inc_rep_min) inc_rep_max = inc_rep_min;
    inc_spread = (uint32_t)pi(P_SPREAD);
    inc_end = (uint32_t)pi(P_ENDING);
    a_tempo = (uint32_t)pi(P_TEMPO);
    a_sync_int = (uint32_t)pi(P_SYNC);
    sel = (uint32_t)pi(P_SELECT) - 1u;
    if (sel > 15u) sel = 0;
    aud_sel = sel;
    iv_level[INC_AUD] = 20000u;
    inc_aud_transpose = (int8_t)(voice_instr[sel] < INC_NMELODIC ? 12 * INC_SND[voice_instr[sel]].oct : 0);
}
/* ---- the ensembles and the pieces, and what is kept (vibe_store_*: the DAW project, the browser, the VIBE's card) */
typedef struct { uint8_t instr[16]; int8_t oct[16]; uint8_t level[16]; uint16_t mute, solo; } ens_t;
typedef struct { inc_piece_t pc[8]; char pname[8][12]; } pcs_t;
#define NENS INC_NPRESET
#define NPIECE 8
#define FMAGIC 0x314C4E4Du                      /* "MNL1" */
void *memcpy(void *d, const void *s, size_t n);   /* (the SDK's) */
static ens_t ens_slot[NENS];                    /* E1..E8 as saved */
static pcs_t pcs;                               /* PIECE 1..8 as saved ("": PIECE n) */
static int cur_piece = 1;                       /* the piece being worked on, in inc_piece, with its edits: 1..8 */
static struct { uint32_t magic; ens_t e[NENS]; } ens_file;
static struct { uint32_t magic; pcs_t p; } pcs_file;
static struct { uint32_t magic, piece; inc_piece_t pc; } work_file;

static char *sp(char *d, const char *s) { while (*s) *d++ = *s++; *d = 0; return d; }
static char *su(char *d, uint32_t v) { vg_itoa((int)v, d); while (*d) d++; return d; }

static void ens_get(ens_t *q)                   /* the parameters as an ensemble */
{
    int p;
    q->mute = q->solo = 0;
    for (p = 0; p < 16; p++) {
        q->instr[p] = (uint8_t)pi(P_INSTR + p);
        q->oct[p] = (int8_t)pi(P_OCT + p);
        q->level[p] = (uint8_t)(vibe_param_get(P_LEVEL + p) * 127.0f + 0.5f);
        if (pi(P_MUTE + p)) q->mute |= (uint16_t)(1u << p);
        if (pi(P_SOLO + p)) q->solo |= (uint16_t)(1u << p);
    }
}
static void ens_set(const ens_t *q, int slot)   /* an ensemble into the parameters */
{
    int p;
    for (p = 0; p < 16; p++) {
        pset(P_INSTR + p, q->instr[p]);
        pset(P_OCT + p, q->oct[p]);
        pset(P_LEVEL + p, (float)q->level[p] / 127.0f);
        pset(P_MUTE + p, (float)(q->mute >> p & 1u));
        pset(P_SOLO + p, (float)(q->solo >> p & 1u));
    }
    pset(P_ENS, (float)slot);
}
static int ens_same(const ens_t *a, const ens_t *b)
{
    int p;
    if (a->mute != b->mute || a->solo != b->solo) return 0;
    for (p = 0; p < 16; p++) if (a->instr[p] != b->instr[p] || a->oct[p] != b->oct[p] || a->level[p] != b->level[p]) return 0;
    return 1;
}
static int ens_edited(void) { ens_t q; ens_get(&q); return !ens_same(&q, &ens_slot[pi(P_ENS) & 7]); }
static void ens_defaults(void)
{
    int i, p;
    for (i = 0; i < (int)NENS; i++) {
        for (p = 0; p < 16; p++) {
            ens_slot[i].instr[p] = INC_PRESET_INSTR[i][p]; ens_slot[i].oct[p] = INC_PRESET_OCT[i][p]; ens_slot[i].level[p] = 100;
        }
        ens_slot[i].mute = ens_slot[i].solo = 0;
    }
}
static void ens_check(void)
{
    int i, p;
    for (i = 0; i < (int)NENS; i++)
        for (p = 0; p < 16; p++) {
            ens_t *q = &ens_slot[i];
            if (q->instr[p] >= INC_NINSTR) q->instr[p] = 0;
            if (q->oct[p] < -3) q->oct[p] = -3;
            if (q->oct[p] > 3) q->oct[p] = 3;
            if (q->level[p] > 127) q->level[p] = 127;
        }
}
static void name_set(char *d, const char *s) { int i; for (i = 0; i < 11 && s[i]; i++) d[i] = s[i]; for (; i < 12; i++) d[i] = 0; }
static void pcs_defaults(void)                  /* PIECE 1 the DEMO, the others empty */
{
    int i;
    memset(&pcs, 0, sizeof pcs);
    for (i = 0; i < NPIECE; i++) pcs.pc[i].voices = 16;
    for (i = 0; i < (int)INC_NDEMO; i++) pcs.pc[0].frag[i] = (uint16_t)(INC_ID_USER + (uint32_t)i);
    pcs.pc[0].n = INC_NDEMO;
    name_set(pcs.pname[0], INC_DEMO_NAME);
}
static void piece_fix(inc_piece_t *q)           /* what was read is checked */
{
    uint32_t v;
    if (q->voices < 1u || q->voices > 16u) q->voices = 16;
    if (q->n > INC_PMAX) q->n = 0;
    q->pad = 0;
    for (v = 0; v < INC_PMAX; v++) if (q->frag[v] >= INC_ID_EDIT || v >= q->n) q->frag[v] = 0;
}
static int piece_same(const inc_piece_t *a, const inc_piece_t *b)   /* (the places past n are not a difference) */
{
    uint32_t v;
    if (a->voices != b->voices || a->n != b->n) return 0;
    for (v = 0; v < a->n; v++) if (a->frag[v] != b->frag[v]) return 0;
    return 1;
}
static void pcs_check(void)
{
    int i, v;
    for (i = 0; i < NPIECE; i++) {
        piece_fix(&pcs.pc[i]);
        pcs.pname[i][11] = 0;
        for (v = 0; v < 11; v++) if (pcs.pname[i][v] && (pcs.pname[i][v] < 0x20 || pcs.pname[i][v] > 0x7E)) pcs.pname[i][v] = '?';
    }
}
static char *piece_text(int k, char *b)         /* "3 DEMO", or "PIECE 3" without a name */
{
    char *q;
    if (pcs.pname[k - 1][0]) { q = su(b, (uint32_t)k); q = sp(q, " "); return sp(q, pcs.pname[k - 1]); }
    return su(sp(b, "PIECE "), (uint32_t)k);
}
static char *ens_text(int k, char *b) { char *q = su(sp(b, "E"), (uint32_t)k + 1u); q = sp(q, " "); return sp(q, INC_PRESET_NAME[k & 7]); }

static int store_get(const char *name, void *buf, int size)   /* 1: the file is there, whole */
{
    return vibe_store_size(name) == size && vibe_store_read(name, buf, size) == size;
}
static int save_ens(void)                       /* 0: written */
{
    int i;
    ens_file.magic = FMAGIC;
    for (i = 0; i < (int)NENS; i++) ens_file.e[i] = ens_slot[i];
    return vibe_store_write("ensembles.bin", &ens_file, (int)sizeof ens_file);
}
static int save_pcs(void) { pcs_file.magic = FMAGIC; pcs_file.p = pcs; return vibe_store_write("pieces.bin", &pcs_file, (int)sizeof pcs_file); }
static int save_work(void)                      /* the piece being worked on, with its edits */
{
    work_file.magic = FMAGIC; work_file.piece = (uint32_t)cur_piece; work_file.pc = inc_piece;
    return vibe_store_write("work.bin", &work_file, (int)sizeof work_file);
}
static int save_pool(void) { return vibe_store_write("pool.bin", &inc_store, (int)sizeof inc_store); }
static void pool_restore(void)                  /* the fragments as kept, checked; the DEMO's over them */
{
    static inc_ufrag_t u;
    uint32_t s;
    if (!store_get("pool.bin", &inc_store, (int)sizeof inc_store)) { memset(&inc_store, 0, sizeof inc_store); inc_offsets(); return; }
    inc_offsets();
    for (s = 0; s < INC_NUSER; s++)
        if (inc_store.n[s]) { inc_uget(s, &u); inc_frag_check(&u); inc_uset(s, &u); }
}
static void restore(void)                       /* what was kept: the ensembles, the pieces, the piece being worked on */
{
    int i;
    ens_defaults();
    pcs_defaults();
    if (store_get("ensembles.bin", &ens_file, (int)sizeof ens_file) && ens_file.magic == FMAGIC) {
        for (i = 0; i < (int)NENS; i++) ens_slot[i] = ens_file.e[i];
        ens_check();
    }
    if (store_get("pieces.bin", &pcs_file, (int)sizeof pcs_file) && pcs_file.magic == FMAGIC) { pcs = pcs_file.p; pcs_check(); }
    cur_piece = 1; inc_piece = pcs.pc[0];
    if (store_get("work.bin", &work_file, (int)sizeof work_file) && work_file.magic == FMAGIC &&
        work_file.piece >= 1u && work_file.piece <= (uint32_t)NPIECE) {
        cur_piece = (int)work_file.piece; inc_piece = work_file.pc; piece_fix(&inc_piece);
    }
}
static void piece_changed(void) { VIBE_RELEASE(); inc_piece_ver++; }
static void piece_load(int k)                   /* PIECE k as saved: the one being worked on, from the top */
{
    if (k < 1) k = 1;
    if (k > NPIECE) k = NPIECE;
    cur_piece = k;
    inc_piece = pcs.pc[k - 1];
    piece_changed();
    inc_reset_req++;
    arr_cur = 0;
    pset(P_PIECE, (float)k);
}
static void ensemble(int e)                     /* ensemble slot e (as saved) into the players */
{
    if (e < 0) e = 0;
    if (e > 7) e = 7;
    ens_set(&ens_slot[e], e);
}

/* ---- the DEMO's fragments into the pool (the pieces' places point into it) */
static void demo_pool(void)
{
    static inc_ufrag_t u;
    uint32_t f, i;
    for (f = 0; f < INC_NDEMO; f++) {
        memset(&u, 0, sizeof u);
        u.len = INC_DEMO_LEN[f];
        for (i = INC_DEMO_FRAG_EV[f]; i < INC_DEMO_FRAG_EV[f + 1u] && u.n < INC_UEV; i++) u.ev[u.n++] = INC_DEMO_EV[i];
        inc_uset(f, &u);
    }
}

static void cp_dropped(void);                   /* (chop_page.h) */
void vibe_on_init(float sample_rate)
{
    sr = sample_rate > 1000.0f ? sample_rate : 48000.0f;
    iv_init();
    params_make();
    params_solo();
    vibe_params(PRM, P_N);
    vibe_param_groups(PGROUP);
    vibe_editor_accent(ACCENT);
    pool_restore();
    demo_pool();
    restore();
    piece_changed();
    inc_reset_req++;
    pset(P_PIECE, (float)cur_piece);
    apply();
    vf_mode(VF_ON_HOLD);                        /* DATA has a job (the ensemble): ENTER held = FOCUS */
    /* (no vf_clicks: a click on a value would switch FOCUS on and take DATA away from the ensembles) */
    vibe_label(VB_K1, "PLAY"); vibe_label(VB_K2, "MIX"); vibe_label(VB_K3, "SET"); vibe_label(VB_K4, "ARRANGE");
    vibe_label(VB_K5, "CHOP");
    vibe_label(VB_PLAY, "PLAY"); vibe_label(VB_REC, "TOP");
    cp_dropped();                               /* (also asks the host to let files be dropped) */
}

/* ---- the audio flow: the clock in 16-frame steps at 44.1 kHz (as on the FM-1), resampled to the host's rate */
static int32_t ib[2u * IV_CTL];                 /* one step, Q15 */
static uint32_t ib_at = IV_CTL;
static float s_prev_l, s_prev_r, s_cur_l, s_cur_r, rs_pos;
static uint32_t tick_acc, was_run, host_was_playing, run_done;

static void engine_step(void)                   /* IV_CTL frames: the clock, the voices */
{
    uint32_t i;
    if (a_running) {
        uint32_t bpm = (uint32_t)(a_bpm + 0.5f);
        if (bpm < 20u) bpm = 20u;
        if (bpm > 400u) bpm = 400u;
        tick_acc += IV_CTL * bpm * INC_PPQN;    /* ticks a frame: bpm * 24 / 60 / 44100 */
        while (tick_acc >= 60u * FS_ENGINE) { tick_acc -= 60u * FS_ENGINE; inc_tick(); }
        if (inc_finished) a_running = 0;        /* the last player left */
    }
    if (was_run && !a_running) inc_silence();   /* stopped: every note ends */
    was_run = a_running;
    for (i = 0; i < 2u * IV_CTL; i++) ib[i] = 0;
    iv_render(ib, IV_CTL);
    ib_at = 0;
}

void vibe_on_audio(const float *in, float *out_l, float *out_r, int frames)
{
    const vibe_transport_info *tp = vibe_transport();
    float step = (float)FS_ENGINE / sr;
    uint32_t rq = a_run_req;
    int f;
    (void)in;
    if (rq != run_done) {                       /* PLAY / STOP / TOP from the control flow */
        VIBE_ACQUIRE();
        run_done = rq;
        if (a_run_want && inc_finished) inc_reset_req++;
        a_running = a_run_want;
        tick_acc = 0;
    }
    a_host = !a_sync_int && tp->has && tp->bpm > 0.0f;
    if (a_host) {                               /* SYNC AUTO: the host's transport starts and stops us, its tempo leads */
        a_bpm = tp->bpm;
        if (tp->playing && !host_was_playing) { inc_reset_rt++; a_running = 1; tick_acc = 0; }
        if (!tp->playing && host_was_playing) a_running = 0;
    } else a_bpm = (float)a_tempo;
    host_was_playing = tp->has ? (uint32_t)tp->playing : 0u;
    for (f = 0; f < frames; f++) {
        float fr, l, r;
        cur_frame = f;
        rs_pos += step;
        while (rs_pos >= 1.0f) {                /* the next engine frame */
            rs_pos -= 1.0f;
            if (ib_at >= IV_CTL) engine_step();
            s_prev_l = s_cur_l; s_prev_r = s_cur_r;
            s_cur_l = (float)ib[2u * ib_at] * (1.0f / 32768.0f);
            s_cur_r = (float)ib[2u * ib_at + 1u] * (1.0f / 32768.0f);
            ib_at++;
        }
        fr = rs_pos;
        l = s_prev_l + (s_cur_l - s_prev_l) * fr;
        r = s_prev_r + (s_cur_r - s_prev_r) * fr;
        out_l[f] = l > 1.0f ? 1.0f : l < -1.0f ? -1.0f : l;
        out_r[f] = r > 1.0f ? 1.0f : r < -1.0f ? -1.0f : r;
    }
}

/* ---- the control flow: events */
static void run_ask(uint32_t want) { a_run_want = want; VIBE_RELEASE(); a_run_req++; }
static void say(const char *t) { char *q = sp(toast, t); (void)q; toast_t = vibe_frames() + 1u; }
static void player_tap(uint32_t p)              /* (stopped: the piece starts, it plays at once) */
{
    inc_adv_req[p]++;
    if (!a_running) run_ask(1);
}
static void player_hold(uint32_t p) { inc_hold[p] = (uint8_t)!inc_hold[p]; }
static int frag_empty(uint32_t id) { return id < INC_NUSER && !inc_ulen(id); }
static uint32_t pool_step(uint32_t id, int d)   /* the next fragment in the pool, empty slots skipped, round the ends */
{
    uint32_t i;
    for (i = 0; i < INC_NUSER; i++) {
        id = (uint32_t)((int)(id + INC_NUSER) + (d < 0 ? -1 : 1)) % INC_NUSER;
        if (!frag_empty(id)) break;
    }
    return id;
}
static void arr_goto(int c) { int n = (int)inc_piece.n; arr_cur = (uint32_t)(c < 0 ? 0 : c > n ? n : c); }
static void arr_frag(int d)                     /* the fragment at the place; at the "+": a new place */
{
    if (arr_cur >= inc_piece.n) {
        if (inc_piece.n >= INC_PMAX) return;
        inc_piece.frag[inc_piece.n] = (uint16_t)pool_step(inc_piece.n ? inc_piece.frag[inc_piece.n - 1u] : (uint32_t)INC_NUSER - 1u, d);
        inc_piece.n++;
        arr_cur = inc_piece.n - 1u;
    } else inc_piece.frag[arr_cur] = (uint16_t)pool_step(inc_piece.frag[arr_cur], d);
    piece_changed();
}
static void arr_out(void)                       /* the place out, the rest down */
{
    uint32_t i;
    if (arr_cur >= inc_piece.n) return;
    for (i = arr_cur; i + 1u < inc_piece.n; i++) inc_piece.frag[i] = inc_piece.frag[i + 1u];
    inc_piece.n--;
    inc_piece.frag[inc_piece.n] = 0;
    piece_changed();
}
static void arr_copy(void)                      /* a copy after the place; the cursor on it */
{
    uint32_t i;
    if (arr_cur >= inc_piece.n || inc_piece.n >= INC_PMAX) return;
    for (i = inc_piece.n; i > arr_cur + 1u; i--) inc_piece.frag[i] = inc_piece.frag[i - 1u];
    inc_piece.frag[arr_cur + 1u] = inc_piece.frag[arr_cur];
    inc_piece.n++;
    arr_cur++;
    piece_changed();
}
static void arr_add(void) { arr_cur = inc_piece.n; arr_frag(1); }
static void arr_top(void) { inc_reset_req++; run_ask(1); say("FROM THE TOP"); }
static void arr_voices(int d)
{
    int v = (int)inc_piece.voices + d;
    inc_piece.voices = (uint8_t)(v < 1 ? 1 : v > 16 ? 16 : v);
    piece_changed();
}
static int piece_edited(void) { return !piece_same(&inc_piece, &pcs.pc[cur_piece - 1]); }

enum { M_SV_ENS, M_SV_PIECE, M_LD_ENS, M_LD_PIECE };
static void menu_open(void)
{
    menu = 1; menu_row = 0;
    menu_slot[0] = menu_slot[2] = (pi(P_ENS) & 7) + 1;
    menu_slot[1] = menu_slot[3] = cur_piece;
}
static void menu_do(void)
{
    int k = menu_slot[menu_row];
    switch (menu_row) {
    case M_SV_ENS:
        ens_get(&ens_slot[k - 1]); pset(P_ENS, (float)(k - 1));
        say(save_ens() ? "NOT KEPT (NO STORAGE)" : "ENSEMBLE SAVED");
        break;
    case M_SV_PIECE:
        pcs.pc[k - 1] = inc_piece;
        if (k != cur_piece) { int i; for (i = 0; i < 12; i++) pcs.pname[k - 1][i] = pcs.pname[cur_piece - 1][i]; }
        cur_piece = k; pset(P_PIECE, (float)k);
        say(save_pcs() ? "NOT KEPT (NO STORAGE)" : "PIECE SAVED");
        break;
    case M_LD_ENS: ensemble(k - 1); apply(); say("ENSEMBLE LOADED"); break;
    case M_LD_PIECE: piece_load(k); say(pcs.pc[k - 1].n ? "PIECE LOADED" : "AN EMPTY PIECE"); break;
    }
}

static void toggle(int i) { pset(i, pi(i) ? 0.0f : 1.0f); apply(); }
#include "chop_page.h"
static void sel_set(int s) { s = (s % 16 + 16) % 16; pset(P_SELECT, (float)(s + 1)); apply(); }
static void octave(int d) { pset(P_OCT + (int)sel, (float)(pi(P_OCT + (int)sel) + d)); apply(); }
static void page_set_to(int p)                  /* K1..K5, the tabs, RETURN */
{
    if (p != PG_CHOP) hear_stop();
    else if (page != PG_CHOP) cp_enter();
    page = p;
    menu = 0;
}
static void soft(int k)                         /* F1..F6: the selected player; on ARRANGE the piece, on CHOP the file */
{
    if (page == PG_CHOP) { cp_soft(k); return; }
    if (page == 3) {
        switch (k) {
        case 0: arr_out(); break;
        case 1: arr_copy(); break;
        case 2: arr_add(); break;
        case 3: arr_top(); break;
        case 4: menu_open(); menu_row = M_SV_PIECE; break;
        case 5: menu_open(); menu_row = M_LD_PIECE; break;
        }
        return;
    }
    switch (k) {
    case 0: player_tap(sel); break;
    case 1: player_hold(sel); break;
    case 2: toggle(P_MUTE + (int)sel); break;
    case 3: toggle(P_SOLO + (int)sel); break;
    case 4: menu_open(); menu_row = M_SV_ENS; break;
    case 5: menu_open(); menu_row = M_LD_ENS; break;
    }
}
static int detents(int enc, float v)            /* fractional turns add up to whole steps */
{
    int d;
    enc_acc[enc] += v;
    d = (int)enc_acc[enc];
    enc_acc[enc] -= (float)d;
    return d;
}
static void knob(int enc, int d)                /* encoders 1..4 on the open page */
{
    static const int PLAYK[4] = {P_REP_MIN, P_REP_MAX, P_SPREAD, P_TEMPO};
    static const int SETK[4] = {P_PULSE, P_AUTO, P_ENDING, P_SYNC};
    if (page == PG_CHOP) { cp_knob(enc, d); return; }
    if (page == 3) {
        if (enc == 0) { int k = cur_piece + d; piece_load(k < 1 ? 1 : k > NPIECE ? NPIECE : k); return; }
        if (enc == 1) arr_voices(d);
        else if (enc == 2) arr_goto((int)arr_cur + d);
        else arr_frag(d);
        return;
    }
    if (page == 0) {
        int i = PLAYK[enc];
        pset(i, (float)(pi(i) + d));
        if (i == P_REP_MIN && pi(P_REP_MAX) < pi(P_REP_MIN)) pset(P_REP_MAX, (float)pi(P_REP_MIN));
        if (i == P_REP_MAX && pi(P_REP_MIN) > pi(P_REP_MAX)) pset(P_REP_MIN, (float)pi(P_REP_MAX));
        if (i == P_TEMPO && vibe_transport()->has) vibe_transport_ask_tempo((float)pi(P_TEMPO));
    } else if (page == 1) {
        int i = P_LEVEL + (int)(sel & ~3u) + enc;
        pset(i, vibe_param_get(i) + (float)d / 127.0f);
    } else {
        int i = SETK[enc];
        pset(i, (float)(pi(i) + d));
    }
    apply();
}
static void tabs(int x) { int p = (x - 10) / 92; page_set_to(p < 0 ? 0 : p > PG_CHOP ? PG_CHOP : p); }

void vibe_on_event(const vibe_event *e)
{
    int id, r = vf_event(e, &id), d;
    if (r != VF_NO) return;
    /* a transport button or a pad ends the hearing of a fragment first */
    if (cp_hear && (e->type == VIBE_EV_PAD || e->type == VIBE_EV_KEY || (e->type == VIBE_EV_BUTTON && e->down &&
        (e->id == VB_PLAY || e->id == VB_STOP || e->id == VB_REC || e->id == VB_MENU || e->id == VB_HOME)))) hear_stop();
    switch (e->type) {
    case VIBE_EV_PAD:
    case VIBE_EV_KEY:
        if (e->id < 16) {
            uint32_t p = e->id;
            if (e->down) { pad_t[p] = vibe_frames() + 1u; pad_used[p] = 0; sel_set((int)p); }
            else { if (pad_t[p] && !pad_used[p]) player_tap(p); pad_t[p] = 0; }
        }
        break;
    case VIBE_EV_ENCODER:
        d = detents(e->id, e->value);
        if (!d) break;
        if (menu) {
            if (e->id == VE_1 || e->id == VE_B) { int k = menu_slot[menu_row] + d; menu_slot[menu_row] = k < 1 ? 1 : k > 8 ? 8 : k; }
            else if (e->id == VE_A || e->id == VE_DATA) { int r = menu_row + d; menu_row = r < 0 ? 0 : r > 3 ? 3 : r; }
            break;
        }
        if (page == 3 && e->id == VE_A) arr_goto((int)arr_cur + d);
        else if (page == 3 && e->id == VE_B) arr_frag(d);
        else if (page == PG_CHOP && (e->id == VE_A || e->id == VE_B)) cp_turn(e->id, d);
        else if (e->id <= VE_4) knob(e->id, d);
        else if (e->id == VE_A) sel_set((int)sel + d);
        else if (e->id == VE_B) {
            int i = P_INSTR + (int)sel, v = (pi(i) + d) % (int)INC_NINSTR;
            pset(i, (float)(v < 0 ? v + (int)INC_NINSTR : v)); apply();
        } else if (e->id == VE_DATA) ensemble((pi(P_ENS) & 7) + d), apply();
        break;
    case VIBE_EV_BUTTON:
        if (!e->down) break;
        if (help) { if (e->id == VB_HOME || e->id == VB_RETURN) help = 0; break; }
        if (menu && (e->id == VB_MENU || e->id == VB_RETURN || e->id == VB_F6)) { menu = 0; break; }
        if (menu && (e->id == VB_ENTER || e->id == VB_F5)) { menu_do(); break; }
        if (menu && e->id >= VB_F1 && e->id <= VB_F4) { menu_row = e->id - VB_F1; break; }
        if (menu && (e->id == VB_LEFT || e->id == VB_RIGHT)) {
            int r = menu_row + (e->id == VB_RIGHT ? 1 : -1);
            menu_row = r < 0 ? 0 : r > 3 ? 3 : r;
            break;
        }
        if (e->id == VB_MENU) { menu_open(); break; }
        if (page == PG_CHOP && cp_button(e->id)) break;
        if (e->id >= VB_F1 && e->id <= VB_F6) soft(e->id - VB_F1);
        else if (e->id >= VB_K1 && e->id <= VB_K5) page_set_to(e->id - VB_K1);
        else if (e->id == VB_RETURN) page_set_to(0);
        else if (e->id == VB_HOME) help = 1;
        else if (e->id == VB_OCT_DOWN) { if (page == 3) arr_out(); else octave(-1); }
        else if (e->id == VB_OCT_UP) { if (page == 3) arr_copy(); else octave(1); }
        else if (e->id == VB_LEFT) sel_set((int)sel - 1);
        else if (e->id == VB_RIGHT) sel_set((int)sel + 1);
        else if (e->id == VB_PLAY) {
            uint32_t go = !a_running;
            run_ask(go);
            if (vibe_transport()->has) vibe_transport_ask_play((int)go);
        } else if (e->id == VB_STOP) run_ask(0);
        else if (e->id == VB_REC) { inc_reset_req++; run_ask(1); }
        break;
    case VIBE_EV_PARAM:
        if (pi(P_PIECE) != cur_piece) piece_load(pi(P_PIECE));
        apply();
        break;
    case VIBE_EV_MEDIA:
        cp_media(e);
        break;
    case VIBE_EV_SAVE:                          /* the host keeps the state now: what is not saved yet comes back */
        save_work();
        break;
    case VIBE_EV_TOUCH:
        if (e->id == VIBE_TOUCH_DOWN && !help) {
            int x = VIBE_TOUCH_X(e), y = VIBE_TOUCH_Y(e);
            if (menu) {
                if (y >= 72 && y < 200) { menu_row = (y - 72) / 32 > 3 ? 3 : (y - 72) / 32; }
            } else if (y >= 40 && y < 68) tabs(x);
            else if (page == PG_CHOP) cp_touch(x, y);
            else if (page == 3 && y >= 102 && y < 222 && x >= 10 && x < 470) {
                int c = (int)(arr_cur / 24) * 24 + (y - 102) / 40 * 8 + (x - 10) / 57;
                arr_goto(c);
            } else if (y >= 72 && y < 224 && x >= 10 && x < 470) {
                int c = (x - 10) / 115, row = page == 0 ? (y - 72) / 38 : 0;
                if (page == 0) sel_set(row * 4 + c);
                else if (page == 1) sel_set((x - 10) * 16 / 460);
            }
        }
        break;
    }
}

/* ---- the control flow: the display, the lights */
static const char *const HELP_ROWS[] = {
    "PAD / KEY", "next fragment",
    "PAD 2 S", "HOLD on/off",
    "PLAY", "start / stop",
    "STOP", "stop",
    "REC", "from the top",
    "A", "player, place",
    "B", "instr., fragm.",
    "DATA", "ensemble 1-8",
    "LEFT/RIGHT", "player",
    "K1-K5", "pages; K5 CHOP",
    "RETURN", "PLAY page",
    "ENC PLAY", "rep, rep, spr, bpm",
    "ENC MIX", "4 levels",
    "ENC SET", "pls auto end sync",
    "ENC ARR", "piece voic plc fr",
    "F1-F4", "NEXT HOLD M S",
    "F1-4 ARR", "OUT COPY ADD TOP",
    "F5 F6", "SAVE  LOAD",
    "OCT -/+", "octave; ARR: out/cp",
    "MENU", "SAVE / LOAD",
    "ENTER 2 S", "FOCUS",
    "MIDI OUT", "channel = player" };

static uint32_t frag_rgb(uint32_t id)           /* every fragment its own colour (hues a golden angle apart) */
{
    float h = (float)((id * 137u) % 360u) / 60.0f, f = h - (float)(int)h, v = 1.0f, sat = 0.65f;
    float q = v * (1.0f - sat), r = v * (1.0f - sat * f), t = v * (1.0f - sat * (1.0f - f)), R, G, B;
    switch ((int)h % 6) {
    case 0: R = v; G = t; B = q; break;
    case 1: R = r; G = v; B = q; break;
    case 2: R = q; G = v; B = t; break;
    case 3: R = q; G = r; B = v; break;
    case 4: R = t; G = q; B = v; break;
    default: R = v; G = q; B = r; break;
    }
    return ((uint32_t)(R * 255.0f) << 16) | ((uint32_t)(G * 255.0f) << 8) | (uint32_t)(B * 255.0f);
}
static uint32_t state_rgb(uint32_t p)
{
    uint32_t st = inc_state[p];
    if ((inc_silent >> p) & 1u) return 0x803030u;
    if (inc_hold[p]) return 0xFFFFFFu;
    if (st == INC_PLAY) return inc_frag[p] < inc_pc.n ? frag_rgb(inc_id(inc_frag[p])) : ACCENT;
    if (st == INC_WAIT) return 0x3060A0u;
    return 0x202430u;
}
static void header(void)
{
    char b[24], nm[24], *q;
    vg_rect(0, 0, VIBE_SCREEN_W, 38, PANEL);
    vg_text("MINIMALISM", 12, 10, VG_MED, ACCENT, VG_LEFT);
    piece_text(cur_piece, nm);
    vg_text(nm, 135, 10, VG_MED, FG, VG_LEFT);
    vg_text(INC_PRESET_NAME[pi(P_ENS) & 7], 135 + vg_text_width(nm, VG_MED) + 14 > 215 ? 135 + vg_text_width(nm, VG_MED) + 14 : 215, 10, VG_MED, MUTED, VG_LEFT);
    q = vg_itoa((int)(a_bpm + 0.5f), b);
    while (*q) q++;
    q[0] = ' '; q[1] = 'B'; q[2] = 'P'; q[3] = 'M'; q[4] = 0;
    vg_text(b, 405, 10, VG_MED, a_host ? 0x6EE7A8u : FG, VG_RIGHT);
    vg_text(inc_finished ? "END" : a_running ? "PLAY" : "STOP", 468, 10, VG_MED, a_running ? ACCENT : MUTED, VG_RIGHT);
}
static void tab_row(void)
{
    static const char *const T[5] = {"PLAY", "MIX", "SET", "ARRANGE", "CHOP"};
    int i;
    for (i = 0; i < 5; i++) {
        vg_round(10 + i * 92, 41, 88, 26, 5, page == i ? ACCENT : LINE);
        vg_text(T[i], 10 + i * 92 + 44, 46, VG_MED, page == i ? 0x000000u : MUTED, VG_CENTER);
    }
}
static void values(const char *const *lab, const char *const *val, const float *ring)
{
    int i;
    for (i = 0; i < 4; i++) {
        int x = 10 + i * 115;
        vg_round(x + 2, 228, 111, 50, 5, PANEL);
        vg_text(lab[i], x + 57, 232, VG_SMALL, MUTED, VG_CENTER);
        vg_text(val[i], x + 57, 250, VG_BIG, FG, VG_CENTER);
        vibe_led_ring(VE_1 + i, ring[i], 0);
    }
}
static void softkeys(void)
{
    static const char *const S[6] = {"NEXT", "HOLD", "MUTE", "SOLO", "SAVE", "LOAD"};
    static const char *const A[6] = {"OUT", "COPY", "ADD", "TOP", "SAVE", "LOAD"};
    int i;
    for (i = 0; i < 6; i++) {
        int on = page < 3 && ((i == 1 && inc_hold[sel]) || (i == 2 && pi(P_MUTE + (int)sel)) || (i == 3 && pi(P_SOLO + (int)sel)));
        const char *t = page == PG_CHOP ? (br_view || !mid_ok ? CP_FILE_KEYS[i] : CP_ROLL_KEYS[i]) : page == 3 ? A[i] : S[i];
        if (page == PG_CHOP && !br_view && i == 1) on = cp_hear;
        vg_round(i * 80 + 3, 286, 74, 30, 5, on ? ACCENT : LINE);
        vg_text(t, i * 80 + 40, 293, VG_BOLD, on ? 0x000000u : FG, VG_CENTER);
    }
}
static void captions(void)                      /* the F keys' own captions follow the page */
{
    static const char *const S[6] = {"NEXT", "HOLD", "MUTE", "SOLO", "SAVE", "LOAD"};
    static const char *const A[6] = {"OUT", "COPY", "ADD", "TOP", "SAVE", "LOAD"};
    static int shown = -1;
    int i, m = page == 3 ? 1 : page == PG_CHOP ? (br_view || !mid_ok ? 2 : 3) : 0;
    if (shown == m) return;
    shown = m;
    for (i = 0; i < 6; i++) vibe_label(VB_F1 + i, m == 3 ? CP_ROLL_KEYS[i] : m == 2 ? CP_FILE_KEYS[i] : m ? A[i] : S[i]);
}
static void page_play(uint64_t now)
{
    int p;
    char b[4][12], *v[4];
    static const char *const L[4] = {"FEWEST REPEATS", "MOST REPEATS", "SPREAD", "TEMPO"};
    float ring[4];
    for (p = 0; p < 16; p++) {
        int x = 10 + (p & 3) * 115, y = 72 + (p >> 2) * 38;
        uint32_t c = state_rgb((uint32_t)p), st = inc_state[p];
        char nb[16], *q;
        int lit = now - flash_t[p] < (uint64_t)(sr * 0.09f);
        vg_round(x + 2, y + 1, 111, 35, 5, p == (int)sel ? 0x2C3346u : PANEL);
        vg_rect(x + 2, y + 4, 5, 29, lit ? 0xFFFFFFu : c);
        vg_text(vg_itoa(p + 1, nb), x + 12, y + 3, VG_BOLD, FG, VG_LEFT);
        vg_text(INC_INSTR_SHORT[voice_instr[p] % INC_NINSTR], x + 34, y + 3, VG_SMALL, MUTED, VG_LEFT);
        if (st == INC_DONE) vg_text("DONE", x + 12, y + 19, VG_SMALL, MUTED, VG_LEFT);
        else if (st == INC_WAIT) vg_text("WAITS", x + 12, y + 19, VG_SMALL, 0x6A9AD0u, VG_LEFT);
        else {
            q = vg_itoa(inc_frag[p] + 1, nb);
            while (*q) q++;
            *q++ = '/'; vg_itoa(inc_pc.n, q);
            vg_text(nb, x + 12, y + 19, VG_SMALL, FG, VG_LEFT);
        }
        if (inc_hold[p]) vg_text("HOLD", x + 108, y + 19, VG_SMALL, 0xFFFFFFu, VG_RIGHT);
        else if ((inc_silent >> p) & 1u) vg_text("MUTE", x + 108, y + 19, VG_SMALL, 0xD06060u, VG_RIGHT);
        if (p == (int)sel) vg_frame(x + 2, y + 1, 111, 35, 2, ACCENT);
    }
    for (p = 0; p < 4; p++) v[p] = b[p];
    vg_itoa(pi(P_REP_MIN), b[0]); vg_itoa(pi(P_REP_MAX), b[1]); vg_itoa(pi(P_SPREAD), b[2]); vg_itoa(pi(P_TEMPO), b[3]);
    ring[0] = (vibe_param_get(P_REP_MIN) - 1) / 63.0f; ring[1] = (vibe_param_get(P_REP_MAX) - 1) / 63.0f;
    ring[2] = (vibe_param_get(P_SPREAD) - 1) / 254.0f; ring[3] = (vibe_param_get(P_TEMPO) - 40) / 200.0f;
    values(L, (const char *const *)v, ring);
}
static void page_mix(void)
{
    int p;
    char b[4][12], lb[4][12], *v[4], *l[4];
    float ring[4];
    for (p = 0; p < 16; p++) {
        int x = 10 + p * 28 + 6, hgt = (int)(vibe_param_get(P_LEVEL + p) * 110.0f);
        int grp = (p >> 2) == (int)(sel >> 2);
        uint32_t c = ((inc_silent >> p) & 1u) ? 0x803030u : grp ? ACCENT : 0x6A6F80u;
        vg_rect(x, 76, 20, 112, LINE);
        vg_rect(x, 76 + 112 - hgt, 20, hgt, c);
        vg_text(vg_itoa(p + 1, b[0]), x + 10, 192, VG_SMALL, p == (int)sel ? ACCENT : MUTED, VG_CENTER);
        if (pi(P_SOLO + p)) vg_text("S", x + 10, 207, VG_SMALL, 0x6EE7A8u, VG_CENTER);
        if (p == (int)sel) vg_frame(x - 3, 73, 26, 150, 2, ACCENT);
    }
    for (p = 0; p < 4; p++) {
        int q = (int)(sel & ~3u) + p, k;
        char *s = lb[p];
        const char *n = INC_INSTR_SHORT[voice_instr[q] % INC_NINSTR];
        vg_itoa(q + 1, s); while (*s) s++; *s++ = ' ';
        for (k = 0; n[k] && k < 6; k++) *s++ = n[k];
        *s = 0;
        vg_itoa((int)(vibe_param_get(P_LEVEL + q) * 127.0f + 0.5f), b[p]);
        v[p] = b[p]; l[p] = lb[p];
        ring[p] = vibe_param_get(P_LEVEL + q);
    }
    values((const char *const *)l, (const char *const *)v, ring);
}
static void page_set(void)
{
    static const char *const L[4] = {"PULSE", "AUTO", "ENDING", "SYNC"};
    const char *v[4];
    float ring[4];
    char line[64], *s;
    const char *n;
    v[0] = OFF_ON[pi(P_PULSE) & 1]; v[1] = OFF_ON[pi(P_AUTO) & 1];
    v[2] = ENDINGS[pi(P_ENDING) % 3]; v[3] = SYNCS[pi(P_SYNC) & 1];
    ring[0] = (float)pi(P_PULSE); ring[1] = (float)pi(P_AUTO); ring[2] = pi(P_ENDING) / 2.0f; ring[3] = (float)pi(P_SYNC);
    vg_text("PLAYER", 20, 80, VG_SMALL, MUTED, VG_LEFT);
    s = line; vg_itoa((int)sel + 1, s); while (*s) s++; *s++ = ' ';
    for (n = INC_INSTR_NAME[voice_instr[sel] % INC_NINSTR]; *n; ) *s++ = *n++;
    *s++ = ' '; *s++ = 'O'; *s++ = 'C'; *s++ = 'T'; *s++ = ' ';
    if (pi(P_OCT + (int)sel) > 0) *s++ = '+';
    vg_itoa(pi(P_OCT + (int)sel), s);
    vg_text(line, 20, 96, VG_BIG, FG, VG_LEFT);
    vg_text("PULSE  an eighth-note pulse on high C under the players", 20, 140, VG_SMALL, MUTED, VG_LEFT);
    vg_text("AUTO  the players move on by themselves, each at its own pace", 20, 158, VG_SMALL, MUTED, VG_LEFT);
    vg_text("ENDING  EACH plays its last out  ·  ALL wait for all  ·  LOOP", 20, 176, VG_SMALL, MUTED, VG_LEFT);
    vg_text("SYNC  AUTO: the DAW's transport and tempo lead  ·  INTERNAL", 20, 194, VG_SMALL, MUTED, VG_LEFT);
    values(L, v, ring);
}
static void page_arrange(uint64_t now)
{
    char b[4][14], *v[4], info[56], *q;
    static const char *const L[4] = {"PIECE", "VOICES", "PLACE", "FRAGMENT"};
    float ring[4];
    uint32_t n = inc_piece.n, first = arr_cur / 24u * 24u, c;
    (void)now;
    q = su(sp(info, "PIECE "), (uint32_t)cur_piece);
    if (pcs.pname[cur_piece - 1][0]) { q = sp(q, " "); q = sp(q, pcs.pname[cur_piece - 1]); }
    if (piece_edited()) q = sp(q, " *");
    q = su(sp(q, "   "), n); q = sp(q, n == 1u ? " PLACE  " : " PLACES  ");
    q = su(q, inc_piece.voices); sp(q, " VOICES");
    vg_text(info, 12, 74, VG_BOLD, FG, VG_LEFT);
    for (c = first; c < first + 24u && c <= n; c++) {
        int x = 10 + (int)(c - first) % 8 * 57, y = 102 + (int)(c - first) / 8 * 40, players = 0, p;
        char nb[8];
        vg_round(x + 2, y + 1, 53, 37, 4, c == arr_cur ? 0x2C3346u : PANEL);
        if (c == n) vg_text("+", x + 28, y + 8, VG_BIG, c == arr_cur ? ACCENT : MUTED, VG_CENTER);
        else {
            q = su(sp(nb, "U"), (uint32_t)inc_piece.frag[c] + 1u);
            vg_text(nb, x + 28, y + 4, VG_BOLD, frag_rgb(inc_piece.frag[c]), VG_CENTER);
            for (p = 0; p < (int)inc_piece.voices; p++) if (inc_state[p] != INC_DONE && inc_frag[p] == c) players++;
            if (players) vg_text(vg_itoa(players, nb), x + 28, y + 22, VG_SMALL, ACCENT, VG_CENTER);
            else vg_text(vg_itoa((int)c + 1, nb), x + 28, y + 22, VG_SMALL, MUTED, VG_CENTER);
        }
        if (c < n) vg_rect(x + 6, y + 33, 45, 3, frag_rgb(inc_piece.frag[c]));
        if (c == arr_cur) vg_frame(x + 2, y + 1, 53, 37, 2, ACCENT);
    }
    if (first) vg_text("<", 4, 150, VG_BOLD, MUTED, VG_LEFT);
    if (first + 24u <= n) vg_text(">", 476, 150, VG_BOLD, MUTED, VG_RIGHT);
    vg_itoa(cur_piece, b[0]); vg_itoa((int)inc_piece.voices, b[1]);
    if (arr_cur < n) { q = su(b[2], arr_cur + 1u); *q++ = '/'; su(q, n); } else sp(b[2], "+");
    if (arr_cur < n) su(sp(b[3], "U"), (uint32_t)inc_piece.frag[arr_cur] + 1u); else sp(b[3], "NEW");
    for (c = 0; c < 4u; c++) v[c] = b[c];
    ring[0] = (cur_piece - 1) / 7.0f; ring[1] = (inc_piece.voices - 1) / 15.0f;
    ring[2] = n ? (float)arr_cur / (float)n : 0.0f; ring[3] = arr_cur < n ? (float)inc_piece.frag[arr_cur] / (float)(INC_NUSER - 1u) : 0.0f;
    values(L, (const char *const *)v, ring);
}
static void menu_status(char *d)                /* what the row does with the slot, before it is done */
{
    int k = menu_slot[menu_row];
    const char *t = "";
    switch (menu_row) {
    case M_SV_ENS: t = k - 1 == (pi(P_ENS) & 7) ? "REPLACES IT" : "A COPY, REPLACES THAT ONE"; break;
    case M_SV_PIECE: t = k == cur_piece ? "REPLACES IT" : pcs.pc[k - 1].n ? "A COPY, REPLACES THAT ONE" : "A COPY INTO AN EMPTY SLOT"; break;
    case M_LD_ENS: t = k - 1 == (pi(P_ENS) & 7) && ens_edited() ? "ITS EDITS ARE LET GO" : "INTO THE PLAYERS"; break;
    case M_LD_PIECE: t = !pcs.pc[k - 1].n ? "AN EMPTY PIECE" : k == cur_piece && piece_edited() ? "ITS EDITS ARE LET GO" : "FROM THE TOP"; break;
    }
    sp(d, t);
}
static void page_menu(void)
{
    static const char *const R[4] = {"SAVE ENSEMBLE", "SAVE PIECE", "LOAD ENSEMBLE", "LOAD PIECE"};
    char b[40], *q;
    int i;
    vg_rect(0, 38, VIBE_SCREEN_W, 30, LINE);
    vg_text("SAVE / LOAD", 12, 44, VG_MED, ACCENT, VG_LEFT);
    vg_text("A row  ·  B slot  ·  F5 does it  ·  F6 back", 468, 48, VG_SMALL, MUTED, VG_RIGHT);
    for (i = 0; i < 4; i++) {
        int y = 74 + i * 32, k = menu_slot[i];
        vg_round(10, y, 460, 28, 5, i == menu_row ? 0x2C3346u : PANEL);
        vg_text(R[i], 22, y + 5, VG_BOLD, i == menu_row ? ACCENT : FG, VG_LEFT);
        if (i == M_SV_ENS || i == M_LD_ENS) ens_text(k - 1, b);
        else piece_text(k, b);
        q = b; (void)q;
        vg_text(b, 250, y + 5, VG_BOLD, FG, VG_LEFT);
        if (i == menu_row) vg_frame(10, y, 460, 28, 2, ACCENT);
    }
    q = sp(b, "NOW  ");
    q = piece_text(cur_piece, q); if (piece_edited()) q = sp(q, " *");
    q = sp(q, "  ·  "); q = ens_text(pi(P_ENS) & 7, q); if (ens_edited()) sp(q, " *");
    vg_text(b, 12, 206, VG_SMALL, MUTED, VG_LEFT);
    menu_status(b);
    vg_text(b, 12, 226, VG_MED, FG, VG_LEFT);
    vg_text("* edits not saved yet", 12, 252, VG_SMALL, MUTED, VG_LEFT);
}
static void lights(uint64_t now)
{
    int p;
    for (p = 0; p < 16; p++) {
        uint32_t c = state_rgb((uint32_t)p);
        int lit = now - flash_t[p] < (uint64_t)(sr * 0.09f);
        vibe_led_pad(p, lit ? 0xFFFFFFu : c, lit ? 1.0f : p == (int)sel ? 0.9f : 0.45f);
    }
    vibe_led_button(VB_PLAY, ACCENT, a_running ? 1.0f : 0.15f);
    vibe_led_button(VB_K1, ACCENT, page == 0 ? 1.0f : 0.15f);
    vibe_led_button(VB_K2, ACCENT, page == 1 ? 1.0f : 0.15f);
    vibe_led_button(VB_K3, ACCENT, page == 2 ? 1.0f : 0.15f);
    vibe_led_button(VB_K4, ACCENT, page == 3 ? 1.0f : 0.15f);
    vibe_led_button(VB_K5, ACCENT, page == PG_CHOP ? 1.0f : 0.15f);
    vibe_led_button(VB_MENU, ACCENT, menu ? 1.0f : 0.15f);
}

void vibe_on_draw(uint16_t *fb)
{
    uint64_t now = vibe_frames();
    int p, i;
    (void)fb;
    for (p = 0; p < 16; p++) {                  /* a note: the cell flashes; a pad held 2 s: HOLD */
        uint32_t c = inc_note_cnt[p];
        if (c != seen_cnt[p]) { seen_cnt[p] = c; flash_t[p] = now; }
        if (pad_t[p] && !pad_used[p] && now + 1u - pad_t[p] >= (uint64_t)(sr * 2.0f)) { pad_used[p] = 1; player_hold((uint32_t)p); }
    }
    cp_work();
    lights(now);
    vg_clear(BG);
    if (help) { vg_controls("MINIMALISM", HELP_ROWS, sizeof HELP_ROWS / sizeof HELP_ROWS[0] / 2); return; }
    header();
    captions();
    if (menu) {
        page_menu();
        for (i = 0; i < 6; i++) {
            static const char *const M[6] = {"S.ENS", "S.PIECE", "L.ENS", "L.PIECE", "DO IT", "BACK"};
            vg_round(i * 80 + 3, 286, 74, 30, 5, i == 4 ? ACCENT : LINE);
            vg_text(M[i], i * 80 + 40, 293, VG_BOLD, i == 4 ? 0x000000u : FG, VG_CENTER);
        }
        goto done;
    }
    tab_row();
    if (page == 0) page_play(now); else if (page == 1) page_mix(); else if (page == 2) page_set(); else if (page == 3) page_arrange(now); else page_chop();
    softkeys();
done:
    if (toast_t && now < toast_t + (uint64_t)(sr * 1.6f)) {
        int w = vg_text_width(toast, VG_BOLD) + 24;
        vg_round(240 - w / 2, 252, w, 26, 6, ACCENT);
        vg_text(toast, 240, 257, VG_BOLD, 0x000000u, VG_CENTER);
    }
    vf_begin();
    for (i = 0; i < 4; i++) vf_encoder(VE_1 + i, 12 + i * 115, 228, 111, 50);
    for (i = 0; i < 6; i++) vf_key(VB_F1 + i, i * 80 + 3, 286, 74, 30);
    vf_end(ACCENT);
}
