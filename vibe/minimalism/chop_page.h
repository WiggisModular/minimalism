/* SPDX-License-Identifier: GPL-3.0-only */
/* The CHOP page (K5): a MIDI file from the host's media (the VIBE's card or a USB stick, a folder or file given to the
 * browser, a file dropped onto the plugin), one voice of it cut into fragments (chop.h), made into a PIECE. Two views:
 * the files, and the chosen voice as a piano roll with its cuts. Part of main.c (it uses its state). DATA stays the
 * ensembles'. Everything here runs in the control flow. */
#define PG_CHOP 4
#define MID_MAX (256 * 1024)
#define BR_MAX 96
#define BR_ROWS 7
#define ROLL_X 10
#define ROLL_Y 96
#define ROLL_W 460
#define ROLL_H 110

static void values(const char *const *lab, const char *const *val, const float *ring);
static void piece_load(int k);
static int save_pcs(void);
static int save_work(void);

static uint8_t mid[MID_MAX];
static uint32_t mid_len, mid_got;
static int mid_loading, mid_ok;
static char mid_path[VIBE_MEDIA_PATH], mid_name[40], load_path[VIBE_MEDIA_PATH];

/* the files */
static int br_view = 1, br_want = 1, br_n, br_sel, br_skip, br_fill, br_nsrc, br_can_add;
static char br_dir[VIBE_MEDIA_PATH];                /* "": the sources */
static struct { char key[64]; uint8_t kind; } br[BR_MAX];       /* kind 0 a source, 1 a folder, 2 a file */
static char br_label[BR_MAX][40];

/* the voice, the cuts, the target */
static int cp_voice, cp_mode = CH_MODE_DEF, cp_grid, cp_tr, cp_mono, cp_slot = 2, cp_hear, cp_was_running;
static uint32_t cp_cur;                             /* the cursor, a tick */

static void cp_text(char *d, const char *s, int max) { int i = 0; while (i < max - 1 && s[i]) { d[i] = s[i]; i++; } d[i] = 0; }
static int cp_is_mid(const char *s)
{
    int n = 0;
    while (s[n]) n++;
    if (n > 4 && s[n - 4] == '.' && (s[n - 3] | 32) == 'm' && (s[n - 2] | 32) == 'i' && (s[n - 1] | 32) == 'd') return 1;
    return n > 5 && s[n - 5] == '.' && (s[n - 4] | 32) == 'm' && (s[n - 3] | 32) == 'i' && (s[n - 2] | 32) == 'd' && (s[n - 1] | 32) == 'i';
}

/* ---- hearing the fragment at the cursor (the engine's audition, as the FM-1's piano roll has it) */
static void hear_stop(void)
{
    if (!cp_hear) return;
    cp_hear = 0;
    inc_audition = 0;
    run_ask((uint32_t)cp_was_running);
}
static int frag_at(uint32_t t)                      /* the fragment the tick is in, or -1 */
{
    uint32_t i;
    for (i = 0; i < ch_nfrag; i++) if (t >= ch_frag[i].at && t < ch_frag[i].at + ch_frag[i].len) return (int)i;
    return -1;
}
static void hear_load(void)                         /* (the cursor moved on while hearing) */
{
    static inc_ufrag_t u;
    int f = frag_at(cp_cur);
    if (f < 0) return;
    ch_get((uint32_t)f, &u);
    inc_edit = u;
}
static void hear(void)
{
    if (cp_hear) { hear_stop(); return; }
    if (frag_at(cp_cur) < 0) { say("NO NOTES HERE"); return; }
    hear_load();
    cp_was_running = (int)a_running;
    cp_hear = 1;
    inc_audition = INC_ID_EDIT + 1u;
    run_ask(1);
}

