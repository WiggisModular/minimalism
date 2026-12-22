/* SPDX-License-Identifier: GPL-3.0-only */
/* The web app's link (firmware/src/ml_link.h) on a computer: the frames the web app makes (build/host/in_c.syx, from
 * tests/web_test.mjs) go through the firmware's own decoder, and In C arrives in U1..U53 exactly as tools/inc_score.py
 * reads the score (build/gen/inc_score.h); PIECE 2 is IN C. Then HELLO, GET, the ranges, malformed frames, a
 * fragment that overlaps itself, SAVE.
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
static void ml_apply_frag(uint32_t slot, const inc_ufrag_t *u) { inc_user[slot] = *u; applied_frags++; unsaved_now = 1; }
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

int main(int argc, char **argv)
{
    static uint8_t syx[65536];
    uint32_t n = 0, i, k, frames = 0, w;
    FILE *f = fopen(argc > 1 ? argv[1] : "build/host/in_c.syx", "rb");
    if (!f) { perror("in_c.syx (node tests/web_test.mjs first)"); return 1; }
    n = (uint32_t)fread(syx, 1, sizeof syx, f);
    fclose(f);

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
    for (k = 0; k < INCS_N; k++) {
        const inc_ufrag_t *u = &inc_user[k];
        uint32_t a = INCS_FRAG_EV[k], b = INCS_FRAG_EV[k + 1u];
        CHECK(u->len == INCS_LEN[k] && u->n == b - a, "U%u: len %u n %u, the score: %u %u", k + 1u, u->len, u->n, INCS_LEN[k], b - a);
        for (i = 0; i < u->n && a + i < b; i++)
            CHECK(u->ev[i].note == INCS_EV[a + i].note && u->ev[i].vel == INCS_EV[a + i].vel && u->ev[i].start == INCS_EV[a + i].start &&
                  u->ev[i].dur == INCS_EV[a + i].dur, "U%u note %u differs", k + 1u, i + 1u);
    }
    CHECK(pieces[1].n == 53u && pieces[1].voices == 16u && !strcmp(names[1], "IN C") && last_flags == 1u, "PIECE 2: %u, %u voices, '%s', flags %u", pieces[1].n, pieces[1].voices, names[1], last_flags);
    for (i = 0; i < 53u; i++) CHECK(pieces[1].frag[i] == i, "PIECE 2 place %u: U%u", i + 1u, pieces[1].frag[i] + 1u);

    /* ---- HELLO: the slots in use, the pieces */
    {
        static const uint8_t H[] = {0xF0, 0x7D, 'M', 'N', 0, 0xF7};
        w = req(H, sizeof H);
        CHECK(ml_out[5] == 1 && (ml_out[6] | ml_out[7] << 7) == 128u && ml_out[8] == 8 && ml_out[9] == 32 &&
              (ml_out[10] | ml_out[11] << 7) == 768u && ml_out[12] == 24 && ml_out[13] == 1 && ml_out[15] == 2, "HELLO head");
        CHECK(ml_out[16] == 0x7F && ml_out[16 + 7] == 0x0F && ml_out[16 + 8] == 0, "HELLO: U1..U53 in use (%02x .. %02x %02x)", ml_out[16], ml_out[23], ml_out[24]);
        k = 16u + 19u;                          /* the pieces: 13 bytes each */
        CHECK(ml_out[k + 13u] == 53 && ml_out[k + 14u] == 16 && !memcmp(ml_out + k + 15u, "IN C", 4), "HELLO: PIECE 2");
        CHECK(!memcmp(ml_out + k + 8u * 13u, "MINIMALISM test", 15) && ml_out[w - 2u] == 0 && w < sizeof ml_out, "HELLO: the version (%u bytes)", w);
    }
    /* ---- GET FRAGMENT, GET PIECE: what went in comes out */
    {
        static const uint8_t G[] = {0xF0, 0x7D, 'M', 'N', 2, 34, 0, 0xF7}, P[] = {0xF0, 0x7D, 'M', 'N', 4, 1, 0xF7};
        w = req(G, sizeof G);
        CHECK(ml_out[5] == 34 && ml_out[7] == 0 && (ml_out[8] | ml_out[9] << 7) == 768u && ml_out[10] == 25 && w == 12u + 25u * 6u, "GET U35 (%u bytes)", w);
        CHECK(w <= sizeof ml_out, "GET: the reply fits");
        w = req(P, sizeof P);
        CHECK(ml_out[5] == 1 && ml_out[6] == 0 && ml_out[7] == 16 && !memcmp(ml_out + 8, "IN C", 4) && ml_out[19] == 53 && ml_out[20 + 52] == 52, "GET PIECE 2");
    }
    /* ---- out of range, malformed, not ours */
    {
        static const uint8_t BAD_SLOT[] = {0xF0, 0x7D, 'M', 'N', 1, 0, 1, 12, 0, 0, 0xF7};   /* slot 128 */
        static const uint8_t SHORT[] = {0xF0, 0x7D, 'M', 'N', 1, 3, 0, 12, 0, 1, 60, 100, 0xF7};   /* 1 note, 2 bytes of 6 */
        static const uint8_t TOO_LONG[] = {0xF0, 0x7D, 'M', 'N', 1, 3, 0, 1, 7, 0, 0xF7};   /* 897 ticks */
        static const uint8_t BAD_PIECE[] = {0xF0, 0x7D, 'M', 'N', 3, 8, 0, 16, 0,0,0,0,0,0,0,0,0,0,0, 0, 0xF7};
        static const uint8_t BAD_VOICES[] = {0xF0, 0x7D, 'M', 'N', 3, 0, 0, 0, 0,0,0,0,0,0,0,0,0,0,0, 0, 0xF7};
        static const uint8_t BAD_ID[] = {0xF0, 0x7D, 'M', 'N', 3, 0, 0, 4, 0,0,0,0,0,0,0,0,0,0,0, 1, 0x7F, 0xF7};   /* fine: U128 */
        static const uint8_t OTHER[] = {0xF0, 0x7D, 'D', 'Y', 0, 0xF7}, UNKNOWN[] = {0xF0, 0x7D, 'M', 'N', 9, 0xF7};
        uint32_t before = applied_frags;
        req(BAD_SLOT, sizeof BAD_SLOT); CHECK(ml_out[7] == 1, "slot 128: rc %u", ml_out[7]);
        req(SHORT, sizeof SHORT); CHECK(ml_out[7] == 1, "short frame: rc %u", ml_out[7]);
        req(TOO_LONG, sizeof TOO_LONG); CHECK(ml_out[7] == 1, "897 ticks: rc %u", ml_out[7]);
        CHECK(applied_frags == before, "a refused fragment was applied");
        req(BAD_PIECE, sizeof BAD_PIECE); CHECK(ml_out[6] == 1, "PIECE 9: rc %u", ml_out[6]);
        req(BAD_VOICES, sizeof BAD_VOICES); CHECK(ml_out[6] == 1, "0 voices: rc %u", ml_out[6]);
        req(BAD_ID, sizeof BAD_ID); CHECK(ml_out[6] == 0 && pieces[0].n == 1 && pieces[0].frag[0] == 127 && names[0][0] == 0 && last_flags == 0, "U128 in PIECE 1, no name, not played");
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
        CHECK(inc_user[99].n == 2 && inc_user[99].ev[1].note == 67 && inc_user[99].ev[1].dur == 24 && inc_user[99].ev[1].vel == 100, "overlaps: U100");
    }
    /* ---- an empty slot (len 0), SAVE */
    {
        static const uint8_t EMPTY[] = {0xF0, 0x7D, 'M', 'N', 1, 99, 0, 0, 0, 0, 0xF7}, SV[] = {0xF0, 0x7D, 'M', 'N', 5, 0xF7};
        req(EMPTY, sizeof EMPTY);
        CHECK(ml_out[7] == 0 && inc_user[99].len == 0 && inc_user[99].n == 0, "len 0: the slot empty");
        playing_now = 1;
        w = req(SV, sizeof SV);
        CHECK(w == 8u && ml_out[5] == 1 && ml_out[6] == 1 && saved_asked == 2u, "SAVE: unsaved, playing");
    }
    printf(fails ? "ml_link_test: %d FAILED\n" : "ml_link_test: all passed\n", fails);
    return fails != 0;
}
