/* SPDX-License-Identifier: GPL-3.0-only */
/* MINIMALISM as a native Vibe, built with the VIBE FM SDK (Apache-2.0; its NOTICE: vibe/sdk-licences/): minimal
 * music by the rules of Terry Riley's In C (1964), for 16 players and a pulse, each on its own MIDI channel. The
 * ensemble (inc_engine.h), the voices (inc_voice.h) and the sounds (inc_tables.h) are the FM-1 firmware's, included
 * from firmware/src as they are; this file is everything the player sees and touches, on the 480 x 320 display, the
 * 16 RGB pads and the knobs.
 *
 * No score is in here: the DEMO piece (MINIMALISM's own) plays.
 *
 *   PADS 1..16     the players. Tap: the player moves on to its next fragment at the end of the repeat it is in
 *                  (stopped: the piece starts).
 *                  Hold (2 s): HOLD on / off (it stays on its fragment). Lit by what each one does
 *   KEYS 1..16     the same as the pads (the lowest 16 keys)
 *   PLAY           starts / stops (places stay); at the end: from the top. REC: from the top. STOP: stops
 *   A / B / DATA   the selected player / its instrument (26 that play the notes, 4 drum kits) / the ensemble (1..8)
 *   K1 K2 K3       the pages PLAY, MIX, SET (or tap the tabs); RETURN: PLAY
 *   PLAY page      encoders 1..4: the fewest repeats, the most repeats, the spread, the tempo
 *   MIX page       encoders 1..4: the levels of the selected player's group of four
 *   SET page       encoders 1..4: the pulse, auto (players move on by themselves), the ending, sync
 *   F1..F6         the selected player: NEXT, HOLD, MUTE, SOLO, OCT-, OCT+ (and OCT - / + too)
 *   HOME           what every control does
 *   MIDI out       player p on channel p (1..16), the notes as they sound (a kit: General MIDI drum notes)
 *   the DAW        every setting is a parameter (automation, the Editor); its transport starts and stops the piece and
 *                  leads the tempo (SYNC AUTO); the 16 players are its mixer (mix_<n>_level / _mute / _solo)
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
       P_SELECT = P_SOLO + 16, P_N };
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
static int cur_frame;                           /* the host frame the engine is at (MIDI out, sample-exact) */

static uint32_t instr_snd(uint32_t ins, uint32_t note)
{
    return ins < INC_NMELODIC ? ins : INC_KIT_SND[ins - INC_NMELODIC][note % 12u];
}
static void app_sound(uint32_t p, uint32_t note, uint32_t vel)   /* (the audio flow: from inc_tick) */
{
    if (p == INC_PULSE) { if (vel) iv_note(p, INC_SND_PULSE, note, vel); else iv_off(p); return; }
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
static int page, help;                          /* 0 PLAY, 1 MIX, 2 SET; HOME's overview */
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
}
static void ensemble(int e)                     /* a factory ensemble: every player's sound, octave, level; no mute */
{
    int p;
    if (e < 0) e = 0;
    if (e > 7) e = 7;
    pset(P_ENS, (float)e);
    for (p = 0; p < 16; p++) {
        pset(P_INSTR + p, INC_PRESET_INSTR[e][p]);
        pset(P_OCT + p, INC_PRESET_OCT[e][p]);
        pset(P_LEVEL + p, 100.0f / 127.0f);
        pset(P_MUTE + p, 0);
        pset(P_SOLO + p, 0);
    }
}

/* ---- the DEMO piece into the pool, PIECE 1 */
static void demo_seed(void)
{
    static inc_ufrag_t u;
    uint32_t f, i;
    for (f = 0; f < INC_NDEMO; f++) {
        memset(&u, 0, sizeof u);
        u.len = INC_DEMO_LEN[f];
        for (i = INC_DEMO_FRAG_EV[f]; i < INC_DEMO_FRAG_EV[f + 1u] && u.n < INC_UEV; i++) u.ev[u.n++] = INC_DEMO_EV[i];
        inc_uset(f, &u);
        inc_piece.frag[f] = (uint16_t)(INC_ID_USER + f);
    }
    inc_piece.n = INC_NDEMO; inc_piece.voices = 16;
    inc_piece_ver++;
}