/* ---- the voice and its cuts */
static void cp_refrag(void) { ch_fragments(); if (cp_hear) hear_load(); }
static void cp_recut(void) { ch_auto(cp_mode); cp_refrag(); }
static void cp_reread(int recut)
{
    ch_read(mid, mid_len, cp_voice, CH_GRID[cp_grid], cp_tr, cp_mono);
    if (cp_cur >= ch_total) cp_cur = 0;
    if (recut) cp_recut();
    else { while (ch_ncut && ch_cut[ch_ncut - 1u] >= ch_total) ch_ncut--; cp_refrag(); }
}
static void cp_first(void) { cp_cur = ch_nfrag ? ch_frag[0].at : 0; }  /* (the voice may come in late) */
static int slot_free(void)                          /* the first empty PIECE, or the one being worked on */
{
    int i;
    for (i = 0; i < NPIECE; i++) if (!pcs.pc[i].n) return i + 1;
    return cur_piece;
}
static void mid_done(void)
{
    int v;
    mid_loading = 0;
    hear_stop();
    if (ch_scan(mid, mid_len) || !ch_nvoice) { mid_ok = 0; say("NOT A MIDI FILE WITH NOTES"); return; }
    mid_ok = 1;
    cp_voice = 0;
    for (v = 1; v < ch_nvoice; v++)                 /* (the busiest voice that is not the drums) */
        if ((ch_voice[cp_voice].ch == 9 && ch_voice[v].ch != 9) ||
            (ch_voice[v].ch != 9 && ch_voice[v].count > ch_voice[cp_voice].count)) cp_voice = v;
    cp_tr = 0; cp_cur = 0;
    cp_slot = slot_free();
    cp_reread(1);
    cp_first();
    br_view = 0;
}
static void mid_open(const char *path)
{
    const char *s = path, *p;
    hear_stop();
    cp_text(load_path, path, sizeof load_path);
    for (p = path; *p; p++) if (*p == '/') s = p + 1;
    cp_text(mid_name, s, sizeof mid_name);
    mid_len = mid_got = 0; mid_ok = 0; mid_loading = 1;
}

