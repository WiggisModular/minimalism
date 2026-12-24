/* SPDX-License-Identifier: GPL-3.0-only */
/* The web app's link (firmware/src/ml_link.h) on a computer: the frames the web app makes (build/host/in_c.syx, from
 * tests/web_test.mjs) go through the firmware's own decoder, and In C arrives in U1..U53 exactly as tools/inc_score.py
 * reads the score (build/gen/inc_score.h); PIECE 2 is IN C. Then HELLO, GET, the ranges, malformed frames, a
 * fragment that overlaps itself, a piece of 256 places, the pool of notes full (rc 2), SAVE. Protocol 2.
 *   node tests/web_test.mjs && python3 tools/inc_score.py --header build/gen/inc_score.h
 *   cc -O1 -Wall -Ifirmware/src -Ibuild/gen -o build/host/ml_link_test tests/ml_link_test.c && build/host/ml_link_test build/host/in_c.syx */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define INC_SOUND(p, note, vel) ((void)(p), (void)(note), (void)(vel))
#include "inc_engine.h"
#include "inc_score.h"

#define APP_NAME "MINIMALISM"
#define APP_VER "test"
static inc_piece_t pieces[8];
static char names[8][12];
static uint32_t applied_frags, applied_pieces, last_flags = 99, saved_asked, unsaved_now, playing_now;
static void ml_check(inc_ufrag_t *u) { inc_frag_check(u); }
static int ml_apply_frag(uint32_t slot, const inc_ufrag_t *u)
{
    if (inc_uset(slot, u)) return -1;
    applied_frags++; unsaved_now = 1;
    return 0;
}
static void ml_apply_piece(uint32_t k, const inc_piece_t *q, const char *name, uint32_t flags)
{
    pieces[k] = *q; memcpy(names[k], name, 12); last_flags = flags; applied_pieces++; unsaved_now = 1;
}
static void ml_get_piece(uint32_t k, inc_piece_t *q, char *name) { *q = pieces[k]; memcpy(name, names[k], 12); }
static void ml_apply_save(void) { saved_asked++; }
static void ml_state(uint32_t *u, uint32_t *p, uint32_t *pc) { *u = unsaved_now; *p = playing_now; *pc = 2; }
#define ML_NO_POLL
#include "ml_link.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static uint32_t req(const uint8_t *frame, uint32_t n)   /* frame with F0..F7, as the USB hands over the inside */
{
    return ml_handle(frame + 1, n - 2u);
}
static uint32_t frag_frame(uint8_t *f, uint32_t slot, uint32_t len, uint32_t notes, uint32_t note)   /* PUT FRAGMENT:
                                                 * notes notes of 1 tick, one after another; -> its length */
{
    uint32_t w = 0, i;
    f[w++] = 0xF0; f[w++] = 0x7D; f[w++] = 'M'; f[w++] = 'N'; f[w++] = ML_PUT_FRAG;
    f[w++] = slot & 0x7Fu; f[w++] = slot >> 7 & 0x7Fu; f[w++] = len & 0x7Fu; f[w++] = len >> 7 & 0x7Fu; f[w++] = (uint8_t)notes;
    for (i = 0; i < notes; i++) { f[w++] = (uint8_t)(note + i % 12u); f[w++] = 90; f[w++] = (uint8_t)i; f[w++] = 0; f[w++] = 1; f[w++] = 0; }
    f[w++] = 0xF7;
    return w;
}
static uint32_t piece_frame(uint8_t *f, uint32_t k, uint32_t cnt, uint32_t first)   /* PUT PIECE: cnt places, slots
                                                 * first, first + 1, ... */
{
    uint32_t w = 0, i;
    f[w++] = 0xF0; f[w++] = 0x7D; f[w++] = 'M'; f[w++] = 'N'; f[w++] = ML_PUT_PIECE;
    f[w++] = (uint8_t)k; f[w++] = 0; f[w++] = 4;
    for (i = 0; i < ML_NAME; i++) f[w++] = i < 4u ? (uint8_t)"LONG"[i] : 0;
    f[w++] = cnt & 0x7Fu; f[w++] = cnt >> 7 & 0x7Fu;
    for (i = 0; i < cnt; i++) { f[w++] = (first + i) & 0x7Fu; f[w++] = (first + i) >> 7 & 0x7Fu; }
    f[w++] = 0xF7;
    return w;
}
static int same_as_score(uint32_t k)            /* U(k+1) holds In C's fragment k + 1 */
{
    static inc_ufrag_t u;
    uint32_t a = INCS_FRAG_EV[k], b = INCS_FRAG_EV[k + 1u], i;
    inc_uget(k, &u);
    if (u.len != INCS_LEN[k] || u.n != b - a) return 0;
    for (i = 0; i < u.n; i++)
        if (u.ev[i].note != INCS_EV[a + i].note || u.ev[i].vel != INCS_EV[a + i].vel || u.ev[i].start != INCS_EV[a + i].start ||
            u.ev[i].dur != INCS_EV[a + i].dur) return 0;
    return 1;
}

