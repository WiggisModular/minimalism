/* SPDX-License-Identifier: GPL-3.0-only */
/* A MIDI file chopped into fragments, as the web app does it (web/minimalism.html, <script id="core">: parseMidi,
 * voices, voiceNotes, mono, autoCuts, fragments; tests/chop_test.mjs holds the two against each other). No platform
 * calls, no libc. Include after inc_engine.h.
 *
 *   ch_scan(file, bytes)                   the voices (a track's channel each), the tempo, the bar; 0, or -1 (not a
 *                                          beat-based MIDI file)
 *   ch_read(file, bytes, v, grid, tr, m)   voice v's notes on the engine's clock, on the grid, one at a time
 *   ch_auto(mode)                          the cuts anew (CH_MODE_NAME)
 *   ch_toggle(t)                           a cut at tick t on / off
 *   ch_fragments()                         the fragments between the cuts; ch_get(i, &u): one as the pool takes it */
#pragma once
#include <stdint.h>

#define CH_NVOICE 48
#define CH_NNOTE 6000
#define CH_NCUT 1024
#define CH_NFRAG 600
#define CH_NOPEN 256
#define CH_MAXTICK (INC_PPQN * 4u * 4000u)          /* (a file longer than this is cut off) */

typedef struct { uint16_t track; uint8_t ch, lo, hi; uint32_t count; char name[16]; } ch_voice_t;
typedef struct { uint32_t start, end, seq; uint8_t note, vel; } ch_note_t;
typedef struct { uint32_t at, first; uint16_t len; uint8_t n; } ch_frag_t;

static ch_voice_t ch_voice[CH_NVOICE];
static int ch_nvoice;
static ch_note_t ch_note[CH_NNOTE];
static uint32_t ch_nnote, ch_cut[CH_NCUT], ch_ncut, ch_total, ch_bar, ch_bpm, ch_div;
static ch_frag_t ch_frag[CH_NFRAG];
static uint32_t ch_nfrag;
static int ch_truncated;                            /* notes, cuts or fragments left out */

static const char *const CH_MODE_NAME[] = {"1 BEAT", "2 BEATS", "1 BAR", "2 BARS", "4 BARS", "8 BARS",
                                           "REST 1/16", "REST 1/8", "REST 1/4", "REST 1/2"};
#define CH_NMODE 10
#define CH_MODE_DEF 2
static const uint8_t CH_GRID[] = {6, 3, 4, 12, 1};
static const char *const CH_GRID_NAME[] = {"1/16", "1/32", "1/16T", "1/8", "OFF"};
#define CH_NGRID 5
enum { CH_TOP, CH_BOTTOM, CH_FIRST };
static const char *const CH_MONO_NAME[] = {"TOP", "BOTTOM", "FIRST"};

/* ---- the file */
typedef struct { const uint8_t *d; uint32_t p, end; } ch_rd;
static uint32_t ch_u8(ch_rd *r) { return r->p < r->end ? r->d[r->p++] : (r->p++, 0u); }
static uint32_t ch_u16(ch_rd *r) { uint32_t h = ch_u8(r); return h << 8 | ch_u8(r); }
static uint32_t ch_u32(ch_rd *r) { uint32_t h = ch_u16(r); return h << 16 | ch_u16(r); }
static uint32_t ch_vlq(ch_rd *r)
{
    uint32_t v = 0, b, i = 0;
    do { b = ch_u8(r); v = v << 7 | (b & 0x7Fu); } while ((b & 0x80u) && ++i < 4u);
    return v;
}
static struct { uint32_t tick; uint16_t key; uint8_t vel; } ch_open[CH_NOPEN];
static uint32_t ch_nopen;