/* ---- the files: the sources, a folder's folders and .mid files */
static void br_go(void) { br_want = 1; br_fill = 1; br_skip = 0; br_n = 0; br_sel = 0; }
static void br_add(const char *key, int klen, const char *label, int llen, int kind)
{
    int i;
    if (br_n >= BR_MAX || klen >= (int)sizeof br[0].key) return;    /* (a longer name than that is left out) */
    for (i = 0; i < klen; i++) br[br_n].key[i] = key[i];
    br[br_n].key[klen] = 0;
    br[br_n].kind = (uint8_t)kind;
    for (i = 0; i < llen && i < (int)sizeof br_label[0] - 1; i++) br_label[br_n][i] = label[i];
    br_label[br_n][i] = 0;
    br_n++;
}
static void br_work(void)                           /* one step; "not yet": again at the next frame */
{
    static char buf[4096];
    char *p, *q;
    int r, lines = 0;
    if (!br_want) return;
    if (!br_dir[0]) {
        r = vibe_media_sources(buf, (int)sizeof buf - 1);
        br_want = 0; br_n = 0; br_nsrc = r < 0 ? -1 : 0;
        br_can_add = vibe_media_add(0) == 1;
        if (r < 0) return;
        buf[r] = 0;
        for (p = buf; *p; p = *q ? q + 1 : q) {     /* "<key>\t<flags>\t<label>" */
            char *t1, *t2;
            for (q = p; *q && *q != '\n'; q++) {}
            for (t1 = p; t1 < q && *t1 != '\t'; t1++) {}
            for (t2 = t1 + 1; t2 < q && *t2 != '\t'; t2++) {}
            if (t2 < q) { br_add(p, (int)(t1 - p), t2 + 1, (int)(q - t2 - 1), 0); br_nsrc++; }
        }
        if (br_can_add) br_add("", 0, "+ ADD A FOLDER", 14, 0);
        return;
    }
    if (br_fill) { br_fill = 0; br_n = 0; br_skip = 0; }
    r = vibe_media_list(br_dir, br_skip, buf, (int)sizeof buf - 1);
    if (r == VIBE_MEDIA_PENDING) return;
    if (r < 0) { br_dir[0] = 0; br_go(); say("THE FOLDER IS GONE"); return; }
    buf[r] = 0;
    for (p = buf; *p; p = *q ? q + 1 : q) {         /* "d\t\t<name>" or "f\t<bytes>\t<name>" */
        char *n;
        for (q = p; *q && *q != '\n'; q++) {}
        lines++;
        for (n = p + 2; n < q && *n != '\t'; n++) {}
        if (++n >= q) continue;
        { char nm[64]; int i, len = (int)(q - n);
          if (len >= (int)sizeof nm) continue;
          for (i = 0; i < len; i++) nm[i] = n[i];
          nm[len] = 0;
          if (*p == 'd' || cp_is_mid(nm)) br_add(nm, len, nm, len, *p == 'd' ? 1 : 2); }
    }
    br_skip += lines;
    if (!lines || br_n >= BR_MAX) br_want = 0;
}
static void br_up(void)
{
    int n = 0;
    while (br_dir[n]) n++;
    while (n > 0 && br_dir[n - 1] != '/') n--;
    br_dir[n > 0 ? n - 1 : 0] = 0;
    br_go();
}
static void br_open(void)
{
    static char path[VIBE_MEDIA_PATH];
    int n = 0, i;
    if (br_sel < 0 || br_sel >= br_n) return;
    if (!br_dir[0]) {
        if (!br[br_sel].key[0]) { if (vibe_media_add(1) != 1) say("CANNOT ADD A FOLDER"); return; }
        cp_text(br_dir, br[br_sel].key, sizeof br_dir);
        br_go();
        return;
    }
    for (i = 0; br_dir[i] && n < (int)sizeof path - 2; i++) path[n++] = br_dir[i];
    path[n++] = '/';
    cp_text(path + n, br[br_sel].key, (int)sizeof path - n);
    if (br[br_sel].kind == 1) { cp_text(br_dir, path, sizeof br_dir); br_go(); }
    else mid_open(path);
}
static void br_move(int d) { int s = br_sel + d; br_sel = s >= br_n ? br_n - 1 : s; if (br_sel < 0) br_sel = 0; }

static void mid_work(void)                          /* the file, a few blocks a call */
{
    int k;
    if (!mid_loading) return;
    for (k = 0; k < 8; k++) {
        int r;
        if (mid_got >= MID_MAX) { mid_loading = 0; say("FILE TOO BIG (256 KB)"); return; }
        r = vibe_media_read(load_path, mid_got, mid + mid_got, (int)(MID_MAX - mid_got));
        if (r == VIBE_MEDIA_PENDING) return;
        if (r < 0) { mid_loading = 0; say("THE FILE IS GONE"); return; }
        if (!r) { mid_len = mid_got; mid_done(); return; }
        mid_got += (uint32_t)r;
    }
}
static void cp_dropped(void)                        /* a file let go on the plugin's window */
{
    static char path[VIBE_MEDIA_PATH];
    while (vibe_media_dropped(path, (int)sizeof path, 0, 0, 0) == 1)
        if (cp_is_mid(path)) { mid_open(path); page = PG_CHOP; menu = 0; br_view = 0; }
}
static void cp_work(void) { br_work(); mid_work(); }
static void cp_media(const vibe_event *e)
{
    if (e->id == VIBE_MEDIA_EV_DROPPED) cp_dropped();
    else if (e->id == VIBE_MEDIA_EV_SOURCES) { br_dir[0] = 0; br_go(); }
    cp_work();
}
static void cp_enter(void) { if (!br_dir[0]) br_go(); if (!mid_ok && !mid_loading) br_view = 1; }