int main(int argc, char **argv)
{
    static uint8_t syx[65536], fr[1024];
    static inc_ufrag_t u;
    uint32_t n = 0, i, k, frames = 0, w, incn;
    FILE *f = fopen(argc > 1 ? argv[1] : "build/host/in_c.syx", "rb");
    if (!f) { perror("in_c.syx (node tests/web_test.mjs first)"); return 1; }
    n = (uint32_t)fread(syx, 1, sizeof syx, f);
    fclose(f);
    inc_offsets();                              /* (as after a load: an empty pool) */

    /* ---- In C, as the web app sends it */
    for (i = 0; i < n;) {
        uint32_t e = i;
        while (e < n && syx[e] != 0xF7u) e++;
        CHECK(syx[i] == 0xF0u && e < n, "frame %u: not F0..F7", frames);
        w = req(syx + i, e - i + 1u);
        CHECK(w > 6u && ml_out[0] == 0xF0u && ml_out[w - 1u] == 0xF7u && ml_out[4] == syx[i + 4u], "frame %u: no reply", frames);
        if (syx[i + 4u] == ML_PUT_FRAG) CHECK(ml_out[7] == 0 && ml_out[8] == syx[i + 9u], "frame %u: rc %u, kept %u of %u", frames, ml_out[7], ml_out[8], syx[i + 9u]);
        if (syx[i + 4u] == ML_PUT_PIECE) CHECK(ml_out[6] == 0, "piece: rc %u", ml_out[6]);
        frames++;
        i = e + 1u;
    }
    CHECK(frames == 55u && applied_frags == 53u && applied_pieces == 1u && saved_asked == 1u, "%u frames, %u fragments, %u pieces, %u saves", frames, applied_frags, applied_pieces, saved_asked);
    for (k = 0; k < INCS_N; k++) CHECK(same_as_score(k), "U%u is not In C's #%u", k + 1u, k + 1u);
    incn = INCS_FRAG_EV[INCS_N];
    CHECK(inc_pool_used == incn, "the pool: %u notes, In C has %u", inc_pool_used, incn);
    CHECK(pieces[1].n == 53u && pieces[1].voices == 16u && !strcmp(names[1], "IN C") && last_flags == 1u, "PIECE 2: %u, %u voices, '%s', flags %u", pieces[1].n, pieces[1].voices, names[1], last_flags);
    for (i = 0; i < 53u; i++) CHECK(pieces[1].frag[i] == i, "PIECE 2 place %u: U%u", i + 1u, pieces[1].frag[i] + 1u);

    /* ---- HELLO: protocol 2, the pool, the slots in use, the pieces */
    {
        static const uint8_t H[] = {0xF0, 0x7D, 'M', 'N', 0, 0xF7};
        w = req(H, sizeof H);
        CHECK(ml_out[5] == 2 && (ml_out[6] | ml_out[7] << 7) == 512u && ml_out[8] == 8 && ml_out[9] == 32 &&
              (ml_out[10] | ml_out[11] << 7) == 768u && ml_out[12] == 24 && ml_out[13] == 1 && ml_out[15] == 2, "HELLO head");
        CHECK((ml_out[16] | ml_out[17] << 7) == 4096u && (uint32_t)(ml_out[18] | ml_out[19] << 7) == incn && (ml_out[20] | ml_out[21] << 7) == 256u,
              "HELLO: pool %u, used %u, places %u", ml_out[16] | ml_out[17] << 7, ml_out[18] | ml_out[19] << 7, ml_out[20] | ml_out[21] << 7);
        CHECK(ml_out[22] == 0x7F && ml_out[22 + 7] == 0x0F && ml_out[22 + 8] == 0, "HELLO: U1..U53 in use (%02x .. %02x %02x)", ml_out[22], ml_out[29], ml_out[30]);
        k = 22u + 74u;                          /* the pieces: 14 bytes each */
        CHECK(ml_out[k + 14u] == 53 && ml_out[k + 15u] == 0 && ml_out[k + 16u] == 16 && !memcmp(ml_out + k + 17u, "IN C", 4), "HELLO: PIECE 2");
        CHECK(!memcmp(ml_out + k + 8u * 14u, "MINIMALISM test", 15) && ml_out[w - 2u] == 0 && w < sizeof ml_out, "HELLO: the version (%u bytes)", w);
    }
    /* ---- GET FRAGMENT, GET PIECE: what went in comes out */
    {
        static const uint8_t G[] = {0xF0, 0x7D, 'M', 'N', 2, 34, 0, 0xF7}, P[] = {0xF0, 0x7D, 'M', 'N', 4, 1, 0xF7};
        w = req(G, sizeof G);
        CHECK(ml_out[5] == 34 && ml_out[7] == 0 && (ml_out[8] | ml_out[9] << 7) == 768u && ml_out[10] == 25 && w == 12u + 25u * 6u, "GET U35 (%u bytes)", w);
        CHECK(w <= sizeof ml_out, "GET: the reply fits");
        w = req(P, sizeof P);
        CHECK(ml_out[5] == 1 && ml_out[6] == 0 && ml_out[7] == 16 && !memcmp(ml_out + 8, "IN C", 4) && ml_out[19] == 53 && ml_out[20] == 0 &&
              ml_out[21 + 2 * 52] == 52 && ml_out[22 + 2 * 52] == 0 && w == 22u + 2u * 53u, "GET PIECE 2 (%u bytes)", w);
    }
    /* ---- out of range, malformed, not ours */
    {
        static const uint8_t BAD_SLOT[] = {0xF0, 0x7D, 'M', 'N', 1, 0, 4, 12, 0, 0, 0xF7};   /* slot 512 */
        static const uint8_t SHORT[] = {0xF0, 0x7D, 'M', 'N', 1, 3, 0, 12, 0, 1, 60, 100, 0xF7};   /* 1 note, 2 bytes of 6 */
        static const uint8_t TOO_LONG[] = {0xF0, 0x7D, 'M', 'N', 1, 3, 0, 1, 7, 0, 0xF7};   /* 897 ticks */
        static const uint8_t BAD_PIECE[] = {0xF0, 0x7D, 'M', 'N', 3, 8, 0, 16, 0,0,0,0,0,0,0,0,0,0,0, 0, 0, 0xF7};
        static const uint8_t BAD_VOICES[] = {0xF0, 0x7D, 'M', 'N', 3, 0, 0, 0, 0,0,0,0,0,0,0,0,0,0,0, 0, 0, 0xF7};
        static const uint8_t BAD_ID[] = {0xF0, 0x7D, 'M', 'N', 3, 0, 0, 4, 0,0,0,0,0,0,0,0,0,0,0, 1, 0, 0, 4, 0xF7};   /* U513 */
        static const uint8_t OLD_PIECE[] = {0xF0, 0x7D, 'M', 'N', 3, 0, 0, 4, 0,0,0,0,0,0,0,0,0,0,0, 1, 5, 0xF7};   /* protocol 1's */
        static const uint8_t LAST_ID[] = {0xF0, 0x7D, 'M', 'N', 3, 0, 0, 4, 0,0,0,0,0,0,0,0,0,0,0, 1, 0, 0x7F, 3, 0xF7};   /* fine: U512 */
        static const uint8_t OTHER[] = {0xF0, 0x7D, 'D', 'Y', 0, 0xF7}, UNKNOWN[] = {0xF0, 0x7D, 'M', 'N', 9, 0xF7};
        uint32_t before = applied_frags;
        req(BAD_SLOT, sizeof BAD_SLOT); CHECK(ml_out[7] == 1, "slot 128: rc %u", ml_out[7]);
        CHECK((ml_out[5] | ml_out[6] << 7) == 512u, "slot 512: the reply's slot");
        req(SHORT, sizeof SHORT); CHECK(ml_out[7] == 1, "short frame: rc %u", ml_out[7]);
        req(TOO_LONG, sizeof TOO_LONG); CHECK(ml_out[7] == 1, "897 ticks: rc %u", ml_out[7]);
        CHECK(applied_frags == before, "a refused fragment was applied");
        req(BAD_PIECE, sizeof BAD_PIECE); CHECK(ml_out[6] == 1, "PIECE 9: rc %u", ml_out[6]);
        req(BAD_VOICES, sizeof BAD_VOICES); CHECK(ml_out[6] == 1, "0 voices: rc %u", ml_out[6]);
        before = applied_pieces;
        req(BAD_ID, sizeof BAD_ID); CHECK(ml_out[6] == 1, "U513 in a piece: rc %u", ml_out[6]);
        req(OLD_PIECE, sizeof OLD_PIECE); CHECK(ml_out[6] == 1, "a protocol 1 piece: rc %u", ml_out[6]);
        CHECK(applied_pieces == before, "a refused piece was applied");
        req(LAST_ID, sizeof LAST_ID); CHECK(ml_out[6] == 0 && pieces[0].n == 1 && pieces[0].frag[0] == 511 && names[0][0] == 0 && last_flags == 0, "U512 in PIECE 1, no name, not played");
        CHECK(req(OTHER, sizeof OTHER) == 0 && req(UNKNOWN, sizeof UNKNOWN) == 0, "another's frame or an unknown command answered");
    }
    /* ---- a fragment that overlaps itself, out of order, past its end: one note at a time, as the FM-1 keeps it */
    {
        static const uint8_t OV[] = {0xF0, 0x7D, 'M', 'N', 1, 99, 0, 48, 0, 4,
                                     60, 100, 0, 0, 24, 0,      /* C at 0, a beat */
                                     64, 100, 12, 0, 12, 0,     /* E at 12: under C, out */
                                     67, 0, 24, 0, 40, 0,       /* G at 24, velocity 0 -> 100, to the end (24) */
                                     72, 100, 50, 0, 6, 0,      /* past the end: out */
                                     0xF7};
        req(OV, sizeof OV);
        CHECK(ml_out[7] == 0 && ml_out[8] == 2, "overlaps: rc %u kept %u, not 2", ml_out[7], ml_out[8]);
        inc_uget(99, &u);
        CHECK(u.n == 2 && u.ev[1].note == 67 && u.ev[1].dur == 24 && u.ev[1].vel == 100, "overlaps: U100");
    }
    /* ---- a piece of 256 places (U257..U512, and back: GET PIECE), 257 too many */
    {
        static const uint8_t P[] = {0xF0, 0x7D, 'M', 'N', 4, 6, 0xF7};
        w = piece_frame(fr, 6, 256, 256);
        CHECK(w - 2u == ML_IN_MAX && w <= 640u, "256 places: %u bytes inside, ML_IN_MAX %u; a frame of %u, the USB takes 640 (usb.c)", w - 2u, (uint32_t)ML_IN_MAX, w);
        req(fr, w); CHECK(ml_out[6] == 0 && pieces[6].n == 256u && pieces[6].frag[0] == 256u && pieces[6].frag[255] == 511u && !strcmp(names[6], "LONG"), "PIECE 7: 256 places");
        w = req(P, sizeof P);
        CHECK(ml_out[6] == 0 && (ml_out[19] | ml_out[20] << 7) == 256u && (ml_out[21] | ml_out[22] << 7) == 256u &&
              (ml_out[21 + 2 * 255] | ml_out[22 + 2 * 255] << 7) == 511u && w == 22u + 2u * 256u && w <= sizeof ml_out, "GET PIECE 7 (%u bytes)", w);
        w = piece_frame(fr, 6, 257, 0);
        req(fr, w); CHECK(ml_out[6] == 1 && pieces[6].n == 256u, "257 places: rc %u", ml_out[6]);
    }
    /* ---- the pool full: a fragment that does not fit is refused (rc 2), its slot as it was; one made shorter, or
     * emptied, gives its notes back; the slots after it keep theirs */
    {
        uint32_t used0 = inc_pool_used, s = 200, before;
        while (inc_pool_used + 32u <= INC_POOL) { w = frag_frame(fr, s++, 96, 32, 48); req(fr, w); CHECK(ml_out[7] == 0 && ml_out[8] == 32, "U%u: rc %u", s, ml_out[7]); }
        before = applied_frags;
        w = frag_frame(fr, s, 96, 32, 48);
        req(fr, w);
        CHECK(ml_out[7] == 2 && ml_out[8] == 0 && (uint32_t)(ml_out[5] | ml_out[6] << 7) == s && applied_frags == before && !inc_ulen(s), "pool full: U%u rc %u", s + 1u, ml_out[7]);
        CHECK(INC_POOL - inc_pool_used < 32u - (INCS_FRAG_EV[1] - INCS_FRAG_EV[0]), "the pool: %u free", INC_POOL - inc_pool_used);
        w = frag_frame(fr, 0, 96, 32, 60);      /* U1 (In C #1) to 32 notes: more than is free */
        req(fr, w);
        CHECK(ml_out[7] == 2 && same_as_score(0), "U1 grown: rc %u, or changed", ml_out[7]);
        w = frag_frame(fr, 200, 96, 4, 48);     /* U201 shorter: 28 notes back */
        req(fr, w); CHECK(ml_out[7] == 0 && ml_out[8] == 4, "U201 shorter: rc %u", ml_out[7]);
        w = frag_frame(fr, s, 96, 20, 50);      /* now it fits */
        req(fr, w); CHECK(ml_out[7] == 0 && ml_out[8] == 20 && inc_ulen(s) == 96u, "after room was made: U%u rc %u", s + 1u, ml_out[7]);
        for (k = 1; k < INCS_N; k++) CHECK(same_as_score(k), "U%u is not In C's #%u after the pool moved", k + 1u, k + 1u);
        inc_uget(201, &u); CHECK(u.n == 32 && u.ev[31].note == 48 + 31 % 12 && u.ev[31].start == 31, "U202 after the pool moved");
        for (k = 200; k <= s; k++) { w = frag_frame(fr, k, 0, 0, 0); req(fr, w); CHECK(ml_out[7] == 0 && !inc_ulen(k), "U%u emptied", k + 1u); }
        CHECK(inc_pool_used == used0, "the pool after emptying: %u (was %u)", inc_pool_used, used0);
        for (k = 0; k < INCS_N; k++) CHECK(same_as_score(k), "U%u is not In C's #%u at the end", k + 1u, k + 1u);
    }
    /* ---- an empty slot (len 0), SAVE */
    {
        static const uint8_t EMPTY[] = {0xF0, 0x7D, 'M', 'N', 1, 99, 0, 0, 0, 0, 0xF7}, SV[] = {0xF0, 0x7D, 'M', 'N', 5, 0xF7};
        req(EMPTY, sizeof EMPTY);
        inc_uget(99, &u);
        CHECK(ml_out[7] == 0 && u.len == 0 && u.n == 0 && !inc_ulen(99), "len 0: the slot empty");
        playing_now = 1;
        w = req(SV, sizeof SV);
        CHECK(w == 8u && ml_out[5] == 1 && ml_out[6] == 1 && saved_asked == 2u, "SAVE: unsaved, playing");
    }
    printf(fails ? "ml_link_test: %d FAILED\n" : "ml_link_test: all passed\n", fails);
    return fails != 0;
}