static void ch_push(uint32_t start, uint32_t end, uint32_t note, uint32_t vel)
{
    ch_note_t *n;
    if (ch_nnote >= CH_NNOTE) { ch_truncated = 1; return; }
    n = &ch_note[ch_nnote];
    n->start = start; n->end = end > start ? end : start + 1u; n->seq = ch_nnote;
    n->note = (uint8_t)note; n->vel = (uint8_t)vel;
    ch_nnote++;
}
/* every track once. want < 0: the voices, tempo and bar; else the notes of ch_voice[want] (in file ticks) */
static int ch_walk(const uint8_t *d, uint32_t size, int want)
{
    ch_rd r = {d, 0, size};
    uint32_t hlen, ntrk, t, tempo_at = ~0u, sig_at = ~0u, num = 4, den = 4;
    if (size < 14u || d[0] != 'M' || d[1] != 'T' || d[2] != 'h' || d[3] != 'd') return -1;
    r.p = 4; hlen = ch_u32(&r);
    ch_u16(&r); ntrk = ch_u16(&r); ch_div = ch_u16(&r);
    if (!ch_div || (ch_div & 0x8000u) || hlen > size) return -1;
    r.p = 8u + hlen;
    if (want < 0) { ch_nvoice = 0; ch_bpm = 120; }
    for (t = 0; t < ntrk && r.p + 8u <= size; t++) {
        const uint8_t *id = d + r.p;
        uint32_t len, end, tick = 0, run = 0, i, c;
        uint32_t count[16];
        uint8_t lo[16], hi[16];
        char name[16];
        ch_rd e;
        r.p += 4u; len = ch_u32(&r);
        end = len > size - r.p ? size : r.p + len;
        if (id[0] != 'M' || id[1] != 'T' || id[2] != 'r' || id[3] != 'k') { r.p = end; t--; continue; }
        e.d = d; e.p = r.p; e.end = end; r.p = end;
        for (c = 0; c < 16u; c++) { count[c] = 0; lo[c] = 127; hi[c] = 0; }
        name[0] = 0; ch_nopen = 0;
        while (e.p < end) {
            uint32_t st, a, b, hi4, ch;
            tick += ch_vlq(&e);
            if (tick > CH_MAXTICK / INC_PPQN * ch_div) tick = CH_MAXTICK / INC_PPQN * ch_div;
            if (e.p >= end) break;
            st = d[e.p];
            if (st & 0x80u) e.p++; else st = run;
            if (st == 0xFFu) {
                uint32_t type = ch_u8(&e), n = ch_vlq(&e);
                if (n > end - (e.p < end ? e.p : end)) break;
                if (type == 0x03u && !name[0]) {
                    for (i = 0; i < n && i < 15u; i++) { uint8_t x = d[e.p + i]; name[i] = x >= 32u && x < 127u ? (char)x : ' '; }
                    name[i] = 0;
                } else if (type == 0x51u && n == 3u && want < 0 && tick < tempo_at) {
                    uint32_t us = (uint32_t)d[e.p] << 16 | (uint32_t)d[e.p + 1u] << 8 | d[e.p + 2u];
                    if (us) { tempo_at = tick; ch_bpm = (60000000u + us / 2u) / us; }
                } else if (type == 0x58u && n >= 2u && want < 0 && tick < sig_at) {
                    sig_at = tick; num = d[e.p]; den = 1u << (d[e.p + 1u] & 7u);
                }
                e.p += n;
                if (type == 0x2Fu) break;
                continue;
            }
            if (st == 0xF0u || st == 0xF7u) { uint32_t n = ch_vlq(&e); e.p += n; continue; }
            if (!(st & 0x80u)) return -1;
            run = st; ch = st & 15u; hi4 = st & 0xF0u;
            a = ch_u8(&e) & 127u;
            b = (hi4 == 0xC0u || hi4 == 0xD0u) ? 0u : ch_u8(&e) & 127u;
            if (hi4 == 0x90u && b) {
                count[ch]++;
                if (a < lo[ch]) lo[ch] = (uint8_t)a;
                if (a > hi[ch]) hi[ch] = (uint8_t)a;
                if (want >= 0 && ch_voice[want].track == t && ch_voice[want].ch == ch) {
                    if (ch_nopen < CH_NOPEN) { ch_open[ch_nopen].tick = tick; ch_open[ch_nopen].key = (uint16_t)a; ch_open[ch_nopen].vel = (uint8_t)b; ch_nopen++; }
                    else ch_truncated = 1;
                }
            } else if ((hi4 == 0x80u || hi4 == 0x90u) && want >= 0 && ch_voice[want].track == t && ch_voice[want].ch == ch) {
                for (i = 0; i < ch_nopen; i++)
                    if (ch_open[i].key == a) {                  /* (the earliest one still open) */
                        ch_push(ch_open[i].tick, tick, a, ch_open[i].vel);
                        for (ch_nopen--; i < ch_nopen; i++) ch_open[i] = ch_open[i + 1u];
                        break;
                    }
            }
        }
        for (i = 0; i < ch_nopen; i++) ch_push(ch_open[i].tick, tick, ch_open[i].key, ch_open[i].vel);
        if (want < 0)
            for (c = 0; c < 16u && ch_nvoice < CH_NVOICE; c++)
                if (count[c]) {
                    ch_voice_t *v = &ch_voice[ch_nvoice++];
                    v->track = (uint16_t)t; v->ch = (uint8_t)c; v->lo = lo[c]; v->hi = hi[c]; v->count = count[c];
                    for (i = 0; i < 16u; i++) v->name[i] = name[i];
                    v->name[15] = 0;
                }
    }
    if (want < 0) {
        ch_bar = num && den ? (num * 4u * INC_PPQN + den / 2u) / den : 4u * INC_PPQN;
        if (ch_bar < 6u) ch_bar = 6u;
    }
    return 0;
}
static int ch_scan(const uint8_t *d, uint32_t size) { ch_truncated = 0; ch_nnote = 0; return ch_walk(d, size, -1); }