/* ---- the piece: the fragments into free slots of the pool, the list into PIECE cp_slot, both kept */
static void cp_make(void)
{
    static uint8_t used[INC_NUSER];                 /* slots other pieces (and the DEMO) hold */
    static uint16_t place[INC_PMAX], uniq[INC_PMAX], slot[INC_PMAX];
    static inc_ufrag_t u;
    uint32_t i, j, s, nu = 0, notes = 0, held = 0, nfree = 0;
    int k, bad;
    if (!mid_ok || !ch_nfrag) { say("NOTHING TO MAKE"); return; }
    if (ch_nfrag > INC_PMAX) { say("OVER 256: CUT LONGER"); return; }
    for (i = 0; i < ch_nfrag; i++) {                /* identical ones share a slot */
        for (j = 0; j < nu && !ch_same(uniq[j], i); j++) {}
        if (j == nu) { uniq[nu++] = (uint16_t)i; notes += ch_frag[i].n; }
        place[i] = (uint16_t)j;
    }
    for (s = 0; s < INC_NUSER; s++) used[s] = s < INC_NDEMO;
    for (k = 0; k < NPIECE; k++)
        if (k != cp_slot - 1)
            for (i = 0; i < pcs.pc[k].n; i++) if (pcs.pc[k].frag[i] < INC_NUSER) used[pcs.pc[k].frag[i]] = 1;
    for (s = 0; s < INC_NUSER; s++) if (used[s]) held += inc_store.n[s]; else nfree++;
    if (nu > nfree || held + notes > INC_POOL) { say("NO ROOM: CUT LESS"); return; }
    hear_stop();
    run_ask(0);
    for (i = 0; i < sizeof u; i++) ((uint8_t *)&u)[i] = 0;
    for (s = 0; s < INC_NUSER; s++) if (!used[s] && inc_ulen(s)) inc_uset(s, &u);   /* what no piece holds any more */
    for (i = 0, s = 0, bad = 0; i < nu; i++, s++) {
        while (used[s]) s++;
        ch_get(uniq[i], &u);
        inc_frag_check(&u);
        bad |= inc_uset(s, &u);
        slot[i] = (uint16_t)s;
    }
    k = cp_slot - 1;
    memset(&pcs.pc[k], 0, sizeof pcs.pc[k]);
    pcs.pc[k].voices = 16;
    pcs.pc[k].n = (uint16_t)ch_nfrag;
    for (i = 0; i < ch_nfrag; i++) pcs.pc[k].frag[i] = slot[place[i]];
    memset(pcs.pname[k], 0, sizeof pcs.pname[k]);
    for (i = 0; i < 11u && mid_name[i] && mid_name[i] != '.'; i++) {
        char c = mid_name[i];
        pcs.pname[k][i] = c >= 'a' && c <= 'z' ? (char)(c - 32) : c >= 32 && c < 127 ? c : '?';
    }
    pset(P_TEMPO, (float)ch_bpm);
    if (vibe_transport()->has) vibe_transport_ask_tempo((float)pi(P_TEMPO));
    piece_load(cp_slot);
    apply();
    bad |= save_pool();
    bad |= save_pcs();
    bad |= save_work();                             /* (a restart comes back to it) */
    say(bad ? "NOT KEPT (NO STORAGE)" : "PIECE MADE: PRESS PLAY");
    page = 0;
}

