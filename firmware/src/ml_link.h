/* SPDX-License-Identifier: GPL-3.0-only */
/* MINIMALISM's link to its web app (web/minimalism.html): the page puts fragments into the user slots and pieces into
 * PIECE 1..8 over USB-MIDI SysEx, while the FM-1 plays; what it puts is kept like an edit saved on the FM-1 (to flash
 * 2 s after the last change, once stopped and quiet). This is how In C, which is not in the firmware, gets onto it,
 * and any MIDI file the page chops.
 *
 * F0 7D 4D 4E cmd ... F7 (7D = non-commercial, "MN" = MINIMALISM; every request gets one reply with the same cmd).
 * Numbers above 127 go as two 7-bit bytes, low first (lo hi). rc: 0 ok, 1 out of range or malformed, 2 no room (the
 * notes of all the slots share one pool: a fragment that does not fit leaves its slot as it was).
 *   0 HELLO                       -> 0, protocol (2), slots(2), pieces, notes a fragment, ticks a fragment(2), ticks a
 *                                    quarter, unsaved (1: not in flash yet), playing, the piece now (1..), the pool's
 *                                    notes(2), those in use(2), places a piece(2), the slots in use (a bit each, 7 a
 *                                    byte, slot 0 in bit 0 of the first), per piece: its fragments(2), its voices, its
 *                                    name (11 bytes, 0 padded), then APP_NAME " " APP_VER, 0
 *   1 PUT FRAGMENT slot(2) len(2) n, n x (note, vel, start(2), dur(2))
 *                                 -> 1, slot(2), rc, notes kept (a fragment plays one note at a time: one that
 *                                    starts under another is left out, as on the FM-1); len 0 empties the slot
 *   2 GET FRAGMENT slot(2)        -> 2, slot(2), rc, len(2), n, n x (note, vel, start(2), dur(2))
 *   3 PUT PIECE k flags voices name(11) n(2), n x slot(2)
 *                                 -> 3, k, rc (k 0..7 = PIECE 1..8; flags bit 0: play it now, from the top; the piece
 *                                    playing now takes the new list at once in any case)
 *   4 GET PIECE k                 -> 4, k, rc, voices, name(11), n(2), n x slot(2)
 *   5 SAVE                        -> 5, unsaved, playing (to flash as soon as the FM-1 is stopped and quiet)
 *
 * Use: include it after inc_engine.h, with these defined first (the app's; tests/ml_link_test.c has its own):
 *   static int ml_apply_frag(uint32_t slot, const inc_ufrag_t *u)                  a fragment checked, to slot (0, or
 *                                                                                  -1: no room)
 *   static void ml_apply_piece(uint32_t k, const inc_piece_t *q, const char *name, uint32_t flags)
 *   static void ml_get_piece(uint32_t k, inc_piece_t *q, char *name)               (name: 12 bytes)
 *   static void ml_apply_save(void)
 *   static void ml_state(uint32_t *unsaved, uint32_t *playing, uint32_t *piece)
 *   static void ml_check(inc_ufrag_t *u)                                           the app's own check
 * then call ml_poll() each main-loop pass (after mirror_poll, before platform_poll). */
#pragma once
#include <stdint.h>

#define ML_HDR0 0x7Du
#define ML_HDR1 'M'
#define ML_HDR2 'N'
#define ML_PROTO 2u
#define ML_NPIECE 8u
#define ML_NAME 11u
enum { ML_HELLO, ML_PUT_FRAG, ML_GET_FRAG, ML_PUT_PIECE, ML_GET_PIECE, ML_SAVE };

#define ML_OUT_MAX (5u + 2u + ML_NAME + 2u + 2u * INC_PMAX + 8u)   /* the longest reply: a piece (HELLO: ~250, a
                                                 * fragment ~210) */
#define ML_IN_MAX (7u + ML_NAME + 2u + 2u * INC_PMAX)   /* the longest request: a piece (7D 4D 4E cmd k flags
                                                 * voices, the name, n, the slots) */