static int ch_before(const ch_note_t *a, const ch_note_t *b)    /* by start, the higher first, then as they ended */
{
    if (a->start != b->start) return a->start < b->start;
    if (a->note != b->note) return a->note > b->note;
    return a->seq < b->seq;
}
static uint32_t ch_quant(uint32_t t, uint32_t grid)             /* file ticks -> engine ticks, on the grid */
{
    uint64_t den = (uint64_t)ch_div * grid;
    return (uint32_t)(((uint64_t)t * INC_PPQN * 2u + den) / (2u * den)) * grid;
}
static void ch_read(const uint8_t *d, uint32_t size, int v, uint32_t grid, int transpose, int mono)
{
    uint32_t i, j, gap, out = 0;
    ch_nnote = 0; ch_truncated = 0;
    if (v < 0 || v >= ch_nvoice || ch_walk(d, size, v)) return;
    for (gap = ch_nnote / 2u; gap; gap = gap == 2u ? 1u : gap * 5u / 11u)     /* (shell sort) */
        for (i = gap; i < ch_nnote; i++) {
            ch_note_t n = ch_note[i];
            for (j = i; j >= gap && ch_before(&n, &ch_note[j - gap]); j -= gap) ch_note[j] = ch_note[j - gap];
            ch_note[j] = n;
        }
    for (i = 0; i < ch_nnote; i++) {                            /* on the grid; of those starting together, one */
        ch_note_t n = ch_note[i];
        uint32_t s = ch_quant(n.start, grid), e = ch_quant(n.end, grid);
        int nt = (int)n.note + transpose;
        n.start = s; n.end = s + (e > s + grid ? e - s : grid);
        n.note = (uint8_t)(nt < 0 ? 0 : nt > 127 ? 127 : nt);
        if (!n.vel) n.vel = 1;
        if (out && ch_note[out - 1u].start == s) {
            ch_note_t *k = &ch_note[out - 1u];
            if ((mono == CH_TOP && n.note > k->note) || (mono == CH_BOTTOM && n.note < k->note)) *k = n;
        } else ch_note[out++] = n;
    }
    ch_nnote = out;
    for (i = 0; i + 1u < ch_nnote; i++)                         /* each ends where the next begins */
        if (ch_note[i].end > ch_note[i + 1u].start) ch_note[i].end = ch_note[i + 1u].start;
    j = 0;
    for (i = 0; i < ch_nnote; i++) if (ch_note[i].end > j) j = ch_note[i].end;
    ch_total = (j + ch_bar - 1u) / ch_bar * ch_bar;
    if (ch_total < ch_bar) ch_total = ch_bar;
}