/* ---- the controls */
static void cp_move(int d)                          /* the cursor by d ticks */
{
    int t = (int)cp_cur + d, max = (int)ch_total - 6;
    int was = frag_at(cp_cur);
    cp_cur = (uint32_t)(t < 0 ? 0 : t > max ? max : t);
    if (cp_hear && frag_at(cp_cur) != was) hear_load();
}
static void cp_jump(int d)                          /* to the previous / next cut */
{
    uint32_t i;
    if (d > 0) {
        for (i = 0; i < ch_ncut && ch_cut[i] <= cp_cur; i++) {}
        if (i < ch_ncut) cp_move((int)ch_cut[i] - (int)cp_cur);
    } else {
        for (i = ch_ncut; i && ch_cut[i - 1u] >= cp_cur; i--) {}
        cp_move((i ? (int)ch_cut[i - 1u] : 0) - (int)cp_cur);
    }
}
static int cp_clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }
static void cp_knob(int enc, int d)                 /* encoders 1..4 */
{
    if (br_view) { if (enc == 0) br_move(d); return; }
    if (!mid_ok) return;
    if (enc == 0) { int v = cp_clamp(cp_voice + d, 0, ch_nvoice - 1); if (v != cp_voice) { hear_stop(); cp_voice = v; cp_reread(1); cp_first(); } }
    else if (enc == 1) { int m = cp_clamp(cp_mode + d, 0, CH_NMODE - 1); if (m != cp_mode) { cp_mode = m; cp_recut(); } }
    else if (enc == 2) cp_move(d * (int)INC_PPQN);
    else cp_slot = cp_clamp(cp_slot + d, 1, NPIECE);
}
static void cp_turn(int id, int d)                  /* A, B */
{
    if (br_view) { br_move(d); return; }
    if (!mid_ok) return;
    if (id == VE_A) cp_move(d * 6);
    else { int t = cp_clamp(cp_tr + d, -24, 24); if (t != cp_tr) { cp_tr = t; cp_reread(0); } }
}
static void cp_soft(int k)                          /* F1..F6 */
{
    if (br_view) {
        if (k == 0) br_open();
        else if (k == 1 && br_dir[0]) br_up();
        else if (k == 2) { if (vibe_media_add(1) != 1) say("CANNOT ADD A FOLDER"); }
        else if (k == 5 && mid_ok) br_view = 0;
        return;
    }
    if (k == 5) { hear_stop(); br_view = 1; if (!br_dir[0]) br_go(); return; }
    if (!mid_ok) return;
    switch (k) {
    case 0: ch_toggle(cp_cur); cp_refrag(); break;
    case 1: hear(); break;
    case 2: cp_grid = (cp_grid + 1) % CH_NGRID; cp_reread(0); say(CH_GRID_NAME[cp_grid]); break;
    case 3: cp_mono = (cp_mono + 1) % 3; cp_reread(0); say(CH_MONO_NAME[cp_mono]); break;
    case 4: cp_make(); break;
    }
}
static int cp_button(int id)                        /* 1: taken */
{
    if (id == VB_ENTER || id == VB_DATA_PUSH) { if (br_view) br_open(); else cp_soft(0); }
    else if (id == VB_LEFT) { if (br_view) { if (br_dir[0]) br_up(); } else cp_jump(-1); }
    else if (id == VB_RIGHT) { if (br_view) br_open(); else cp_jump(1); }
    else if (id == VB_OCT_DOWN || id == VB_OCT_UP) {
        int t = cp_clamp(cp_tr + (id == VB_OCT_UP ? 12 : -12), -24, 24);
        if (!br_view && mid_ok && t != cp_tr) { cp_tr = t; cp_reread(0); }
    } else return 0;
    return 1;
}
static uint32_t roll_first(void)                    /* the roll shows 4 bars: the page the cursor is on */
{
    uint32_t w = ch_bar * 4u;
    return cp_cur / w * w;
}
static void cp_touch(int x, int y)
{
    if (br_view) {
        int top = br_sel / BR_ROWS * BR_ROWS, i = top + (y - 92) / 19;
        if (y >= 92 && i >= top && i < top + BR_ROWS && i < br_n) { if (i == br_sel) br_open(); else br_sel = i; }
        return;
    }
    if (mid_ok && y >= ROLL_Y && y < ROLL_Y + ROLL_H && x >= ROLL_X && x < ROLL_X + ROLL_W) {
        uint32_t t = roll_first() + (uint32_t)(x - ROLL_X) * (ch_bar * 4u) / ROLL_W;
        t = (t + 3u) / 6u * 6u;                     /* (on a 16th) */
        if (t >= ch_total) return;
        if (t == cp_cur) { ch_toggle(t); cp_refrag(); }     /* tapped again: the cut */
        else cp_move((int)t - (int)cp_cur);
    }
}