void vibe_on_init(float sample_rate)
{
    sr = sample_rate > 1000.0f ? sample_rate : 48000.0f;
    iv_init();
    params_make();
    params_solo();
    vibe_params(PRM, P_N);
    vibe_param_groups(PGROUP);
    vibe_editor_accent(ACCENT);
    demo_seed();
    inc_reset_req++;
    apply();
    vf_mode(VF_ON_HOLD);                        /* DATA has a job (the ensemble): ENTER held = FOCUS */
    vf_clicks(1);
    vibe_label(VB_K1, "PLAY"); vibe_label(VB_K2, "MIX"); vibe_label(VB_K3, "SET");
    vibe_label(VB_F1, "NEXT"); vibe_label(VB_F2, "HOLD"); vibe_label(VB_F3, "MUTE");
    vibe_label(VB_F4, "SOLO"); vibe_label(VB_F5, "OCT-"); vibe_label(VB_F6, "OCT+");
    vibe_label(VB_PLAY, "PLAY"); vibe_label(VB_REC, "TOP");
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
static void player_tap(uint32_t p)              /* (stopped: the piece starts, it plays at once) */
{
    inc_adv_req[p]++;
    if (!a_running) run_ask(1);
}
static void player_hold(uint32_t p) { inc_hold[p] = (uint8_t)!inc_hold[p]; }
static void toggle(int i) { pset(i, pi(i) ? 0.0f : 1.0f); apply(); }
static void sel_set(int s) { s = (s % 16 + 16) % 16; pset(P_SELECT, (float)(s + 1)); apply(); }
static void soft(int k)                         /* F1..F6: the selected player */
{
    switch (k) {
    case 0: player_tap(sel); break;
    case 1: player_hold(sel); break;
    case 2: toggle(P_MUTE + (int)sel); break;
    case 3: toggle(P_SOLO + (int)sel); break;
    case 4: pset(P_OCT + (int)sel, (float)(pi(P_OCT + (int)sel) - 1)); apply(); break;
    case 5: pset(P_OCT + (int)sel, (float)(pi(P_OCT + (int)sel) + 1)); apply(); break;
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
static void tabs(int x) { page = x / 160; if (page > 2) page = 2; }

void vibe_on_event(const vibe_event *e)
{
    int id, r = vf_event(e, &id), d;
    if (r != VF_NO) return;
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
        if (e->id <= VE_4) knob(e->id, d);
        else if (e->id == VE_A) sel_set((int)sel + d);
        else if (e->id == VE_B) {
            int i = P_INSTR + (int)sel, v = (pi(i) + d) % (int)INC_NINSTR;
            pset(i, (float)(v < 0 ? v + (int)INC_NINSTR : v)); apply();
        } else if (e->id == VE_DATA) ensemble(pi(P_ENS) + d), apply();
        break;
    case VIBE_EV_BUTTON:
        if (!e->down) break;
        if (help) { if (e->id == VB_HOME || e->id == VB_RETURN) help = 0; break; }
        if (e->id >= VB_F1 && e->id <= VB_F6) soft(e->id - VB_F1);
        else if (e->id == VB_K1 || e->id == VB_K2 || e->id == VB_K3) page = e->id - VB_K1;
        else if (e->id == VB_RETURN) page = 0;
        else if (e->id == VB_HOME) help = 1;
        else if (e->id == VB_OCT_DOWN) soft(4);
        else if (e->id == VB_OCT_UP) soft(5);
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
        apply();
        break;
    case VIBE_EV_TOUCH:
        if (e->id == VIBE_TOUCH_DOWN && !help) {
            int x = VIBE_TOUCH_X(e), y = VIBE_TOUCH_Y(e);
            if (y >= 40 && y < 68) tabs(x);
            else if (y >= 72 && y < 224 && x >= 10 && x < 470) {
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
    "PADS / KEYS 1-16", "the players: tap = next fragment", "PAD HELD 2 S", "HOLD on / off (stays on its fragment)",
    "PLAY  STOP  REC", "start  /  stop  /  from the top", "A  /  B", "a player  /  its instrument (30)",
    "DATA", "the ensemble (8)", "K1  K2  K3", "the pages PLAY  MIX  SET",
    "F1-F6", "NEXT HOLD MUTE SOLO OCT- OCT+", "ENCODERS 1-4", "the four values on the page",
    "RETURN", "back to PLAY", "ENTER HELD", "FOCUS: DATA walks, ENTER edits",
    "MIDI OUT", "player n on channel n" };

static uint32_t state_rgb(uint32_t p)
{
    uint32_t st = inc_state[p];
    if ((inc_silent >> p) & 1u) return 0x803030u;
    if (inc_hold[p]) return 0xFFFFFFu;
    if (st == INC_PLAY) return ACCENT;
    if (st == INC_WAIT) return 0x3060A0u;
    return 0x202430u;
}
static void header(void)
{
    char b[24], *q;
    vg_rect(0, 0, VIBE_SCREEN_W, 38, PANEL);
    vg_text("MINIMALISM", 12, 10, VG_MED, ACCENT, VG_LEFT);
    vg_text(INC_DEMO_NAME, 150, 10, VG_MED, FG, VG_LEFT);
    vg_text(INC_PRESET_NAME[pi(P_ENS) & 7], 215, 10, VG_MED, MUTED, VG_LEFT);
    q = vg_itoa((int)(a_bpm + 0.5f), b);
    while (*q) q++;
    q[0] = ' '; q[1] = 'B'; q[2] = 'P'; q[3] = 'M'; q[4] = 0;
    vg_text(b, 400, 10, VG_MED, a_host ? 0x6EE7A8u : FG, VG_RIGHT);
    vg_text(inc_finished ? "END" : a_running ? "PLAY" : "STOP", 468, 10, VG_MED, a_running ? ACCENT : MUTED, VG_RIGHT);
}
static void tab_row(void)
{
    static const char *const T[3] = {"PLAY", "MIX", "SET"};
    int i;
    for (i = 0; i < 3; i++) {
        vg_round(10 + i * 155, 41, 150, 26, 5, page == i ? ACCENT : LINE);
        vg_text(T[i], 10 + i * 155 + 75, 46, VG_MED, page == i ? 0x000000u : MUTED, VG_CENTER);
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
    static const char *const S[6] = {"NEXT", "HOLD", "MUTE", "SOLO", "OCT-", "OCT+"};
    int i;
    for (i = 0; i < 6; i++) {
        int on = (i == 1 && inc_hold[sel]) || (i == 2 && pi(P_MUTE + (int)sel)) || (i == 3 && pi(P_SOLO + (int)sel));
        vg_round(i * 80 + 3, 286, 74, 30, 5, on ? ACCENT : LINE);
        vg_text(S[i], i * 80 + 40, 293, VG_BOLD, on ? 0x000000u : FG, VG_CENTER);
    }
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
    lights(now);
    vg_clear(BG);
    if (help) { vg_controls("MINIMALISM", HELP_ROWS, sizeof HELP_ROWS / sizeof HELP_ROWS[0] / 2); return; }
    header();
    tab_row();
    if (page == 0) page_play(now); else if (page == 1) page_mix(); else page_set();
    softkeys();
    vf_begin();
    for (i = 0; i < 4; i++) vf_encoder(VE_1 + i, 12 + i * 115, 228, 111, 50);
    for (i = 0; i < 6; i++) vf_key(VB_F1 + i, i * 80 + 3, 286, 74, 30);
    vf_end(ACCENT);
}