/* ---- the cuts: sorted, inside (0, ch_total), each once */
static void ch_cut_at(uint32_t t)               /* on (kept if it is there) */
{
    uint32_t i, j;
    if (!t || t >= ch_total) return;
    for (i = ch_ncut; i && ch_cut[i - 1u] > t; i--) {}
    if (i && ch_cut[i - 1u] == t) return;
    if (ch_ncut >= CH_NCUT) { ch_truncated = 1; return; }
    for (j = ch_ncut; j > i; j--) ch_cut[j] = ch_cut[j - 1u];
    ch_cut[i] = t;
    ch_ncut++;
}
static void ch_toggle(uint32_t t)
{
    uint32_t i;
    for (i = 0; i < ch_ncut; i++)
        if (ch_cut[i] == t) {
            for (ch_ncut--; i < ch_ncut; i++) ch_cut[i] = ch_cut[i + 1u];
            return;
        }
    ch_cut_at(t);
}
static void ch_auto(int mode)
{
    uint32_t i, c, len, gap;
    ch_ncut = 0;
    if (mode >= 6) {                            /* before each phrase after a rest of at least gap ticks */
        static const uint8_t GAP[4] = {6, 12, 24, 48};
        gap = GAP[(mode - 6) & 3];
        for (i = 1; i < ch_nnote; i++) {
            uint32_t prev = ch_note[i - 1u].end;
            if (ch_note[i].start >= prev + gap) {
                c = ch_note[i].start / INC_PPQN * INC_PPQN;          /* (on the beat before, if the rest allows) */
                if (c < prev) c = ch_note[i].start;
                ch_cut_at(c);
            }
        }
        if (ch_nnote && ch_note[0].start) ch_cut_at(ch_note[0].start / INC_PPQN * INC_PPQN);
    } else {
        len = mode == 0 ? INC_PPQN : mode == 1 ? 2u * INC_PPQN : ch_bar << (mode - 2);
        if (len > INC_ULEN) len = INC_ULEN;
        for (c = len; c < ch_total; c += len) ch_cut_at(c);
    }
}

/* ---- the fragments */
static void ch_get(uint32_t f, inc_ufrag_t *u)
{
    const ch_frag_t *q = &ch_frag[f];
    uint32_t i, end = q->at + q->len;
    for (i = 0; i < sizeof *u; i++) ((uint8_t *)u)[i] = 0;
    u->len = q->len; u->n = q->n;
    for (i = 0; i < q->n; i++) {
        const ch_note_t *n = &ch_note[q->first + i];
        uint32_t stop = n->end < end ? n->end : end, dur = stop > n->start ? stop - n->start : 1u;
        u->ev[i].note = n->note; u->ev[i].vel = n->vel;
        u->ev[i].start = (uint16_t)(n->start - q->at);
        u->ev[i].dur = (uint16_t)(dur > INC_ULEN ? INC_ULEN : dur);
    }
}
static int ch_same(uint32_t a, uint32_t b)
{
    static inc_ufrag_t x, y;
    uint32_t i;
    if (ch_frag[a].len != ch_frag[b].len || ch_frag[a].n != ch_frag[b].n) return 0;
    ch_get(a, &x); ch_get(b, &y);
    for (i = 0; i < x.n; i++)
        if (x.ev[i].note != y.ev[i].note || x.ev[i].vel != y.ev[i].vel || x.ev[i].start != y.ev[i].start || x.ev[i].dur != y.ev[i].dur) return 0;
    return 1;
}
/* the fragments between the cuts, each with the notes that start in it; one longer than 8 bars or with more than
 * INC_UEV notes is cut again. Empty ones are left out, a repeat of the one before merged. */
static void ch_fragments(void)
{
    uint32_t c, a = 0, k = 0;
    ch_nfrag = 0;
    for (c = 0; c <= ch_ncut; c++) {
        uint32_t b = c < ch_ncut ? ch_cut[c] : ch_total;
        while (a < b) {
            uint32_t e = b - a > INC_ULEN ? a + INC_ULEN : b, n = 0;
            while (k + n < ch_nnote && ch_note[k + n].start < e && n <= INC_UEV) n++;
            if (n > INC_UEV) { n = INC_UEV; e = ch_note[k + n].start; }
            if (n) {
                if (ch_nfrag >= CH_NFRAG) { ch_truncated = 1; return; }
                ch_frag[ch_nfrag].at = a; ch_frag[ch_nfrag].len = (uint16_t)(e - a);
                ch_frag[ch_nfrag].first = k; ch_frag[ch_nfrag].n = (uint8_t)n;
                if (!ch_nfrag || !ch_same(ch_nfrag - 1u, ch_nfrag)) ch_nfrag++;
            }
            k += n;
            a = e;
        }
    }
}