/* ---- the display */
static const char *const CP_FILE_KEYS[6] = {"OPEN", "UP", "ADD", "", "", "BACK"};
static const char *const CP_ROLL_KEYS[6] = {"CUT", "HEAR", "GRID", "CHORD", "MAKE", "FILE"};

static void page_files(void)
{
    char b[64], *q;
    int i, top = br_sel / BR_ROWS * BR_ROWS;
    vg_text(br_dir[0] ? br_dir : "MIDI FILES: A choose, F1 open", 12, 74, VG_BOLD, FG, VG_LEFT);
    for (i = top; i < br_n && i < top + BR_ROWS; i++) {
        int y = 92 + (i - top) * 19;
        if (i == br_sel) vg_round(10, y, 460, 18, 4, 0x2C3346u);
        q = sp(b, br[i].kind == 1 ? "> " : "  ");
        sp(q, br_label[i]);
        vg_text(b, 18, y + 3, VG_SMALL, i == br_sel ? ACCENT : FG, VG_LEFT);
    }
    if (mid_loading) { q = su(sp(b, "READING  "), mid_got / 1024u); sp(q, " KB"); }
    else if (br_want) sp(b, "READING ...");
    else if (br_nsrc < 0) sp(b, "THIS HOST HAS NO FILES FOR A VIBE");
    else if (!br_dir[0] && !br_nsrc) sp(b, "NO FOLDER YET: ADD ONE, OR DROP A .MID ONTO THE DEVICE");
    else if (br_dir[0] && !br_n) sp(b, "NO FOLDERS AND NO .MID FILES HERE");
    else b[0] = 0;
    vg_text(b, 12, 230, VG_SMALL, MUTED, VG_LEFT);
    if (br_n > BR_ROWS) { q = su(b, (uint32_t)br_sel + 1u); q = sp(q, "/"); su(q, (uint32_t)br_n); vg_text(b, 468, 230, VG_SMALL, MUTED, VG_RIGHT); }
}
static void page_roll(void)
{
    char b[64], vb[4][16], *q;
    const char *v[4];
    static const char *const L[4] = {"VOICE", "CUT EVERY", "CURSOR", "TO PIECE"};
    float ring[4];
    const ch_voice_t *vc = &ch_voice[cp_voice];
    uint32_t w = ch_bar * 4u, first = roll_first(), i;
    int lo = 127, hi = 0, f = frag_at(cp_cur), x, rh;
    q = sp(b, mid_name);
    if (vc->name[0]) { q = sp(q, "  ·  "); q = sp(q, vc->name); }
    q = su(sp(q, "  ·  ch "), vc->ch + 1u);
    vg_text(b, 12, 73, VG_SMALL, FG, VG_LEFT);
    q = su(b, ch_nfrag); q = sp(q, ch_nfrag == 1u ? " PLACE" : " PLACES");
    if (ch_nfrag > INC_PMAX) q = sp(q, " (256 AT MOST)");
    if (ch_truncated) sp(q, " · CUT SHORT");
    vg_text(b, 468, 73, VG_SMALL, ch_nfrag > INC_PMAX || ch_truncated ? 0xD06060u : ACCENT, VG_RIGHT);
    for (i = 0; i < ch_nnote; i++) {
        if (ch_note[i].note < lo) lo = ch_note[i].note;
        if (ch_note[i].note > hi) hi = ch_note[i].note;
    }
    if (lo > hi) { lo = 60; hi = 72; }
    lo -= 2; hi += 2;
    rh = ROLL_H / (hi - lo + 1); if (rh < 2) rh = 2;
    vg_rect(ROLL_X, ROLL_Y, ROLL_W, ROLL_H, PANEL);
#define ROLL_AT(t) (ROLL_X + (int)(((t) - first) * ROLL_W / w))
    if (f >= 0) {                                   /* the fragment at the cursor */
        uint32_t a = ch_frag[f].at > first ? ch_frag[f].at : first, e = ch_frag[f].at + ch_frag[f].len;
        if (e > first + w) e = first + w;
        if (e > a) vg_rect(ROLL_AT(a), ROLL_Y, ROLL_AT(e) - ROLL_AT(a), ROLL_H, 0x2C3346u);
    }
    for (i = first - first % ch_bar; i <= first + w; i += ch_bar) {
        if (i < first) continue;
        vg_rect(ROLL_AT(i) - (i == first + w), ROLL_Y, 1, ROLL_H, LINE);
        if (i < first + w) { vg_itoa((int)(i / ch_bar) + 1, b); vg_text(b, ROLL_AT(i) + 3, 83, VG_SMALL, MUTED, VG_LEFT); }
    }
    for (i = 0; i < ch_nnote; i++) {
        uint32_t a = ch_note[i].start, e = ch_note[i].end;
        int y;
        if (e <= first || a >= first + w) continue;
        if (a < first) a = first;
        if (e > first + w) e = first + w;
        x = ROLL_AT(a);
        y = ROLL_Y + (hi - ch_note[i].note) * (ROLL_H - rh) / (hi - lo);
        vg_rect(x, y, ROLL_AT(e) - x > 2 ? ROLL_AT(e) - x - 1 : 2, rh, ACCENT);
    }
    for (i = 0; i < ch_ncut; i++)
        if (ch_cut[i] >= first && ch_cut[i] < first + w) vg_rect(ROLL_AT(ch_cut[i]), ROLL_Y, 2, ROLL_H, 0x6EE7A8u);
    x = ROLL_AT(cp_cur);
    vg_rect(x, ROLL_Y - 2, 1, ROLL_H + 4, 0xFFFFFFu);
    vg_tri(x - 4, ROLL_Y - 6, x + 5, ROLL_Y - 6, x, ROLL_Y - 1, 0xFFFFFFu);
#undef ROLL_AT
    q = sp(b, "GRID "); q = sp(q, CH_GRID_NAME[cp_grid]);
    q = sp(q, "  ·  CHORD "); q = sp(q, CH_MONO_NAME[cp_mono]);
    q = sp(q, "  ·  TRANSPOSE "); if (cp_tr > 0) q = sp(q, "+"); vg_itoa(cp_tr, q);
    vg_text(b, 12, 210, VG_SMALL, MUTED, VG_LEFT);
    if (cp_hear) vg_text("HEARING", 468, 210, VG_SMALL, 0x6EE7A8u, VG_RIGHT);
    q = su(vb[0], (uint32_t)cp_voice + 1u); q = sp(q, "/"); su(q, (uint32_t)ch_nvoice);
    q = su(vb[2], cp_cur / ch_bar + 1u); q = sp(q, "."); su(q, cp_cur % ch_bar / INC_PPQN + 1u);
    su(vb[3], (uint32_t)cp_slot);
    if (pcs.pc[cp_slot - 1].n) sp(vb[3] + 1, " USED");
    v[0] = vb[0]; v[1] = CH_MODE_NAME[cp_mode]; v[2] = vb[2]; v[3] = vb[3];
    ring[0] = ch_nvoice > 1 ? (float)cp_voice / (float)(ch_nvoice - 1) : 0.0f;
    ring[1] = (float)cp_mode / (float)(CH_NMODE - 1);
    ring[2] = (float)cp_cur / (float)ch_total;
    ring[3] = (float)(cp_slot - 1) / 7.0f;
    values(L, v, ring);
}
static void page_chop(void) { if (br_view || !mid_ok) page_files(); else page_roll(); }