_Static_assert(ML_IN_MAX <= 620u, "a piece fits a SysEx frame (usb.c: 640)");
static uint8_t ml_out[ML_OUT_MAX];

static uint32_t ml_u14(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 7; }
static uint32_t ml_put14(uint8_t *o, uint32_t v) { o[0] = v & 0x7Fu; o[1] = v >> 7 & 0x7Fu; return 2; }

static void ml_name_in(char *d, const uint8_t *p)   /* 11 bytes -> 12 (printable ASCII; the rest ends it) */
{
    uint32_t i, end = 0;
    for (i = 0; i < ML_NAME; i++) {
        uint8_t c = p[i];
        if (end || c < 0x20u || c > 0x7Eu) { end = 1; d[i] = 0; } else d[i] = (char)c;
    }
    d[ML_NAME] = 0;
}

/* one request (the bytes between F0 and F7, header included) -> the reply in ml_out (F0..F7), its length; 0: not ours */
static uint32_t ml_handle(const uint8_t *p, uint32_t n)
{
    static inc_ufrag_t u;
    static inc_piece_t q;
    char name[12];
    uint32_t w = 0, i, k;
    if (n < 4u || p[0] != ML_HDR0 || p[1] != ML_HDR1 || p[2] != ML_HDR2) return 0;
    ml_out[w++] = 0xF0; ml_out[w++] = ML_HDR0; ml_out[w++] = ML_HDR1; ml_out[w++] = ML_HDR2; ml_out[w++] = p[3];
    switch (p[3]) {
    case ML_HELLO: {
        static const char V[] = APP_NAME " " APP_VER;
        uint32_t unsaved, playing, piece, b;
        if (n != 4u) return 0;
        ml_state(&unsaved, &playing, &piece);
        ml_out[w++] = ML_PROTO;
        w += ml_put14(ml_out + w, INC_NUSER);
        ml_out[w++] = ML_NPIECE;
        ml_out[w++] = INC_UEV;
        w += ml_put14(ml_out + w, INC_ULEN);
        ml_out[w++] = INC_PPQN;
        ml_out[w++] = (uint8_t)(unsaved != 0u);
        ml_out[w++] = (uint8_t)(playing != 0u);
        ml_out[w++] = (uint8_t)(piece & 0x7Fu);
        w += ml_put14(ml_out + w, INC_POOL);
        w += ml_put14(ml_out + w, inc_pool_used);
        w += ml_put14(ml_out + w, INC_PMAX);
        for (i = 0; i < INC_NUSER; i += 7u) {
            for (b = 0, k = 0; k < 7u && i + k < INC_NUSER; k++) if (inc_ulen(i + k)) b |= 1u << k;
            ml_out[w++] = (uint8_t)b;
        }
        for (k = 0; k < ML_NPIECE; k++) {
            ml_get_piece(k, &q, name);
            w += ml_put14(ml_out + w, q.n > INC_PMAX ? 0u : q.n);
            ml_out[w++] = q.voices & 0x7Fu;
            for (i = 0; i < ML_NAME; i++) ml_out[w++] = (uint8_t)name[i] & 0x7Fu;
        }
        for (i = 0; V[i] && i < 24u; i++) ml_out[w++] = (uint8_t)V[i] & 0x7Fu;
        ml_out[w++] = 0;
        break;
    }
    case ML_PUT_FRAG: {
        uint32_t slot, cnt;
        if (n < 9u) return 0;
        slot = ml_u14(p + 4);
        cnt = p[8];
        w += ml_put14(ml_out + w, slot);
        if (slot >= INC_NUSER || cnt > INC_UEV || n != 9u + 6u * cnt || ml_u14(p + 6) > INC_ULEN) { ml_out[w++] = 1; ml_out[w++] = 0; break; }
        for (i = 0; i < sizeof u; i++) ((uint8_t *)&u)[i] = 0;
        u.len = (uint16_t)ml_u14(p + 6);
        u.n = (uint8_t)cnt;
        for (i = 0; i < cnt; i++) {
            const uint8_t *e = p + 9u + 6u * i;
            u.ev[i].note = e[0]; u.ev[i].vel = e[1];
            u.ev[i].start = (uint16_t)ml_u14(e + 2); u.ev[i].dur = (uint16_t)ml_u14(e + 4);
        }
        if (u.len && u.len < INC_EIGHTH) u.len = INC_EIGHTH;   /* (as SAVE on the FM-1 does) */
        ml_check(&u);
        if (ml_apply_frag(slot, &u)) { ml_out[w++] = 2; ml_out[w++] = 0; break; }
        ml_out[w++] = 0;
        ml_out[w++] = u.n;
        break;
    }
    case ML_GET_FRAG: {
        uint32_t slot;
        if (n != 6u) return 0;
        slot = ml_u14(p + 4);
        w += ml_put14(ml_out + w, slot);
        if (slot >= INC_NUSER) { ml_out[w++] = 1; break; }
        ml_out[w++] = 0;
        inc_uget(slot, &u);
        w += ml_put14(ml_out + w, u.len);
        k = u.n > INC_UEV ? INC_UEV : u.n;
        ml_out[w++] = (uint8_t)k;
        for (i = 0; i < k; i++) {
            const inc_ev_t *e = &u.ev[i];
            ml_out[w++] = e->note & 0x7Fu; ml_out[w++] = e->vel & 0x7Fu;
            w += ml_put14(ml_out + w, e->start);
            w += ml_put14(ml_out + w, e->dur);
        }
        break;
    }
    case ML_PUT_PIECE: {
        uint32_t cnt;
        if (n < 20u) return 0;
        k = p[4];
        ml_out[w++] = (uint8_t)k;
        cnt = ml_u14(p + 18);
        if (k >= ML_NPIECE || p[6] < 1u || p[6] > 16u || cnt > INC_PMAX || n != 20u + 2u * cnt) { ml_out[w++] = 1; break; }
        for (i = 0; i < cnt; i++) if (ml_u14(p + 20u + 2u * i) >= INC_NUSER) break;
        if (i < cnt) { ml_out[w++] = 1; break; }
        for (i = 0; i < sizeof q; i++) ((uint8_t *)&q)[i] = 0;
        q.voices = p[6];
        q.n = (uint16_t)cnt;
        for (i = 0; i < cnt; i++) q.frag[i] = (uint16_t)ml_u14(p + 20u + 2u * i);
        ml_name_in(name, p + 7);
        ml_apply_piece(k, &q, name, p[5]);
        ml_out[w++] = 0;
        break;
    }
    case ML_GET_PIECE:
        if (n != 5u) return 0;
        k = p[4];
        ml_out[w++] = (uint8_t)k;
        if (k >= ML_NPIECE) { ml_out[w++] = 1; break; }
        ml_get_piece(k, &q, name);
        ml_out[w++] = 0;
        ml_out[w++] = q.voices & 0x7Fu;
        for (i = 0; i < ML_NAME; i++) ml_out[w++] = (uint8_t)name[i] & 0x7Fu;
        k = q.n > INC_PMAX ? 0u : q.n;
        w += ml_put14(ml_out + w, k);
        for (i = 0; i < k; i++) w += ml_put14(ml_out + w, q.frag[i]);
        break;
    case ML_SAVE: {
        uint32_t unsaved, playing, piece;
        if (n != 4u) return 0;
        ml_apply_save();
        ml_state(&unsaved, &playing, &piece);
        ml_out[w++] = (uint8_t)(unsaved != 0u);
        ml_out[w++] = (uint8_t)(playing != 0u);
        break;
    }
    default:
        return 0;
    }
    ml_out[w++] = 0xF7;
    return w;
}

#ifndef ML_NO_POLL
static void ml_poll(void)                        /* every main-loop pass: a request of the web app, answered */
{
    const uint8_t *p;
    uint32_t n, w;
    if (ota_frame_get(&p, &n) && (w = ml_handle(p, n)) != 0) {
        ota_frame_done();
#ifndef DINGHY_HOST
        if (usb.config) ota_wire_send(ml_out, w);
#endif
    }
}
#endif
